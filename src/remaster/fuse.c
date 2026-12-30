#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/demons.h"
#include "game/fusion.h"
#include "remaster/ui.h"
#include "ui/script.h"

/* The lists of the fusion house on a page of their own: every row says what it would make. */

enum { kRow = 52, kPad = 26 };

static const char *NameOf(int demon, bool item) {
  if (!item && demon == PASCAL_FUSION_DOG) return PascalUi_DogName();
  const char *name = !item && demon >= 0x100 ? PascalUi_NameOf(kPascalThing_Boss, demon - 0x100)
      : PascalUi_NameOf(item ? kPascalThing_Item : kPascalThing_Demon, demon);
  return name ? name : "?";
}

static uint32_t Judge(const PascalFusionResult *r, char *text, size_t size) {
  const char *note = "";
  uint32_t color = PascalTheme_Text();
  if (r->kind == kPascalFusion_Impossible) {
    snprintf(text, size, "\xE2\x80\x94");
    return PascalTheme_Dim();
  }
  if (r->kind == kPascalFusion_Unknown) {
    snprintf(text, size, "Random result");
    return PascalTheme_Gold();
  }
  if (r->kind == kPascalFusion_Broken) {
    /* a fault of the original: it waits forever on the page of the result */
    snprintf(text, size, "The game would freeze");
    return PascalTheme_Bad();
  }
  if (r->kind == kPascalFusion_Item) {
    snprintf(text, size, "%s", NameOf(r->item, true));
    return PascalTheme_Gold();
  }
  if (r->too_strong) note = "  level too high", color = PascalTheme_Bad();
  else if (r->twin) note = "  already have one", color = PascalTheme_Bad();
  else if (r->opposed) note = "  opposed alignment", color = PascalTheme_Gold();
  snprintf(text, size, "%s  Lv %d%s", NameOf(r->demon, false), r->level, note);
  return color;
}

static void DrawResult(PascalFrame *f, const PascalFusionScreen *s, float x, float y, float w) {
  PascalPaint *p = &f->paint;
  const PascalFusionResult *r = &s->result;
  if (r->demon >= 0 && r->kind != kPascalFusion_Broken) {
    y += PascalUi_DemonPage(p, r->demon, g_pascal_config.fusion_results == kPascalTell_All, x, y, w) + 14;
  } else {
    char text[96];
    const uint32_t color = Judge(r, text, sizeof(text));
    if (r->kind == kPascalFusion_Impossible) snprintf(text, sizeof(text), "No fusion possible");
    /* what tells about an item begins with its name */
    const float told = r->item >= 0 ? PascalUi_Details(p, kPascalThing_Item, r->item, x, y, w, true) : 0;
    if (told > 0) y += told + 14;
    else PascalPaint_Text(p, kPascalFace_Strong, 36, x, y, kPascalAlign_Left, color, text), y += 60;
    if (r->kind == kPascalFusion_Broken) {
      PascalPaint_TextFit(p, kPascalFace_Text, 27, x, y, w, kPascalAlign_Left, PascalTheme_Text(),
                          "A bug in the original game: fusing these three freezes it. Choose others.");
      y += 40;
    }
  }
  if (r->kind == kPascalFusion_Unknown && s->picked_count + 1 >= 2) {
    enum { kAll = 64, kShown = 12 };
    PascalFusionOutcome out[kAll];
    const int a = s->picked[0].demon, b = s->picked_count > 1 ? s->picked[1].demon : s->rows[s->cursor].demon;
    const int c = s->picked_count > 1 ? s->rows[s->cursor].demon : -1,
        n = PascalFusion_Outcomes(NULL, a, b, c, out, kAll);
    char text[96];
    int known = 0, others = 0;
    for (int i = 0; i < n; i++) {
      known += out[i].permille;
      if (i >= kShown && n > kShown + 1) {
        others += out[i].permille;
        continue;
      }
      snprintf(text, sizeof(text), "%d.%d%%  %s", out[i].permille / 10, out[i].permille % 10,
               NameOf(out[i].demon, false));
      PascalPaint_Text(p, kPascalFace_Text, 27, x, y, kPascalAlign_Left, PascalTheme_Text(), text);
      y += 36;
    }
    if (others) {
      snprintf(text, sizeof(text), "%d.%d%%  one of %d others", others / 10, others % 10, n - kShown);
      PascalPaint_Text(p, kPascalFace_Text, 27, x, y, kPascalAlign_Left, PascalTheme_Dim(), text);
      y += 36;
    }
    if (n && known < 990) { /* draws that find no demon */
      snprintf(text, sizeof(text), "%d%%  no demon: the game may freeze. Save first.", (1000 - known + 5) / 10);
      PascalPaint_TextFit(p, kPascalFace_Text, 27, x, y + 8, w, kPascalAlign_Left, PascalTheme_Bad(), text);
      y += 44;
    }
  }
  if (r->alignment && g_pascal_config.alignment_hints > 1) {
    char text[48];
    PascalUi_ChangeText(r->alignment, true, text, sizeof(text));
    PascalUi_Chip(p, x + w, y, PascalUi_ChangeColor(r->alignment), text);
  }
}

/* The first of two: what it makes with each of the others. */
static void DrawPartners(PascalFrame *f, const PascalFusionScreen *s, float x, float y, float w) {
  PascalPaint *p = &f->paint;
  const int first = s->rows[s->cursor].demon;
  char text[96];
  snprintf(text, sizeof(text), "%s with\xE2\x80\xA6", NameOf(first, false));
  PascalPaint_Text(p, kPascalFace_Strong, 34, x, y, kPascalAlign_Left, PascalTheme_Gold(), text);
  y += 56;
  for (int i = 0; i < s->row_count; i++) {
    PascalFusionResult r;
    if (i == s->cursor) continue;
    PascalFusion_Two(NULL, first, s->rows[i].demon, &r);
    const uint32_t color = Judge(&r, text, sizeof(text));
    PascalPaint_TextFit(p, kPascalFace_Text, 28, x, y, w * 0.4f - 10, kPascalAlign_Left, PascalTheme_Dim(),
                        NameOf(s->rows[i].demon, false));
    PascalPaint_TextFit(p, kPascalFace_Text, 28, x + w * 0.4f, y, w * 0.6f, kPascalAlign_Left, color, text);
    y += 44;
  }
}

/* The list to draw. The game writes one line by line and takes it away again in the same manner; here the one that was
 * there stays until the next is complete. NULL while there is none, and *opens if the house is on its way to one. */
static PascalFusionScreen s_shown;
static bool s_any;

void PascalUi_ForgetFusion(void) {
  memset(&s_shown, 0, sizeof(s_shown));
  s_any = false;
}

static const PascalFusionScreen *TheList(const PascalPage *page, bool *opens) {
  PascalFusionScreen now;
  bool choosing;
  *opens = PascalFusion_Opens(&choosing) && (choosing || (page->screen == kPascalScreen_Other && page->empty));
  if (PascalFusion_Screen(&now) && now.stage <= kPascalFusionStage_Third && now.cursor >= 0 &&
      now.cursor < now.row_count) {
    if (now.waits || !s_any || now.stage != s_shown.stage) s_shown = now;
    return s_any = true, &s_shown;
  }
  s_any = s_any && choosing;
  return s_any ? &s_shown : NULL;
}

bool PascalUi_Fusion(PascalFrame *f) {
  const bool tell = g_pascal_config.fusion_results != 0;
  bool opens;
  const PascalFusionScreen *s = TheList(f->page, &opens);
  if (!s && !opens) return false;
  PascalPaint *p = &f->paint;
  const float m = 40, top = 128, bottom = p->height - 40, left = (p->width - 2 * m) * 0.52f;
  char text[96];
  PascalUi_Ground(p, 0, 0, p->width, p->height);
  if (!s) return true;
  PascalUi_Header(p, 104);
  static const char *const kAsk[] = {"Choose the first demon", "Choose the second demon", "Choose the third demon"};
  PascalPaint_Text(p, kPascalFace_Strong, 44, m, 28, kPascalAlign_Left, PascalTheme_Text(),
                   s->demons == 1 && !s->stage ? "Choose the sword" : kAsk[s->stage]);
  *text = 0;
  for (int i = 0; i < s->picked_count; i++)
    snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s  +  ",
             NameOf(s->picked[i].demon, s->demons == 1 && !i));
  PascalPaint_Text(p, kPascalFace_Strong, 34, p->width - m, 35, kPascalAlign_Right, PascalTheme_Gold(), text);

  PascalUi_Box(p, kPascalBox_Inset, m, top, left, bottom - top, PascalTheme_Edge());
  const float x = m + kPad, w = left - 2 * kPad;
  const int room = (int)((bottom - top - 30) / kRow), first = s->cursor >= room ? s->cursor - room + 1 : 0;
  float y = top + 18;
  for (int i = first; i < s->row_count && i < first + room; i++, y += kRow) {
    const bool sword = s->demons == 1 && s->stage == kPascalFusionStage_First;
    if (i == s->cursor) PascalUi_Cursor(p, x - 14, y - 2, w + 28, kRow - 5);
    PascalPaint_TextFit(p, kPascalFace_Strong, 31, x, y + 3, w * 0.36f, kPascalAlign_Left, PascalTheme_Text(),
                        NameOf(s->rows[i].demon, sword));
    if (sword) continue;
    PascalDemon d;
    if (s->rows[i].demon >= 0x100 ? PascalBoss_Read(s->rows[i].demon - 0x100, &d)
                                  : PascalDemon_Read(s->rows[i].demon, &d)) {
      const char *race = PascalUi_NameOf(kPascalThing_Class, d.race);
      snprintf(text, sizeof(text), "%s %d", race ? race : "", d.level);
      PascalPaint_TextFit(p, kPascalFace_Text, 25, x + w * 0.38f, y + 8, w * 0.2f, kPascalAlign_Left,
                          PascalTheme_RowInk(i == s->cursor, PascalTheme_Dim()), text);
    }
    if (!tell) continue;
    PascalFusionResult r;
    if (!PascalFusion_ScreenRow(s, i, &r) && r.kind == kPascalFusion_Impossible && !s->picked_count) continue;
    if (s->picked_count + 1 < s->demons) continue; /* a third is still to come */
    const uint32_t color = PascalTheme_RowInk(i == s->cursor, Judge(&r, text, sizeof(text)));
    PascalPaint_TextFit(p, kPascalFace_Text, 27, x + w * 0.6f, y + 6, w * 0.4f, kPascalAlign_Left, color, text);
  }
  const float rx = m + left + 18, rw = p->width - m - rx;
  PascalUi_Box(p, kPascalBox_Inset, rx, top, rw, bottom - top, PascalTheme_Edge());
  if (tell && s->complete) DrawResult(f, s, rx + kPad, top + 20, rw - 2 * kPad);
  else if (tell && s->demons == 2) DrawPartners(f, s, rx + kPad, top + 20, rw - 2 * kPad);
  else if (s->demons > 1 || s->stage != kPascalFusionStage_First)
    PascalUi_DemonPage(p, s->rows[s->cursor].demon, false, rx + kPad, top + 20, rw - 2 * kPad);
  else PascalUi_Details(p, kPascalThing_Item, s->rows[s->cursor].demon, rx + kPad, top + 20, rw - 2 * kPad, true);
  return true;
}
