#include <math.h>
#include <stdio.h>
#include <string.h>

#include "remaster/book.h"
#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/alignment.h"
#include "game/battle.h"
#include "game/items.h"
#include "game/journal.h"
#include "game/places.h"
#include "remaster/ui.h"

void PascalUi_MoonText(int phase, char *text, size_t size) {
  const int eighths = phase <= 8 ? phase : 16 - phase;
  static const char *const kNamed[] = {[0] = "New moon", [4] = "Half moon", [8] = "Full moon"};
  if (kNamed[eighths]) snprintf(text, size, "%s", kNamed[eighths]);
  else snprintf(text, size, "Moon %d/8", eighths);
}

void PascalUi_AlignmentGauge(PascalPaint *p, float x, float y, float w, float h, int value) {
  enum { kFirstNeutral = 0x70, kFirstChaos = 0x91, kFull = 256 };
  const float unit = w / kFull, neutral = kFirstNeutral * unit, chaos = kFirstChaos * unit;
  PascalUi_AlignmentScale(p, x, y, w, h, neutral, chaos);
  const float at = x + ((float)value + 0.5f) * unit;
  PascalIcon_Draw(p, kPascalIcon_Needle, at, y + h / 2, fmaxf(h * 2.75f, 24), 0xFFFFFFFF);
}

/* Where the party is, the moon, and the hero's leaning. The goal of the moment hangs below. */
float PascalUi_Place(PascalFrame *f, float x, float y, float w) {
  static const char *const kFacing[] = {"North", "East", "South", "West"};
  PascalPaint *p = &f->paint;
  const bool gauge = g_pascal_config.alignment_hints && f->state.in_game;
  const float h = gauge ? 138 : 96;
  char text[96], floor_text[16] = "";
  int px, py;
  const char *area = "";
  if (!f->state.outdoors && PascalPlaces_Here(&px, &py)) {
    area = PascalPlaces_NameAt(px, py);
    PascalPlaces_FloorLabel(PascalPlaces_Area(px, py), floor_text, sizeof(floor_text));
  } else if (f->state.outdoors) {
    PascalCity_Here(&px, &py);
    area = PascalCity_District(px, py);
  }
  PascalUi_Box(p, kPascalBox_Glass, x, y, w, h, PascalTheme_Edge());
  PascalIcon_Moon(p, x + 50, y + 48, 57, f->state.moon);
  snprintf(text, sizeof(text), "%s%s%s", *floor_text ? floor_text : "", *floor_text ? "  "
           : "", kFacing[f->state.facing]);
  const char *title = *area && g_pascal_config.english ? area : text;
  PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + 98, y + 14, w - 118, kPascalAlign_Left, PascalTheme_Gold(), title);
  float at = x + 98;
  if (title != text) at += PascalPaint_Text(p, kPascalFace_Strong, 25, at, y + 53, kPascalAlign_Left,
                                            PascalTheme_Text(), text) + 16;
  PascalUi_MoonText(f->state.moon, text, sizeof(text));
  PascalPaint_Text(p, kPascalFace_Text, 24, at, y + 54, kPascalAlign_Left, PascalTheme_Dim(), text);
  if (gauge) PascalUi_AlignmentGauge(p, x + 24, y + 111, w - 48, 8, f->state.alignment_value);
  const bool walking = f->state.exploring || f->page->screen == kPascalScreen_City;
  const PascalJournalEntry *goal = g_pascal_config.journal && g_pascal_config.english && walking
      ? PascalJournal_Current() : NULL;
  if (!goal) return h;
  const float inner = w - 62, tall = PascalPaint_Paragraph(p, kPascalFace_Text, 24, 0, 0, inner, 0, goal->title, -1,
                                                           false);
  PascalUi_Box(p, kPascalBox_Glass, x, y + h + 10, w, tall + 22, PascalTheme_Edge());
  PascalIcon_Draw(p, kPascalIcon_Quest, x + 25, y + h + 10 + 25, 22, PascalTheme_Gold());
  PascalPaint_Paragraph(p, kPascalFace_Text, 24, x + 46, y + h + 20, inner, PascalTheme_Text(), goal->title, -1, true);
  return h + 32 + tall;
}

/* What the demons in the party use up for each step, in tenths. */
static int Upkeep(void) {
  enum { kOrder = 0x0700, kPlaces = 6, kFirstDemon = 0x0180, kRecordsEnd = 0x0600, kCost = 0x104A };
  int sum = 0;
  for (int i = 0; i < kPlaces; i++) {
    const int at = g_ram[kOrder + 2 * i] | g_ram[kOrder + 2 * i + 1] << 8;
    if (at >= kFirstDemon && at < kRecordsEnd) sum += g_ram[kCost + at] | g_ram[kCost + at + 1] << 8;
  }
  return sum * g_pascal_config.magnetite_use / 100;
}

/* The keys of this mode, or the buttons of a pad if one is there. */
static void KeyHints(PascalFrame *f, float x, float y, float right) {
  static const char *const kKeys[][2] = {{"B", "R2"}, {"N", "L2"}, {"D", "L3"}, {"Esc", "R3"}};
  static const char *const kWhat[] = {"Database", "Map", "Heal", "Settings"};
  const bool offered[] = {true, g_pascal_config.area_map != 0, g_pascal_config.quick_heal != 0, true};
  PascalPaint *p = &f->paint;
  const int pad = PascalBook_PadThere() ? 1 : 0;
  for (int i = 0; i < 4; i++) {
    const char *key = kKeys[i][pad];
    if (!offered[i] || !key) continue;
    const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 22, key) + 8
        + PascalPaint_TextWidth(p, kPascalFace_Text, 22, kWhat[i]);
    if (x + w > right) return;
    x += PascalPaint_Text(p, kPascalFace_Strong, 22, x, y, kPascalAlign_Left, PascalTheme_Text(), key) + 8;
    x += PascalPaint_Text(p, kPascalFace_Text, 22, x, y, kPascalAlign_Left, PascalTheme_Dim(), kWhat[i]) + 28;
  }
}

void PascalUi_Strip(PascalFrame *f) {
  enum { kFewSteps = 500 };
  PascalPaint *p = &f->paint;
  const float y = f->strip_y + 6;
  char text[48];
  float x = p->width - f->margin;
  const int upkeep = f->state.exploring || f->page->screen == kPascalScreen_City ? Upkeep() : 0;
  if (upkeep > 0) {
    const int steps = (int)(f->state.magnetite * 10 / (unsigned)upkeep);
    if (steps < kFewSteps) snprintf(text, sizeof(text), "lasts %d steps", steps);
    else snprintf(text, sizeof(text), "%d.%d a step", upkeep / 10, upkeep % 10);
    x -= PascalPaint_Text(p, kPascalFace_Text, 22, x, y + 5, kPascalAlign_Right, steps < kFewSteps ? PascalTheme_Bad()
                          : PascalTheme_Dim(), text) + 12;
  }
  snprintf(text, sizeof(text), "%u", (unsigned)f->state.magnetite);
  x -= PascalPaint_Text(p, kPascalFace_Strong, 28, x, y, kPascalAlign_Right, PascalTheme_Text(), text) + 8;
  x -= PascalPaint_Text(p, kPascalFace_Text, 22, x, y + 5, kPascalAlign_Right, PascalTheme_Dim(), "MAG") + 34;
  snprintf(text, sizeof(text), "%u", (unsigned)f->state.money);
  x -= PascalPaint_Text(p, kPascalFace_Strong, 28, x, y, kPascalAlign_Right, PascalTheme_Text(), text) + 8;
  x -= PascalPaint_Text(p, kPascalFace_Text, 22, x, y + 5, kPascalAlign_Right, PascalTheme_Dim(), PascalItem_MaccaNow()
                        ? "Macca" : "Yen");
  if (g_pascal_config.key_hints && f->state.exploring && !f->page->windows) KeyHints(f, f->margin, y + 5, x - 30);
}

enum { kButtonWidth = 250, kButtonHeight = 54, kButtonGap = 8 };

/* Once a list is open, only the button it belongs to is left: the list describes its rows on this side. */
static bool OneButton(const PascalFrame *f) {
  return (f->page->cursor_line >= 0 || f->page->coming) && f->page->chosen >= 0 && !PascalUi_Asking(f);
}

float PascalUi_ButtonsLeft(const PascalFrame *f, float y) {
  const int shown = OneButton(f) ? 1 : f->page->buttons;
  if (!shown || y > f->margin + (float)shown * (kButtonHeight + kButtonGap)) return f->paint.width + 100;
  return f->view_x + f->view_w - f->margin - kButtonWidth - 14;
}

void PascalUi_Buttons(PascalFrame *f) {
  enum { kWidth = kButtonWidth, kHeight = kButtonHeight, kGap = kButtonGap };
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const float x = f->view_x + f->view_w - f->margin - kWidth;
  float y = f->margin;
  const bool one = OneButton(f);
  char text[48];
  for (int i = 0; i < page->buttons; i++, y += kHeight + kGap) {
    if (one && i != page->chosen) continue;
    if (one) y = f->margin;
    const bool chosen = i == page->chosen;
    const float shift = chosen ? 14 : 0;
    PascalUi_Box(p, chosen ? kPascalBox_Chosen : kPascalBox_Button, x - shift, y, kWidth + shift, kHeight,
                 PascalTheme_Edge());
    PascalUi_Piece(p, &page->button[i], kPascalFace_Strong, 32, x + (kWidth - shift) / 2, y + 9, kWidth - 40,
                   kPascalAlign_Center, PascalTheme_Text());
  }
  /* The first menu of a battle: what winning and talking would do. */
  if (g_pascal_config.alignment_hints < 2 || page->buttons != 4 || !page->button[2].text ||
      strcmp(page->button[2].text, "TALK")) return;
  int groups[2], fights[2];
  PascalAlignment_TalkPreview(groups);
  const int talk = groups[0] ? groups[0] : groups[1], effects[] = {PascalAlignment_BattlePreview(fights), talk},
      rows[] = {0, 2};
  for (int i = 0; i < 2; i++) {
    if (!effects[i]) continue;
    PascalUi_ChangeText(effects[i], true, text, sizeof(text));
    PascalUi_Chip(p, x - 26, f->margin + (float)rows[i] * (kHeight + kGap) + 10, PascalUi_ChangeColor(effects[i]),
                  text);
  }
}

/* Writing over the view stays where the game put it. */
void PascalUi_Signs(PascalFrame *f) {
  PascalPaint *p = &f->paint;
  for (int i = 0; i < f->page->signs; i++) {
    const PascalPiece *s = &f->page->sign[i];
    /* The game centers its signs too, as well as whole letters allow. Alone, a sign stands in the very middle, also
     * while the game still types it. */
    const float middle = f->view_x + f->view_w * (f->page->signs == 1 ? 0.5f
                                                  : ((float)(s->first + s->last + 1) * 4 - 16) / 224);
    const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 40, s->text) + 60, y = f->view_h * 0.36f;
    PascalUi_Box(p, kPascalBox_Window, middle - w / 2, y, w, 58, PascalTheme_Edge());
    PascalPaint_Text(p, kPascalFace_Strong, 40, middle, y + 8, kPascalAlign_Center, PascalTheme_Text(), s->text);
  }
}
