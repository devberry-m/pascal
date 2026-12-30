#include "gfx/layers.h"

#include <stdlib.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/dma.h"
#include "snes/ppu.h"
#include "snes/snes.h"

enum { kObjects = 128 };

typedef struct SpecSnapshot {
  bool valid, active;
  int saved_frame, spec_frame;
  Ppu *saved_ppu;
  Dma *saved_dma;
  uint8_t ram[0x20000];
  uint8_t saved_ram[0x20000];
  Ppu ppu;
  Dma dma;
} SpecSnapshot;

static PascalLayers s_layers;
static bool s_wanted, s_kept;
static SpecSnapshot *s_spec;

static uint32_t Color(const Ppu *ppu, int index) {
  const uint16_t c = ppu->cgram[index & 255];
  return 0xFF000000u | (uint32_t)ppu->brightnessMult[c & 31] << 16 |
         (uint32_t)ppu->brightnessMult[c >> 5 & 31] << 8 | ppu->brightnessMult[c >> 10 & 31];
}

/* One pixel of a tile whose planes come in pairs of eight words. */
static int TilePixel(const uint16_t *vram, int at, int bits, int x) {
  const uint16_t low = vram[at & 0x7FFF];
  int pixel = (low >> (7 - x) & 1) | (low >> (15 - x) & 1) << 1;
  if (bits == 4) {
    const uint16_t high = vram[(at + 8) & 0x7FFF];
    pixel |= (high >> (7 - x) & 1) << 2 | (high >> (15 - x) & 1) << 3;
  }
  return pixel;
}

static void KeepBackground(const Ppu *ppu, int layer, int y) {
  const uint16_t *vram = PpuRenderVram(ppu);
  const int mode = PPU_mode(ppu), bits = mode == 0 || layer == 2 ? 2 : 4;
  const int palettes = mode == 0 ? layer * 32 : 0;
  const int size = PPU_bigTiles(ppu, layer) ? 16 : 8, row = y + 1 + ppu->vScroll[layer];
  const int map = PPU_bgTilemapAdr(ppu, layer), tiles = PPU_bgTileAdr(ppu, layer);
  const bool wide = PPU_bgTilemapWider(ppu, layer), high = PPU_bgTilemapHigher(ppu, layer);
  uint32_t *out = s_layers.pixels[layer][y];
  const int down = row / size;
  int page = map + (high && down & 32 ? (wide ? 0x800 : 0x400) : 0) + (down & 31) * 32;
  for (int x = 0; x < kPascalFieldWidth; x++) {
    const int column = x + ppu->hScroll[layer], across = column / size;
    const uint16_t entry = vram[(page + (wide && across & 32 ? 0x400 : 0) + (across & 31)) & 0x7FFF];
    int fx = column % size, fy = row % size;
    if (entry & 0x4000) fx = size - 1 - fx;
    if (entry & 0x8000) fy = size - 1 - fy;
    const int tile = (entry & 0x3FF) + (fx >> 3) + (fy >> 3) * 16;
    const int pixel = TilePixel(vram, tiles + tile * 4 * bits + (fy & 7), bits, fx & 7);
    if (pixel) out[x] = Color(ppu, palettes + (entry >> 10 & 7) * (1 << bits) + pixel);
  }
}

uint16_t PascalLayers_Entry(int layer, int column, int row) {
  const int page = (PPU_bgTilemapWider(g_ppu, layer) && column & 32 ? 0x400 : 0) +
                   (PPU_bgTilemapHigher(g_ppu, layer) && row & 32 ? (PPU_bgTilemapWider(g_ppu, layer) ? 0x800 : 0x400) : 0);
  return PpuRenderVram(g_ppu)[(PPU_bgTilemapAdr(g_ppu, layer) + page + (row & 31) * 32 + (column & 31)) & 0x7FFF];
}

void PascalLayers_DrawEntry(int layer, uint16_t entry, uint32_t out[kPascalTile][kPascalTile]) {
  enum { kBits = 4, kLast = kPascalTile - 1 };
  const uint16_t *vram = PpuRenderVram(g_ppu);
  const int at = PPU_bgTileAdr(g_ppu, layer) + (entry & 0x3FF) * 4 * kBits;
  for (int y = 0; y < kPascalTile; y++)
    for (int x = 0; x < kPascalTile; x++) {
      const int pixel = TilePixel(vram, at + (entry & 0x8000 ? kLast - y : y), kBits, entry & 0x4000 ? kLast - x : x);
      out[y][x] = pixel ? Color(g_ppu, (entry >> 10 & 7) * (1 << kBits) + pixel) : 0;
    }
}

/* The panels and the cursor are tiles 1 to 15 in the first palette that takes color math. */
static bool IsInterface(int attributes) {
  enum { kPalette = 4, kTiles = 16 };
  return (attributes >> 9 & 7) == kPalette && (attributes & 0x1FF) < kTiles;
}

static void NoteCursor(int tile, int left, int right, int y) {
  enum { kEnd = 1, kMiddle = 2 };
  if (tile != kEnd && tile != kMiddle) return;
  int *c = s_layers.cursor;
  if (c[2] <= c[0]) c[0] = left, c[1] = y, c[2] = right, c[3] = y + 1;
  if (left < c[0]) c[0] = left;
  if (right > c[2]) c[2] = right;
  c[3] = y + 1;
}

static void KeepSprites(const Ppu *ppu, int y) {
  static const uint8_t kWidth[2][8] = {{8, 8, 8, 16, 16, 32, 16, 16}, {16, 32, 64, 32, 64, 64, 32, 32}};
  static const uint8_t kHeight[2][8] = {{8, 8, 8, 16, 16, 32, 32, 32}, {16, 32, 64, 32, 64, 64, 64, 32}};
  const uint16_t *vram = PpuRenderVram(ppu);
  for (int slot = kObjects - 1; slot >= 0; slot--) { /* lower slots are in front */
    const int high = ppu->highOam[slot >> 2] >> ((slot & 3) * 2), large = high >> 1 & 1;
    const int h = kHeight[large][PPU_objSize(ppu)], line = (y - (ppu->oam[slot * 2] >> 8)) & 0xFF;
    if (line >= h) continue;
    const int w = kWidth[large][PPU_objSize(ppu)], left = (ppu->oam[slot * 2] & 0xFF) - (high & 1 ? 256 : 0);
    if (left + w <= 0) continue;
    const int attributes = ppu->oam[slot * 2 + 1];
    uint32_t *out = s_layers.pixels[IsInterface(attributes) ? kPascalInterface : kPascalSprites][y];
    if (IsInterface(attributes)) NoteCursor(attributes & 0x1FF, left, left + w, y);
    const int base = attributes & 0x100 ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
    const int fy = attributes & 0x8000 ? h - 1 - line : line, palette = (int)PpuObjPaletteBase((uint16_t)attributes);
    for (int i = 0; i < w; i++) {
      const int x = left + i, fx = attributes & 0x4000 ? w - 1 - i : i;
      if (x < 0 || x >= kPascalFieldWidth) continue;
      const int tile = ((attributes + (fy >> 3) * 16) & 0xF0) | ((attributes + (fx >> 3)) & 0x0F);
      const int pixel = TilePixel(vram, base + tile * 16 + (fy & 7), 4, fx & 7);
      if (pixel) out[x] = Color(ppu, palette + pixel);
    }
  }
}

static void KeepLine(const Ppu *ppu, unsigned line, void *context) {
  (void)context;
  const int y = (int)line - 1, mode = PPU_mode(ppu);
  if (y < 0 || y >= kPascalFieldHeight) return;
  for (int i = 0; i < kPascalLayerCount; i++) memset(s_layers.pixels[i][y], 0, sizeof(s_layers.pixels[i][y]));
  const bool dark = PPU_forcedBlank(ppu) != 0;
  s_layers.mode[y] = dark ? 0xFF : (uint8_t)mode;
  for (int i = 0; i < 4; i++) s_layers.row[i][y] = (uint8_t)(y + 1 + ppu->vScroll[i]);
  if (y == kPascalFieldHeight / 2) {
    s_layers.brightness = dark ? 0 : PPU_brightness(ppu);
    for (int i = 0; i < 4; i++) s_layers.scroll_x[i] = ppu->hScroll[i], s_layers.scroll_y[i] = ppu->vScroll[i];
  }
  if (dark || mode > 1) return;
  s_layers.valid = true;
  const int enabled = ppu->screenEnabled[0] | ppu->screenEnabled[1];
  s_layers.shown |= (uint8_t)enabled;
  for (int layer = 0; layer < (mode ? 3 : 4); layer++)
    if (enabled >> layer & 1) KeepBackground(ppu, layer, y);
  if (enabled >> kPascalSprites & 1) KeepSprites(ppu, y);
}

void PascalLayers_Want(bool wanted) { s_wanted = wanted; }

void PascalLayers_Forget(void) {
  s_kept = false;
  s_layers.valid = false;
  if (s_spec) s_spec->valid = false;
}

bool PascalLayers_IsSpeculativePresent(void) {
  return s_spec && s_spec->active;
}

bool PascalLayers_EnterSpeculativePresent(void) {
  if (!s_spec || !s_spec->valid || s_spec->active || !g_snes || !g_ppu || !g_snes->dma) return false;
  memcpy(s_spec->saved_ram, g_ram, sizeof(s_spec->saved_ram));
  memcpy(g_ram, s_spec->ram, sizeof(s_spec->ram));
  s_spec->saved_ppu = g_ppu;
  s_spec->saved_dma = g_snes->dma;
  s_spec->saved_frame = snes_frame_counter;
  g_ppu = g_snes->ppu = &s_spec->ppu;
  g_snes->dma = &s_spec->dma;
  snes_frame_counter = s_spec->spec_frame;
  s_spec->active = true;
  return true;
}

void PascalLayers_LeaveSpeculativePresent(void) {
  if (!s_spec || !s_spec->active) return;
  memcpy(g_ram, s_spec->saved_ram, sizeof(s_spec->saved_ram));
  g_ppu = g_snes->ppu = s_spec->saved_ppu;
  g_snes->dma = s_spec->saved_dma;
  snes_frame_counter = s_spec->saved_frame;
  s_spec->active = false;
}

const PascalLayers *PascalLayers_Get(void) { return s_kept ? &s_layers : NULL; }

static void CaptureSpeculativeState(void) {
  const bool spec = RtlSpeculativeFrame(), pixels = PpuPixelsRequested();
  if (!spec && pixels) {
    if (s_spec) s_spec->valid = false;
    return;
  }
  if (!spec || !pixels || !g_snes || !g_ppu || !g_snes->dma) return;
  if (!s_spec) s_spec = calloc(1, sizeof(*s_spec));
  if (!s_spec) return;
  memcpy(s_spec->ram, g_ram, sizeof(s_spec->ram));
  s_spec->ppu = *g_ppu;
  s_spec->ppu.renderVram = NULL;
  s_spec->dma = *g_snes->dma;
  s_spec->spec_frame = snes_frame_counter;
  s_spec->valid = true;
}

void PascalLayers_DrawFrame(void) {
  s_kept = s_wanted;
  if (!s_wanted) {
    snes_beam_frame_driver_draw_ppu_frame();
    CaptureSpeculativeState();
    return;
  }
  s_layers.valid = false;
  s_layers.number++;
  s_layers.shown = 0;
  memset(s_layers.cursor, 0, sizeof(s_layers.cursor));
  snes_beam_frame_driver_draw_ppu_frame_observed(KeepLine, NULL);
  CaptureSpeculativeState();
}

void PascalLayers_ComposeView(const PascalLayers *l, const uint32_t *field, uint32_t *out) {
  static const uint8_t kFrontToBack[] = {kPascalSprites, kPascalFigures, kPascalView};
  for (int y = 0; y < kPascalFieldHeight; y++)
    for (int x = 0; x < kPascalFieldWidth; x++, field++, out++) {
      if (!((l->pixels[kPascalText][y][x] | l->pixels[kPascalInterface][y][x] | l->pixels[kPascalParty][y][x]) >> 24)) {
        *out = *field | 0xFF000000u;
        continue;
      }
      uint32_t p = 0;
      for (int i = 0; i < 3 && !(p >> 24); i++) p = l->pixels[kFrontToBack[i]][y][x];
      *out = p | 0xFF000000u;
    }
}
