#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/alignment.h"
#include "gfx/layers.h"
#include "remaster/ui.h"
#include "snes_osd.h"
#include "ui/speed.h"

/* Short notices at the top of the picture, and what an answer will do to the alignment. */

enum { kNoticeFrames = 240, kFade = 20 };

static struct { char text[96]; uint32_t color; int start; bool on; } s_notice;

void PascalUi_Notify(const char *text, uint32_t color) {
  if (RtlSpeculativeFrame() || PascalLayers_IsSpeculativePresent()) return;
  if (!PascalConfig_IsWide()) snes_osd_push(text, kNoticeFrames * 1000 / 60); /* the framework's own line */
  snprintf(s_notice.text, sizeof(s_notice.text), "%s", text);
  s_notice.color = color, s_notice.start = snes_frame_counter, s_notice.on = true;
}

void PascalUi_NotifyWhile(const char *text, uint32_t color) {
  if (RtlSpeculativeFrame() || PascalLayers_IsSpeculativePresent()) return;
  const bool same = !strcmp(s_notice.text, text);
  if (s_notice.on && !same) return;
  const int start = s_notice.start;
  const bool on = s_notice.on;
  PascalUi_Notify(text, color);
  if (on) s_notice.start = snes_frame_counter - start > kFade ? snes_frame_counter - kFade : start;
}

uint32_t PascalUi_ChangeColor(int tenths) { return tenths < 0 ? PascalTheme_Law() : tenths > 0 ? PascalTheme_Chaos()
                                           : PascalTheme_Dim(); }

void PascalUi_ChangeText(int tenths, bool certain, char *out, size_t size) {
  const int points = tenths < 0 ? -tenths : tenths;
  const char *side = PascalUi_SideName(tenths < 0 ? kPascalLeaning_Law : kPascalLeaning_Chaos), *maybe = certain ? "" : "?";
  if (!tenths) snprintf(out, size, "%s", certain ? "No change" : "Depends");
  else if (g_pascal_config.alignment_hints < 3) snprintf(out, size, "Toward %s%s", side, maybe);
  else if (points % 10) snprintf(out, size, "%s +%d.%d%s", side, points / 10, points % 10, maybe);
  else snprintf(out, size, "%s +%d%s", side, points / 10, maybe);
}

static int s_known = -1; /* the hero's alignment the player was last told about */
static int s_settled, s_seen;

void PascalUi_ForgetAlignment(void) {
  s_known = -1;
  s_settled = s_seen = 0;
  s_notice.on = false;
}

/* Watches the hero's alignment. Loading a game moves it too, but by way of other screens. */
static void WatchAlignment(const PascalFrame *f) {
  enum { kSettle = 20, kLargest = 640 };
  const int now = PascalAlignment_Tenths();
  if (!f->state.in_game || (f->page->screen != kPascalScreen_View && f->page->screen != kPascalScreen_City)) {
    if (!f->state.in_game || f->page->screen == kPascalScreen_Other) s_known = -1;
    return;
  }
  if (s_known < 0) s_known = s_seen = now;
  s_settled = now == s_seen ? s_settled + 1 : 0;
  s_seen = now;
  if (s_settled < kSettle || now == s_known) return;
  const int change = now - s_known;
  const PascalLeaning before = PascalAlignment_Leaning(s_known / 10), after = PascalAlignment_Leaning(now / 10);
  s_known = now;
  if (change > kLargest || change < -kLargest || !g_pascal_config.alignment_hints) return;
  char text[96], amount[32];
  PascalUi_ChangeText(change, true, amount, sizeof(amount));
  if (before != after) snprintf(text, sizeof(text), "%s  \xC2\xB7  your alignment is now %s", amount,
                                PascalUi_SideName(after));
  else snprintf(text, sizeof(text), "%s", amount);
  PascalUi_Notify(text, PascalUi_ChangeColor(change));
}

/* For as long as the game runs faster. */
static void SpeedSign(PascalPaint *p) {
  const float fade = p->fade, middle = p->width * 0.72f; /* between the enemies and the map */
  const char *sign = PascalSpeed_Sign();
  if (!sign) return;
  const float half = PascalPaint_TextWidth(p, kPascalFace_Strong, 27, sign) / 2 + 18;
  p->fade = 1;
  PascalUi_Box(p, kPascalBox_Tag, middle - half, 5, 2 * half, 38, PascalTheme_Gold());
  PascalPaint_Text(p, kPascalFace_Strong, 27, middle, 8, kPascalAlign_Center, PascalTheme_Text(), sign);
  p->fade = fade;
}

void PascalUi_Notices(PascalFrame *f) {
  PascalPaint *p = &f->paint;
  SpeedSign(p);
  if (!PascalLayers_IsSpeculativePresent()) WatchAlignment(f);
  const int age = snes_frame_counter - s_notice.start;
  if (age < 0 || age > kNoticeFrames) s_notice.on = false;
  if (!s_notice.on) return;
  const float fade = p->fade, shown = fminf(1, fminf((float)(age + 1) / kFade, (float)(kNoticeFrames - age) / kFade));
  p->fade = fade * shown;
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 32, s_notice.text) + 96, x = (p->width - w) / 2;
  const float y = f->margin + 96 - 18 * (1 - shown);
  PascalUi_Box(p, kPascalBox_Window, x, y, w, 58, s_notice.color);
  PascalIcon_Draw(p, kPascalIcon_Bead, x + 34, y + 29, 33, s_notice.color);
  PascalPaint_Text(p, kPascalFace_Strong, 32, x + 64, y + 9, kPascalAlign_Left, PascalTheme_Text(), s_notice.text);
  p->fade = fade;
}

float PascalUi_Chip(PascalPaint *p, float right, float y, uint32_t color, const char *text) {
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 23, text) + 44;
  PascalUi_Box(p, kPascalBox_Tag, right - w, y, w, 34, color);
  PascalIcon_Draw(p, kPascalIcon_Bead, right - w + 17, y + 17, 22, color);
  PascalPaint_Text(p, kPascalFace_Strong, 23, right - 12, y + 3, kPascalAlign_Right, PascalTheme_Text(), text);
  return w;
}
