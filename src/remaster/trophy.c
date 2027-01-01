#include <math.h>
#include <stdio.h>

#include "remaster/ui.h"
#include "ui/achievements.h"
#include "ui/second_window.h"

/* News of achievements: a box at the top of the picture for some seconds. */

void PascalUi_Cup(PascalPaint *p, float x, float y, float size, uint32_t color) {
  const float s = size / 16;
  const PascalPoint bowl[] = {{x + 3.6f * s, y + 1.5f * s}, {x + 12.4f * s, y + 1.5f * s}, {x + 11.6f * s, y + 7 * s},
                              {x + 9 * s, y + 9.6f * s}, {x + 7 * s, y + 9.6f * s}, {x + 4.4f * s, y + 7 * s}};
  PascalPaint_Ring(p, x + 3.6f * s, y + 5 * s, 2.6f * s, 1.2f * s, color);
  PascalPaint_Ring(p, x + 12.4f * s, y + 5 * s, 2.6f * s, 1.2f * s, color);
  PascalPaint_Shape(p, bowl, 6, color);
  PascalPaint_Fill(p, x + 7.2f * s, y + 9.4f * s, 1.6f * s, 2.8f * s, color);
  PascalPaint_Fill(p, x + 4.6f * s, y + 12.2f * s, 6.8f * s, 2 * s, color);
}

enum { kTall = 104 };

/* The buttons of a touch screen lie over the picture. */
static int Top(void) { return PascalSecond_ShowsButtons() ? 100 : 12; }
int PascalUi_ToastEnd(void) { return Top() + kTall; }

void PascalUi_Toast(PascalPaint *p, const PascalToast *t, float over) {
  enum { kText = 106 /* where it begins, right of the cup */ };
  const float kFade = 0.06f, shown = fminf(1, fminf(over, 1 - over) / kFade), fade = p->fade;
  char points[16] = "";
  if (t->points) snprintf(points, sizeof(points), "%d", t->points);
  const float number = *points ? PascalPaint_TextWidth(p, kPascalFace_Strong, 32, points) + 40 : 0;
  const float widest = fmaxf(PascalPaint_TextWidth(p, kPascalFace_Strong, 32, t->title),
                             PascalPaint_TextWidth(p, kPascalFace_Text, 26, t->text));
  const float w = fminf(widest + kText + 26 + number, p->width - 80), most = w - kText - 26 - number;
  const float x = (p->width - w) / 2, y = (float)Top() - 12 * (1 - shown); /* the party stays in sight */
  p->fade = fade * shown;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, kTall, PascalTheme_Gold());
  PascalUi_Cup(p, x + 24, y + 20, 62, PascalTheme_Gold());
  PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + kText, y + 14, most, kPascalAlign_Left, PascalTheme_Text(),
                      t->title);
  PascalPaint_TextFit(p, kPascalFace_Text, 26, x + kText, y + 56, most, kPascalAlign_Left, PascalTheme_Dim(), t->text);
  if (*points) PascalPaint_Text(p, kPascalFace_Strong, 32, x + w - 26, y + 32, kPascalAlign_Right, PascalTheme_Gold(),
                                points);
  p->fade = fade;
}
