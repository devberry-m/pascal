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
#include "patches/run.h"
#include "remaster/lower.h"
#include "remaster/ui.h"
#include "ui/second_window.h"
#include "ui/controls.h"

void PascalUi_MoonText(int phase, char *text, size_t size) {
  const int wrapped = ((phase % 16) + 16) % 16;
  const int eighths = wrapped <= 8 ? wrapped : 16 - wrapped;
  static const char *const kNamed[9] = {[0] = "New moon", [4] = "Half moon", [8] = "Full moon"};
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

/* The name of the place, or "", and the floor with the way the party looks. */
static const char *Where(const PascalFrame *f, char *text, size_t size) {
  static const char *const kFacing[] = {"North", "East", "South", "West"};
  char floor_text[16] = "";
  int px, py;
  const char *area = "";
  if (!f->state.outdoors && PascalPlaces_Here(&px, &py)) {
    area = PascalPlaces_NameAt(px, py);
    PascalPlaces_FloorLabel(PascalPlaces_Area(px, py), floor_text, sizeof(floor_text));
  } else if (f->state.outdoors) {
    PascalCity_Here(&px, &py);
    area = PascalCity_District(px, py);
  }
  snprintf(text, size, "%s%s%s", floor_text, *floor_text ? "  " : "", kFacing[f->state.facing & 3]);
  return PascalUi_WithSides(area);
}

/* The goal of the moment, where it is of use. */
static const PascalJournalEntry *Goal(const PascalFrame *f) {
  const bool walking = f->state.exploring || f->page->screen == kPascalScreen_City;
  return g_pascal_config.journal && walking ? PascalJournal_Current() : NULL;
}

/* Where the party is, the moon, and the hero's leaning. The goal of the moment hangs below. */
float PascalUi_Place(PascalFrame *f, float x, float y, float w) {
  PascalPaint *p = &f->paint;
  const bool gauge = g_pascal_config.alignment_hints && f->state.in_game;
  const float h = gauge ? 138 : 96;
  char text[96];
  const char *area = Where(f, text, sizeof(text));
  PascalUi_Box(p, kPascalBox_Glass, x, y, w, h, PascalTheme_Edge());
  PascalIcon_Moon(p, x + 50, y + 48, 57, f->state.moon);
  const char *title = *area ? area : text;
  PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + 98, y + 14, w - 118, kPascalAlign_Left, PascalTheme_Gold(), title);
  float at = x + 98;
  if (title != text) at += PascalPaint_Text(p, kPascalFace_Strong, 25, at, y + 53, kPascalAlign_Left,
                                            PascalTheme_Text(), text) + 16;
  PascalUi_MoonText(f->state.moon, text, sizeof(text));
  PascalPaint_Text(p, kPascalFace_Text, 24, at, y + 54, kPascalAlign_Left, PascalTheme_Dim(), text);
  if (gauge) PascalUi_AlignmentGauge(p, x + 24, y + 111, w - 48, 8, f->state.alignment_value);
  const PascalJournalEntry *goal = Goal(f);
  if (!goal) return h;
  const char *aim = PascalUi_WithSides(goal->goal);
  const float inner = w - 62, tall = PascalPaint_Paragraph(p, kPascalFace_Text, 24, 0, 0, inner, 0, aim, -1,
                                                           false);
  PascalUi_Box(p, kPascalBox_Glass, x, y + h + 10, w, tall + 22, PascalTheme_Edge());
  PascalIcon_Draw(p, kPascalIcon_Quest, x + 25, y + h + 10 + 25, 22, PascalTheme_Gold());
  PascalPaint_Paragraph(p, kPascalFace_Text, 24, x + 46, y + h + 20, inner, PascalTheme_Text(), aim, -1,
                        true);
  return h + 32 + tall;
}

float PascalUi_PlaceBand(PascalFrame *f, float x, float y, float w) {
  enum { kInset = 80, kRight = 18 };
  PascalPaint *p = &f->paint;
  char text[96], moon[24];
  const char *area = Where(f, text, sizeof(text));
  const PascalJournalEntry *goal = Goal(f);
  const bool gauge = g_pascal_config.alignment_hints != 0;
  const float h = 78 + (goal ? 34 : 0) + (gauge ? 26 : 0);
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  PascalIcon_Moon(p, x + 40, y + 39, 50, f->state.moon);
  PascalUi_MoonText(f->state.moon, moon, sizeof(moon));
  float right = PascalPaint_Text(p, kPascalFace_Text, 25, x + w - kRight, y + 40, kPascalAlign_Right,
                                 PascalTheme_Dim(), moon);
  if (*area)
    right = fmaxf(right, PascalPaint_Text(p, kPascalFace_Strong, 27, x + w - kRight, y + 9, kPascalAlign_Right,
                                          PascalTheme_Text(), text));
  PascalPaint_TextFit(p, kPascalFace_Strong, 36, x + kInset, y + 18, w - kInset - right - 2 * kRight,
                      kPascalAlign_Left, PascalTheme_Gold(), *area ? area : text);
  if (goal) {
    PascalIcon_Draw(p, kPascalIcon_Quest, x + 40, y + 90, 22, PascalTheme_Gold());
    PascalPaint_TextFit(p, kPascalFace_Text, 25, x + kInset, y + 74, w - kInset - kRight, kPascalAlign_Left,
                        PascalTheme_Text(), PascalUi_WithSides(goal->goal));
  }
  if (gauge) PascalUi_AlignmentGauge(p, x + 24, y + h - 20, w - 48, 8, f->state.alignment_value);
  return h;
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

/* The keys of this mode, or the buttons of a controller if one is there. */
static void KeyHints(PascalFrame *f, float x, float y, float right) {
  static const char *const kWhat[] = {"Database", "Map", "Heal", "Settings"};
  static const PascalAction kActions[] = {kPascalAction_Database, kPascalAction_Map, kPascalAction_Heal,
                                         kPascalAction_Settings};
  const bool offered[] = {true, g_pascal_config.area_map != 0, g_pascal_config.quick_heal != 0, true};
  PascalPaint *p = &f->paint;
  if (PascalSecond_ShowsButtons()) return;
  for (int i = 0; i < 4; i++) {
    const char *key = PascalControls_Name(kActions[i]);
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
  float y = f->strip_y + 6;
  char text[48];
  float x = p->width - f->margin;
  const int upkeep = f->state.exploring || f->page->screen == kPascalScreen_City ? Upkeep() : 0;
  if (upkeep > 0) {
    const int steps = (int)(f->state.magnetite * 10 / (unsigned)upkeep);
    if (steps < kFewSteps) snprintf(text, sizeof(text), "%d steps left", steps);
    else snprintf(text, sizeof(text), "%d.%d per step", upkeep / 10, upkeep % 10);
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
  const int area = PascalRun_IsNuzlocke() ? PascalRun_Area() : -1;
  const bool city = f->page->screen == kPascalScreen_City;
  if (area >= 0 && (f->state.exploring || city)) {
    const bool used = PascalRun_AreaUsed(area);
    x -= 34;
    if (city) x = p->width - f->margin, y -= 36; /* the panel beside the map is too narrow for one line */
    x -= PascalPaint_Text(p, kPascalFace_Text, 22, x, y + 5, kPascalAlign_Right, used ? PascalTheme_Dim()
                          : PascalTheme_Good(), used ? "recruit used" : "recruit available") + 8;
    x -= PascalPaint_Text(p, kPascalFace_Strong, 22, x, y + 5, kPascalAlign_Right, PascalTheme_Text(), "Nuzlocke");
  }
  if (g_pascal_config.key_hints && f->state.exploring && !f->page->windows) KeyHints(f, f->margin, y + 5, x - 30);
}

enum { kButtonWidth = 250, kButtonHeight = 54, kButtonGap = 8 };

/* Once a list is open, only the button it belongs to is left: the list describes its rows on this side. */
static bool OneButton(const PascalFrame *f) {
  return (f->page->cursor_line >= 0 || f->page->coming) && f->page->chosen >= 0 && !PascalUi_Asking(f);
}

float PascalUi_ButtonsLeft(const PascalFrame *f, float y) {
  const int shown = OneButton(f) ? 1 : f->page->buttons;
  if (!shown || PascalLower_IsOn() || y > f->margin + (float)shown * (kButtonHeight + kButtonGap)) return f->paint.width + 100;
  return f->view_x + f->view_w - f->margin - kButtonWidth - 14;
}

int PascalUi_ButtonEffect(const PascalPage *page, int button) {
  if (g_pascal_config.alignment_hints < 2 || page->buttons != 4 || !page->button[2].text ||
      strcmp(page->button[2].text, "TALK")) return 0;
  int effect[2];
  if (button == 0) return PascalAlignment_BattlePreview(effect);
  if (button != 2) return 0;
  PascalAlignment_TalkPreview(effect);
  return effect[0] ? effect[0] : effect[1];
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
  for (int i = 0; i < page->buttons; i++) {
    const int effect = PascalUi_ButtonEffect(page, i);
    if (!effect) continue;
    PascalUi_ChangeText(effect, true, text, sizeof(text));
    PascalUi_Chip(p, x - 26, f->margin + (float)i * (kHeight + kGap) + 10, PascalUi_ChangeColor(effect), text);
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
