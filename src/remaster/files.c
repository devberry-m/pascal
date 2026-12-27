#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "patches/run.h"
#include "remaster/ui.h"

/* The page where the game asks for a file. It shows a place, names and levels; the rest is in the file as well. */

/* A file holds pieces of the game's memory one after the other, as they were. */
enum {
  kFileSize = 0x1000, kMemory0700 = 0x0000, kMemory1000 = 0x0100, kMemory0400 = 0x0700,
  kFlags = kMemory0700 + 0xC0, kMoney = kMemory0400 + 0x05, kMagnetite = kMemory0400 + 0x09, kMoon = kMemory0400 + 0x0F,
  kRecord = 0x60, kPeople = 4, kRecords = 16, kIsThere = 0x8000, kInParty = 0x4000,
  kId = 0x04, kLevel = 0x0A, kAlignment = 0x1C, kHp = 0x2E, kMostHp = 0x30, kMp = 0x32, kMostMp = 0x34,
};

static int Word(const uint8_t *file, int at) { return file[at] | file[at + 1] << 8; }
static unsigned Long(const uint8_t *file, int at) { return (unsigned)Word(file, at)
                                                   | (unsigned)Word(file, at + 2) << 16; }

static void Bar(PascalPaint *p, float x, float y, float w, int now, int most, uint32_t color) {
  const bool hp = color == PascalTheme_Good();
  PascalUi_Gauge(p, x, y, w, 6, most > 0 ? (float)now / (float)most : 0, hp ? 0xFF2E9E62 : 0xFF3A62C8, color);
}

static void DrawFile(PascalFrame *f, int index, const uint8_t *saved, float x, float y, float w, float h) {
  enum { kPad = 34, kPersonRow = 74, kDemonRow = 40, kNewWorld = 0xEC };
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const PascalFile *file = &page->file[index];
  const bool chosen = index == page->file_chosen;
  const float inner = w - 2 * kPad, left = x + kPad, right = x + w - kPad;
  char text[96];
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, chosen ? PascalTheme_Gold() : PascalTheme_Edge());
  if (chosen) PascalUi_Cursor(p, x + 12, y + 22, w - 34, 50);
  snprintf(text, sizeof(text), "File %d", index + 1);
  PascalPaint_Text(p, kPascalFace_Strong, 34, left, y + 27, kPascalAlign_Left, PascalTheme_Text(), text);
  if (file->people && PascalRun_FileNote(index, text, sizeof(text)))
    PascalPaint_Text(p, kPascalFace_Text, 27, right - 10, y + 31, kPascalAlign_Right,
                     PascalTheme_RowInk(chosen, PascalTheme_Gold()), text);
  if (!file->people) {
    PascalPaint_Text(p, kPascalFace_Text, 34, x + w / 2, y + h / 2 - 20, kPascalAlign_Center, PascalTheme_Dim(),
                     file->no_data ? "No data" : "Empty");
    return;
  }
  float at = y + 96;
  if (file->place.name) PascalUi_Piece(p, &file->place, kPascalFace_Strong, 44, left, at - 6, inner - 260,
                                       kPascalAlign_Left, PascalTheme_Gold());
  if (!saved) return;
  const int moon = saved[kMoon] >> 4, alignment = Word(saved, kMemory1000 + kAlignment) & 0xFF;
  PascalUi_MoonText(moon, text, sizeof(text));
  PascalIcon_Moon(p, right - 20, at + 20, 38, moon);
  PascalPaint_Text(p, kPascalFace_Text, 27, right - 54, at + 4, kPascalAlign_Right, PascalTheme_Dim(), text);
  at += 62;
  snprintf(text, sizeof(text), "%u %s", Long(saved, kMoney), saved[kFlags + (kNewWorld >> 3)] >> (kNewWorld & 7) & 1
           ? "Macca" : "Yen");
  PascalPaint_Text(p, kPascalFace_Text, 27, left, at, kPascalAlign_Left, PascalTheme_Text(), text);
  snprintf(text, sizeof(text), "%u MAG", Long(saved, kMagnetite));
  PascalPaint_Text(p, kPascalFace_Text, 27, left + inner / 2, at, kPascalAlign_Left, PascalTheme_Text(), text);
  at += 54;
  if (g_pascal_config.alignment_hints) {
    PascalUi_AlignmentGauge(p, left, at, inner, 8, alignment);
    at += 30;
  }
  /* The people come in the order of their records, as the game lists them. */
  int person = 0;
  for (int i = 0; i < kPeople && person < file->people; i++) {
    const int record = kMemory1000 + i * kRecord;
    if (!(Word(saved, record) & kInParty)) continue;
    PascalPaint_Fill(p, left, at, inner, 1, PascalTheme_Edge());
    PascalUi_Piece(p, &file->person[person++], kPascalFace_Strong, 34, left, at + 10, inner * 0.4f, kPascalAlign_Left,
                   PascalTheme_Text());
    snprintf(text, sizeof(text), "Lv %d", Word(saved, record + kLevel));
    PascalPaint_Text(p, kPascalFace_Text, 26, left, at + 44, kPascalAlign_Left, PascalTheme_Dim(), text);
    const float wide = inner * 0.27f, hx = left + inner * 0.42f, mx = right - wide;
    snprintf(text, sizeof(text), "HP %d", Word(saved, record + kHp));
    PascalPaint_Text(p, kPascalFace_Text, 26, hx, at + 16, kPascalAlign_Left, PascalTheme_Text(), text);
    Bar(p, hx, at + 54, wide, Word(saved, record + kHp), Word(saved, record + kMostHp), PascalTheme_Good());
    if (Word(saved, record + kMostMp)) {
      snprintf(text, sizeof(text), "MP %d", Word(saved, record + kMp));
      PascalPaint_Text(p, kPascalFace_Text, 26, mx, at + 16, kPascalAlign_Left, PascalTheme_Text(), text);
      Bar(p, mx, at + 54, wide, Word(saved, record + kMp), Word(saved, record + kMostMp), PascalTheme_Law());
    }
    at += kPersonRow;
  }
  PascalPaint_Fill(p, left, at, inner, 1, PascalTheme_Edge());
  at += 14;
  /* Then the demons, those in the party in white. */
  for (int i = kPeople, n = 0; i < kRecords; i++) {
    const int record = kMemory1000 + i * kRecord, flags = Word(saved, record);
    const char *name = flags & kIsThere ? PascalUi_NameOf(kPascalThing_Demon, Word(saved, record + kId) & 0xFF) : NULL;
    const float dx = left + (float)(n % 2) * (inner / 2 + 10), dy = at + (float)(n / 2) * kDemonRow;
    if (!name || dy + kDemonRow > y + h) continue;
    const uint32_t ink = flags & kInParty ? PascalTheme_Text() : PascalTheme_Dim();
    snprintf(text, sizeof(text), "%d", Word(saved, record + kLevel));
    PascalPaint_TextFit(p, kPascalFace_Text, 28, dx, dy, inner / 2 - 70, kPascalAlign_Left, ink, name);
    PascalPaint_Text(p, kPascalFace_Text, 26, dx + inner / 2 - 14, dy + 2, kPascalAlign_Right, PascalTheme_Dim(), text);
    n++;
  }
}

void PascalUi_Files(PascalFrame *f) {
  enum { kSide = 90, kTop = 150, kGap = 40, kBottom = 60, kAskWidth = 420, kAskHeight = 210 };
  static const char *const kAnswers[] = {"Yes", "No"};
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const float side = fminf(kSide, p->width * 0.05f), w = (p->width - 2 * side - kGap) / 2,
      h = p->height - kTop - kBottom;
  PascalUi_Ground(p, 0, 0, p->width, p->height);
  if (page->lines) {
    const PascalLine *line = &page->line[0];
    if (line->message) PascalPaint_Text(p, kPascalFace_Strong, 46, side, 62, kPascalAlign_Left, PascalTheme_Gold(),
                                        line->message->english);
    else PascalUi_Piece(p, &line->piece[0], kPascalFace_Strong, 46, side, 62, p->width / 2, kPascalAlign_Left,
                        PascalTheme_Gold());
  }
  for (int i = 0; i < kPascalFiles; i++) {
    const uint8_t *saved = g_sram && g_sram_size >= (i + 1) * kFileSize ? g_sram + i * kFileSize : NULL;
    DrawFile(f, i, saved, side + (float)i * (w + kGap), kTop, w, h);
  }
  if (page->file_answer < 0) return;
  const float x = side + (float)page->file_chosen * (w + kGap) + (w - kAskWidth) / 2, y = kTop + (h - kAskHeight) / 2;
  PascalUi_Box(p, kPascalBox_Window, x, y, kAskWidth, kAskHeight, PascalTheme_Gold());
  PascalPaint_Text(p, kPascalFace_Strong, 34, x + kAskWidth / 2.0f, y + 18, kPascalAlign_Center, PascalTheme_Text(),
                   "Are you sure?");
  for (int i = 0; i < 2; i++) {
    const float at = y + 78 + (float)i * 56;
    if (i == page->file_answer) PascalUi_Cursor(p, x + 30, at, kAskWidth - 60, 50);
    PascalPaint_Text(p, kPascalFace_Strong, 34, x + kAskWidth / 2.0f, at + 5, kPascalAlign_Center, PascalTheme_Text(),
                     kAnswers[i]);
  }
}
