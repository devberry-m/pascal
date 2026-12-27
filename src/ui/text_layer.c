#include "ui/text_layer.h"

#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/dma.h"
#include "snes/ppu.h"
#include "snes/snes.h"

enum {
  kRows = kPascalTextRows, kWipeFrames = 30,
  kMarkVoiced = 0x9E, kMarkHalfVoiced = 0x9F, kLastText = 0xAA,
  kNarrowRyo = 0xAF, kNarrowRyo2 = 0xDD, /* two kana in two tiles */
};

static uint8_t Byte(uint32_t address) {
  return address >> 17 == 0x7E0000 >> 17 ? g_ram[address & 0x1FFFF] : *RomPtr(address);
}

/* Fills in which row of the background each scanline shows, from the scroll
 * register or from the HDMA table that drives it. */
static void ReadScroll(int layer, int height, uint8_t *source) {
  int scroll = g_ppu->vScroll[layer] & 0x3FF, y = 0;
  for (int i = 0; i < 8; i++) {
    const DmaChannel *channel = &g_snes->dma->channel[i];
    if (!channel->hdmaActive || channel->indirect || channel->mode != 2 || channel->bAdr != 0x0E + 2 * layer) continue;
    uint32_t at = (uint32_t)channel->aBank << 16 | channel->aAdr;
    for (int guard = 0; y < height && guard < 256; guard++) {
      int count = Byte(at++), repeat = count & 0x80;
      if (!count) break;
      count &= 0x7F;
      for (int line = 0; line < count && y < height; line++, y++) {
        if (!line || repeat) scroll = Byte(at) | (Byte(at + 1) & 3) << 8, at += 2;
        source[y] = (uint8_t)(y + scroll + 1);
      }
    }
    break;
  }
  for (; y < height; y++) source[y] = (uint8_t)(y + scroll + 1);
}

/* The scanline where a row starts, or -1 if none of it is on screen. The last
 * place counts: the scroll changes on the way down, and may repeat rows. */
int PascalTextLayer_RowTop(const PascalTextLayer *l, int row, int height) {
  int y = height - 1;
  while (y >= 0 && l->source[y] >> 3 != row) y--;
  while (y > 0 && l->source[y - 1] >> 3 == row) y--;
  return y < 0 ? -1 : y - (l->source[y] & 7);
}

/* Whether the rows are what is left of the earlier ones. The game wipes its text
 * a row at a time, and the voicing marks before the letters. */
static bool IsRemnant(const PascalTextRow *now, int count, const PascalTextRow *before, int before_count, bool *gone) {
  memset(gone, true, kRows * sizeof(*gone));
  for (int i = 0, j = 0; i < count; i++, j++) {
    while (j < before_count && before[j].map_row != now[i].map_row) j++;
    if (j == before_count) return false;
    gone[j] = false;
    for (int x = 0; x < kPascalColumns; x++) {
      const int cell = now[i].cells[x];
      if (cell != kPascalBlank && cell != before[j].cells[x] && cell != (before[j].cells[x] & 0xFF)) return false;
    }
  }
  return count > 0;
}

static void Read(PascalTextLayer *l, int layer, int height, bool dialogue, bool letters, bool english, bool original) {
  PascalTextRow before[kRows];
  const bool same_use = l->english == english && l->original == original && l->version == PascalScript_Version();
  l->english = english, l->original = original;
  l->version = PascalScript_Version();
  const int count = l->count;
  memcpy(before, l->rows, sizeof(before));
  l->map = g_ppu->vram + (PPU_bgTilemapAdr(g_ppu, layer) & 0x7C00);
  l->tiles = PPU_bgTileAdr(g_ppu, layer);
  l->count = 0;
  ReadScroll(layer, height, l->source);
  for (int row = 1; row < kRows; row++) {
    PascalTextRow *out = &l->rows[l->count];
    bool text = false;
    for (int column = 0; column < kPascalColumns; column++) {
      const int tile = l->map[row * 32 + column] & 0x3FF, mark = l->map[(row - 1) * 32 + column] & 0x3FF;
      const bool is_text = tile && (tile <= kLastText || tile == kNarrowRyo || tile == kNarrowRyo2) &&
                           tile != kMarkVoiced && tile != kMarkHalfVoiced;
      const bool marked = is_text && (mark == kMarkVoiced || mark == kMarkHalfVoiced);
      out->cells[column] = (uint16_t)(is_text ? tile | (marked ? mark << 8 : 0) : kPascalBlank);
      text |= is_text;
    }
    out->map_row = row;
    if (text && PascalTextLayer_RowTop(l, row, height) >= 0) l->count++;
  }
  const bool same_rows = l->count == count && !memcmp(before, l->rows, count * sizeof(before[0]));
  if (same_use && same_rows) {
    l->wiped = 0;
    return;
  }
  /* Half-wiped text matches nothing, and would show in Japanese: keep the English
   * until it is gone, unless the rest turns out to stay. */
  if (!same_rows && IsRemnant(l->rows, l->count, before, count, l->gone)) {
    if (!l->wiped) l->wiped = snes_frame_counter;
    if ((unsigned)(snes_frame_counter - l->wiped) < kWipeFrames) {
      memcpy(l->rows, before, sizeof(before));
      l->count = count;
      return;
    }
  }
  l->wiped = 0;
  l->labels = original ? PascalScript_Transcribe(l->rows, l->count, l->label, kPascalMaxLabels)
      : english ? PascalScript_Translate(l->rows, l->count, dialogue, letters, l->label, kPascalMaxLabels) : 0;
}

void PascalTextLayer_Read(PascalTextLayer *l, int layer, int height, bool dialogue, bool letters, bool english) {
  Read(l, layer, height, dialogue, letters, english, false);
  PascalScript_Shown(l->label, l->labels);
}

void PascalTextLayer_ReadOriginal(PascalTextLayer *l, int layer, int height) {
  Read(l, layer, height, true, false, false, true);
}
