#include "remaster/classic.h"

#include <math.h>
#include <string.h>

#include "common_rtl.h"
#include "config.h"
#include "config/runtime_config.h"
#include "display_aspect.h"
#include "gfx/hd_sprites.h"
#include "gfx/layers.h"
#include "gfx/soften.h"
#include "remaster/ui.h"
#include "ui/settings_menu.h"
#include "ui/text.h"

/* All places are in the game's own pixels. The view is what its frame leaves open. */
enum { kViewLeft = 16, kViewTop = 11, kViewRight = 240, kViewBottom = 115 };
/* The inside of the box around the party, or around the letters for a name. */
enum { kTableLeft = 6, kTableTop = 134, kTableRight = 250, kTableBottom = 217 };
/* What the game writes over the view: the moon and the floor, below them money, and at the right the buttons. */
enum { kPanelTop = 11, kMoonLeft = 23, kMoonRight = 66, kMoneyLeft = 16, kMoneyTop = 59, kPanelRight = 72,
       kPanelWide = 80, kPanelBottom = 88, kButtonsLeft = 191, kButtonsTop = 18, kButtonsBottom = 107 };
enum { kSignMiddle = 128, kSignTop = 56, kBorder = 3, kLarge = 4 /* pixels of `whole` for one of the game's */ };

/* Where the game's picture lies on the window: its corner and the size of one of its pixels, in units. */
typedef struct Grid { float x, y, w, h; } Grid;

typedef struct Colors { uint32_t ground, light; } Colors;

static bool s_fills;
static int s_drawn_at; /* the last frame that was put together anew, or 0 */

void PascalClassic_Reset(void) { s_fills = false; }
void PascalClassic_Forget(void) { s_fills = false, s_drawn_at = 0; }
bool PascalClassic_FillsWindow(void) { return s_fills; }

static Grid Moved(const Grid *g, float across, float down) {
  return (Grid){g->x + across * g->w, g->y + down * g->h, g->w, g->h};
}

/* A part of a picture that has `large` pixels for each of the game's, where the grid has it. */
static void Put(PascalPaint *p, const Grid *g, const uint32_t *source, int large, int left, int top, int right,
                int bottom) {
  PascalPaint_Picture(p, source, kPascalFieldWidth * large, left * large, top * large, (right - left) * large,
                      (bottom - top) * large, g->x + (float)left * g->w, g->y + (float)top * g->h,
                      (float)(right - left) * g->w, (float)(bottom - top) * g->h);
}

/* The same for one that is clear in places. */
static void PutClear(PascalPaint *p, const Grid *g, const uint32_t *source, int large, int left, int top, int right,
                     int bottom, float strength) {
  PascalPaint_Cutout(p, source, kPascalFieldWidth * large, left * large, top * large, (right - left) * large,
                     (bottom - top) * large, g->x + (float)left * g->w, g->y + (float)top * g->h,
                     (float)(right - left) * g->w, (float)(bottom - top) * g->h, strength);
}

/* The green of the game's frame as it is now, or 0 where there is none: a scene of its own on black. */
static uint32_t FrameColor(const PascalLayers *l, const PascalPage *page, int x, int y) {
  const bool framed = page->framed || page->screen == kPascalScreen_View || page->screen == kPascalScreen_City ||
      page->screen == kPascalScreen_Status || page->screen == kPascalScreen_Files;
  const uint32_t c = l->pixels[kPascalText][y][x];
  return l->valid && framed && c >> 24 ? c | 0xFF000000u : 0;
}

/* The lit edge of the frame, for its green. */
static uint32_t Lit(uint32_t ground) {
  const uint32_t r = (ground >> 16 & 255) * 0x63 / 0x39, g = (ground >> 8 & 255) * 0x7B / 0x42,
      b = (ground & 255) * 0x73 / 0x39;
  return 0xFF000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

/* An empty black box as the game frames it. The place is its inside; its lines are as wide as a pixel of the grid. */
static void Box(PascalPaint *p, const Grid *g, float x, float y, float w, float h, const Colors *c) {
  PascalPaint_Fill(p, x - 3 * g->w, y - 3 * g->h, w + 6 * g->w, h + 6 * g->h, 0xFF000000);
  PascalPaint_Fill(p, x - 2 * g->w, y - 2 * g->h, w + 4 * g->w, h + 4 * g->h, c->ground);
  PascalPaint_Fill(p, x - g->w, y - g->h, w + 2 * g->w, h + 2 * g->h, c->light);
  PascalPaint_Fill(p, x - g->w, y - g->h, w + g->w, h + g->h, 0xFF000000);
}

/* ---- The game's picture in parts ---- */

/* Whether a window covers this pixel. */
static bool InWindow(const PascalLayers *l, const PascalPage *page, int x, int y) {
  const int row = l->row[kPascalText][y] >> 3, column = x >> 3;
  for (int i = 0; i < page->windows && i < kPascalWindows; i++) {
    const PascalWindow *w = &page->window[i];
    if (row >= w->top && row <= w->bottom && column >= w->left && column <= w->right) return true;
  }
  return false;
}

/* The lines that a window takes up now. False if none of it is on the screen. */
static bool WindowLines(const PascalLayers *l, const PascalWindow *w, int *top, int *bottom) {
  *top = *bottom = -1;
  for (int y = 0; y < kPascalFieldHeight; y++) {
    const int row = l->row[kPascalText][y] >> 3;
    if (row < w->top || row > w->bottom) continue;
    if (*top < 0) *top = y;
    *bottom = y + 1;
  }
  return *top >= 0;
}

/* What is written over the view, by itself: `out` is clear elsewhere. */
static void ReadWriting(const PascalLayers *l, const PascalPage *page, uint32_t *out) {
  memset(out, 0, kPascalFieldWidth * kPascalFieldHeight * sizeof(*out));
  for (int y = kViewTop; y < kViewBottom; y++)
    for (int x = kViewLeft; x < kViewRight; x++)
      if (l->pixels[kPascalText][y][x] >> 24 && !InWindow(l, page, x, y))
        out[y * kPascalFieldWidth + x] = l->pixels[kPascalText][y][x];
}

/* A part of it with the English that this port writes there, such as what the computer finds out about a demon. */
static void PutSigns(PascalPaint *p, const Grid *g, const uint32_t *writing, const PascalCanvas *whole, int left,
                     int top, int right, int bottom) {
  static uint32_t pixels[kPascalFieldWidth * kLarge * kViewBottom * kLarge];
  bool any = false;
  for (int y = top; y < bottom; y++)
    for (int x = left; x < right; x++) {
      const bool there = writing[y * kPascalFieldWidth + x] >> 24 != 0;
      any |= there;
      for (int k = 0; k < kLarge; k++) {
        const size_t at = (size_t)(y * kLarge + k) * kPascalFieldWidth * kLarge + (size_t)x * kLarge;
        if (there) memcpy(pixels + at, whole->pixels + at, kLarge * sizeof(*pixels));
        else memset(pixels + at, 0, kLarge * sizeof(*pixels));
      }
    }
  if (any) PutClear(p, g, pixels, kLarge, left, top, right, bottom, 1);
}

/* The blue panel under the moon and the floor. */
static bool HasPanel(const PascalLayers *l) {
  enum { kX = 60, kY = 12 };
  return l->pixels[kPascalInterface][kY][kX] >> 24 != 0;
}

/* The light of both, as the game adds the cursor's bar to what is written there. */
static uint32_t Sum(uint32_t a, uint32_t b) {
  const uint32_t r = (a >> 16 & 255) + (b >> 16 & 255), g = (a >> 8 & 255) + (b >> 8 & 255), l = (a & 255) + (b & 255);
  return 0xFF000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (l > 255 ? 255 : l);
}

/* The lower box without the windows that lie over it, as large as `whole`. */
static const uint32_t *Table(const PascalLayers *l, const PascalPage *page) {
  static uint32_t pixels[kPascalFieldWidth * kLarge * kPascalFieldHeight * kLarge];
  enum { kWidth = kPascalFieldWidth * kLarge };
  for (int y = kTableTop - kBorder; y < kPascalFieldHeight; y++) {
    uint32_t *to = pixels + (size_t)y * kLarge * kWidth;
    for (int x = 0; x < kPascalFieldWidth; x++) {
      uint32_t c = l->pixels[kPascalParty][y][x] | 0xFF000000u;
      if (!InWindow(l, page, x, y)) {
        const uint32_t bar = l->pixels[kPascalInterface][y][x], mark = l->pixels[kPascalSprites][y][x];
        if (bar >> 24) c = Sum(c, bar);
        if (!page->party && mark >> 24) c = mark | 0xFF000000u; /* the ring around a letter */
      }
      for (int k = 0; k < kLarge; k++) to[x * kLarge + k] = c;
    }
    for (int k = 1; k < kLarge; k++) memcpy(to + k * kWidth, to, kWidth * sizeof(*to));
  }
  PascalCanvas canvas = {pixels, kWidth, kPascalFieldHeight * kLarge};
  if (g_pascal_config.english) PascalText_DrawParty(&canvas, kLarge);
  return pixels;
}

/* The scene without what the game lays over it. `large` is how many pixels it has for one of the game's. */
static const uint32_t *Scene(const PascalLayers *l, const uint32_t *field, bool city, int *large) {
  static uint32_t view[kPascalFieldWidth * kPascalFieldHeight],
      enlarged[kPascalFieldWidth * kLarge * kPascalFieldHeight * kLarge];
  if (city) PascalUi_CityScene(l, view);
  else PascalLayers_ComposeView(l, field, view);
  if (city) PascalSoften_Apply(kPascalSoften_View, view, kPascalFieldWidth, kPascalFieldHeight, kPascalFieldWidth);
  else PascalSoften_Apply(kPascalSoften_View, view + kViewTop * kPascalFieldWidth + kViewLeft, kViewRight - kViewLeft,
                          kViewBottom - kViewTop, kPascalFieldWidth);
  *large = 1;
  if (!g_pascal_config.hd_sprites) return view;
  *large = kLarge;
  for (int y = 0; y < kPascalFieldHeight * kLarge; y++)
    for (int x = 0; x < kPascalFieldWidth * kLarge; x++)
      enlarged[y * kPascalFieldWidth * kLarge + x] = view[y / kLarge * kPascalFieldWidth + x / kLarge];
  PascalHdSprites_Draw(enlarged, view, kPascalFieldWidth, kPascalFieldHeight, kLarge);
  return enlarged;
}

/* ---- Drawing ---- */

/* The lower box, `extra` of the game's pixels wider than it was: the columns of the party move apart, letters stay
 * together in the middle. */
static void DrawTable(PascalPaint *p, const Grid *g, const uint32_t *table, bool party, float extra) {
  static const int kColumns[] = {kTableLeft, 30, 102, 163, 195, kTableRight}; /* where no row has anything */
  enum { kGaps = sizeof(kColumns) / sizeof(*kColumns) - 2 };
  if (!party) {
    const Grid middle = Moved(g, extra / 2, 0);
    Put(p, &middle, table, kLarge, kTableLeft, kTableTop, kTableRight, kTableBottom);
    return;
  }
  const float gap = extra / kGaps;
  for (int i = 0; i <= kGaps; i++) {
    const Grid at = Moved(g, gap * (float)i, 0);
    Put(p, &at, table, kLarge, kColumns[i], kTableTop, kColumns[i + 1], kTableBottom);
    if (i == kGaps) break;
    /* Between two columns their edge goes on, and with it the cursor's bar. */
    const int edge = kColumns[i + 1];
    PascalPaint_Picture(p, table, kPascalFieldWidth * kLarge, edge * kLarge, kTableTop * kLarge, 1,
                        (kTableBottom - kTableTop) * kLarge, at.x + (float)edge * at.w, at.y + (float)kTableTop * at.h,
                        gap * at.w, (float)(kTableBottom - kTableTop) * at.h);
  }
}

/* Moved windows without any behind-window NPC/enemy sprites or over-window fire sprites. */
static const uint32_t *Windows(const PascalLayers *l, const PascalPage *page) {
  static uint32_t pixels[kPascalFieldWidth * kLarge * kPascalFieldHeight * kLarge];
  enum { kWidth = kPascalFieldWidth * kLarge };
  for (int y = 0; y < kPascalFieldHeight; y++) {
    uint32_t *to = pixels + (size_t)y * kLarge * kWidth;
    for (int x = 0; x < kPascalFieldWidth; x++) {
      uint32_t c = 0xFF000000u;
      if (InWindow(l, page, x, y)) {
        const uint32_t bg3 = l->pixels[kPascalText][y][x], bar = l->pixels[kPascalInterface][y][x];
        if (bg3 >> 24) c = bg3 | 0xFF000000u;
        if (bar >> 24) c = Sum(c, bar);
      }
      for (int k = 0; k < kLarge; k++) to[x * kLarge + k] = c;
    }
    for (int k = 1; k < kLarge; k++) memcpy(to + k * kWidth, to, kWidth * sizeof(*to));
  }
  PascalCanvas canvas = {pixels, kWidth, kPascalFieldHeight * kLarge};
  if (g_pascal_config.english) PascalText_DrawWindows(&canvas, kLarge);
  return pixels;
}

/* The windows as the game drew them. A demon's fire can burn over one. Where the window has `moved` away from that
 * place, the window is in front. */
static void DrawWindows(PascalPaint *p, const Grid *g, const PascalLayers *l, const PascalPage *page,
                        const PascalCanvas *whole, bool moved) {
  int top, bottom;
  const uint32_t *source = moved && page->windows ? Windows(l, page) : whole->pixels;
  for (int i = 0; i < page->windows && i < kPascalWindows; i++) {
    const PascalWindow *w = &page->window[i];
    if (!WindowLines(l, w, &top, &bottom)) continue;
    Put(p, g, source, kLarge, w->left * 8, top, (w->right + 1) * 8, bottom);
    /* Its outline goes one of the window's own pixels further, over the soft edge of a line that ends right below it. */
    if (!moved)
      PascalPaint_Fill(p, g->x + (float)(w->left * 8) * g->w, g->y + (float)bottom * g->h - 1 / p->scale,
                       (float)((w->right + 1 - w->left) * 8) * g->w, 2 / p->scale, 0xFF000000);
  }
}

/* The original picture in the middle. What is beside it goes on in the color of its frame, if it has one. */
static void DrawWhole(PascalPaint *p, const PascalLayers *l, const PascalPage *page, const PascalCanvas *whole,
                      float aspect, PascalClassicCorner *corner) {
  enum { kX = 3, kY = 10, kMapLeft = 182, kMapTop = 14, kMapSide = 60 };
  Grid g = {0, 0, p->height / kPascalFieldHeight * aspect, p->height / kPascalFieldHeight};
  if (g.w * kPascalFieldWidth > p->width) g.w = p->width / kPascalFieldWidth, g.h = g.w / aspect;
  g.x = (p->width - g.w * kPascalFieldWidth) / 2, g.y = (p->height - g.h * kPascalFieldHeight) / 2;
  const uint32_t left = FrameColor(l, page, kX, kY), right = FrameColor(l, page, kPascalFieldWidth - 1 - kX, kY);
  PascalPaint_Fill(p, 0, 0, p->width, p->height, left && right ? left : 0xFF000000);
  Put(p, &g, whole->pixels, kLarge, 0, 0, kPascalFieldWidth, kPascalFieldHeight);
  *corner = (PascalClassicCorner){(int)((g.x + kMapLeft * g.w) * p->scale), (int)((g.y + kMapTop * g.h) * p->scale),
                                  (int)(kMapSide * g.h * p->scale)};
}

/* What is written over the view, on black, for a box of its own. */
static const uint32_t *OnBlack(const uint32_t *writing) {
  static uint32_t pixels[kPascalFieldWidth * kPascalFieldHeight];
  for (int i = 0; i < kPascalFieldWidth * kPascalFieldHeight; i++) pixels[i] = writing[i] | 0xFF000000u;
  return pixels;
}

/* A part of it in `room` of the game's pixels from `x` on, no larger than it was. Returns the size it got. */
static float Fit(PascalPaint *p, const Grid *g, const uint32_t *source, int left, int top, int right, int bottom,
                 float x, float room, bool middle) {
  const float width = (float)(right - left), size = fminf(1, room / width);
  if (middle) x += (room - width * size) / 2;
  const Grid small = {g->x + (x - (float)left * size) * g->w, g->y + (float)top * (1 - size) * g->h, g->w * size,
                      g->h * size};
  Put(p, &small, source, 1, left, top, right, bottom);
  return size;
}

/* The frame of 1992, wider: the scene in the middle, moon and floor at its left, the buttons at its right and the party
 * below, over the whole width. False if the window is too narrow for that. */
static bool DrawFrame(PascalPaint *p, const PascalLayers *l, const PascalPage *page, const uint32_t *field,
                      const PascalCanvas *whole, float aspect, const Colors *c, PascalClassicCorner *corner) {
  enum { kNarrowest = 300, kUsual = 341, kWidest = 400, kEdge = 3, kGap = 2, kInset = 2 };
  static uint32_t writing[kPascalFieldWidth * kPascalFieldHeight];
  Grid g = {0, 0, p->height / kPascalFieldHeight * aspect, p->height / kPascalFieldHeight};
  float across = p->width / g.w;
  if (across < kNarrowest) return false;
  if (across < kUsual) g.w *= across / kUsual, g.h *= across / kUsual, across = kUsual;
  if (across > kWidest) across = kWidest;
  g.x = (p->width - across * g.w) / 2, g.y = (p->height - kPascalFieldHeight * g.h) / 2;
  const float beside = (across - kPascalFieldWidth) / 2; /* where the game's own picture begins */
  const Grid middle = Moved(&g, beside, 0);
  PascalPaint_Fill(p, 0, 0, p->width, p->height, c->ground);

  int large;
  const uint32_t *scene = Scene(l, field, false, &large);
  const float view_h = (kViewBottom - kViewTop) * g.h, view_y = g.y + kViewTop * g.h;
  Box(p, &g, middle.x + kViewLeft * g.w, view_y, (kViewRight - kViewLeft) * g.w, view_h, c);
  Put(p, &middle, scene, large, kViewLeft, kViewTop, kViewRight, kViewBottom);

  const float left = kEdge + kBorder, room = beside + kViewLeft - 2 * kBorder - kGap - left;
  const float right = across - left - room;
  Box(p, &g, g.x + left * g.w, view_y, room * g.w, view_h, c);
  Box(p, &g, g.x + right * g.w, view_y, room * g.w, view_h, c);
  ReadWriting(l, page, writing);
  const uint32_t *black = OnBlack(writing);
  Fit(p, &g, black, kMoonLeft, kPanelTop, kMoonRight, kMoneyTop, left + kInset, room - kInset, false);
  Fit(p, &g, black, kMoneyLeft, kMoneyTop, kPanelRight, kPanelBottom, left + kInset, room - 2 * kInset, false);
  if (page->buttons)
    Fit(p, &g, black, kButtonsLeft, kButtonsTop, kViewRight, kButtonsBottom, right + kInset, room - 2 * kInset, true);
  else {
    const float side = fminf(room * g.w, view_h) - 2 * kInset * g.h;
    *corner = (PascalClassicCorner){(int)lroundf((g.x + (right + room / 2) * g.w - side / 2) * p->scale),
                                    (int)lroundf((view_y + kInset * g.h) * p->scale), (int)(side * p->scale)};
  }
  const int end = page->buttons ? kButtonsLeft - 1 : kViewRight;
  PutSigns(p, &middle, writing, whole, kPanelRight, kViewTop, end, kViewBottom);
  PutSigns(p, &middle, writing, whole, kViewLeft, kPanelBottom, kPanelRight, kViewBottom);

  const float extra = across - kPascalFieldWidth;
  Box(p, &g, g.x + kTableLeft * g.w, g.y + kTableTop * g.h, (kTableRight - kTableLeft + extra) * g.w,
      (kTableBottom - kTableTop) * g.h, c);
  DrawTable(p, &g, Table(l, page), page->party, extra);
  DrawWindows(p, &middle, l, page, whole, false);
  return true;
}

/* The windows over a scene that ends at `floor`. As in 1992 they begin at its end and may go on over the table, so that
 * whoever talks can be seen. A list with the buttons beside it, such as of spells, stands on the table instead. */
static Grid PlaceWindows(const PascalPaint *p, const Grid *g, const PascalLayers *l, const PascalPage *page,
                         float floor) {
  enum { kLow = 100, kLowest = 212, kGap = 4, kStrip = 6 };
  enum { kWithButtons = 304 }; /* a window, and a row of buttons at either side */
  int bottom = 0;
  for (int i = 0, from, to; i < page->windows && i < kPascalWindows; i++)
    if (WindowLines(l, &page->window[i], &from, &to) && to > bottom) bottom = to;
  Grid at = {p->width / 2 - kPascalFieldWidth / 2 * g->w, (1 - kViewTop) * g->h, g->w, g->h};
  if (bottom < kLow) return at;
  const int strip = g_pascal_config.hud ? kStrip : 0;
  at.y = fminf(p->height - (float)(kLowest + kGap + strip) * g->h, floor - kViewBottom * g->h);
  const bool talks = page->chosen >= 0 && !strcmp(page->button[page->chosen].latin, "TALK");
  if (page->buttons && !talks && p->width >= kWithButtons * g->w)
    at.y = fminf(at.y, floor - (float)(bottom + kGap) * g->h);
  return at;
}

/* The scene as wide as the window, with everything else in the size it had over it, and the table below. */
static void DrawScene(PascalPaint *p, const PascalLayers *l, const PascalPage *page, const uint32_t *field,
                      const PascalCanvas *whole, float aspect, const Colors *c, PascalClassicCorner *corner) {
  enum { kLeastBelow = 300, kSill = 4 };
  static uint32_t writing[kPascalFieldWidth * kPascalFieldHeight];
  const bool city = page->screen == kPascalScreen_City;
  Grid g = {0, 0, p->height / kPascalFieldHeight * aspect, p->height / kPascalFieldHeight};
  if (g.w * kPascalFieldWidth > p->width) g.w = p->width / kPascalFieldWidth, g.h = g.w / aspect;
  int large, left = kViewLeft, top = kViewTop, right = kViewRight, bottom = kViewBottom;
  if (city) PascalUi_CityPart(&left, &top, &right, &bottom);
  const uint32_t *scene = Scene(l, field, city, &large);
  const float shape = (float)(right - left) * aspect / (float)(bottom - top);
  const float most = p->height - (city ? 0 : kLeastBelow);
  float w = p->width, h = w / shape;
  if (h > most) h = most, w = h * shape;
  const float x = (p->width - w) / 2;
  if (x > 0) {
    PascalPaint_Fill(p, 0, 0, x, h, c->ground);
    PascalPaint_Fill(p, x + w, 0, x, h, c->ground);
  }
  PascalPaint_Fill(p, 0, h, p->width, p->height - h, c->ground);
  const Grid far = {x - (float)left * w / (float)(right - left), -(float)top * h / (float)(bottom - top),
                    w / (float)(right - left), h / (float)(bottom - top)};
  Put(p, &far, scene, large, left, top, right, bottom);
  if (x > 0) {
    PascalPaint_Fill(p, x - kSill, 0, kSill, h, 0xFF000000);
    PascalPaint_Fill(p, x + w, 0, kSill, h, 0xFF000000);
  }
  if (h < p->height) {
    PascalPaint_Fill(p, 0, h, p->width, kSill, 0xFF000000);
    PascalPaint_Fill(p, 0, h + kSill, p->width, kSill, c->light);
  }

  ReadWriting(l, page, writing);
  const Grid at_left = {x - kViewLeft * g.w, -kViewTop * g.h, g.w, g.h};
  const Grid at_right = {x + w - kViewRight * g.w, -kViewTop * g.h, g.w, g.h};
  if (city) { /* the moon above, the place below */
    enum { kMiddle = 112, kCityBottom = 210, kTextLeft = 20, kTextTop = 16, kTextRight = 236, kTextBottom = 206 };
    const uint32_t *panels = l->pixels[kPascalInterface][0], *text = l->pixels[kPascalText][0];
    const Grid below = {at_right.x, h - kCityBottom * g.h, g.w, g.h};
    if (!page->windows) {
      PutClear(p, &at_left, panels, 1, kViewLeft, kViewTop, kViewRight, kMiddle, 0.5f);
      PutClear(p, &below, panels, 1, kViewLeft, kMiddle, kViewRight, kCityBottom, 0.5f);
      PutClear(p, &at_left, text, 1, kTextLeft, kTextTop, kTextRight, kMiddle, 1);
      PutClear(p, &below, text, 1, kTextLeft, kMiddle, kTextRight, kTextBottom, 1);
    }
  } else {
    if (HasPanel(l))
      PutClear(p, &at_left, l->pixels[kPascalInterface][0], 1, kViewLeft, kViewTop, kPanelWide, kPanelBottom, 0.5f);
    PutClear(p, &at_left, writing, 1, kViewLeft, kViewTop, kPanelRight, kPanelBottom, 1);
    if (page->buttons) PutClear(p, &at_right, writing, 1, kButtonsLeft - 1, kViewTop, kViewRight, kButtonsBottom, 1);
    const Grid signs = {p->width / 2 - kSignMiddle * g.w, (float)(kSignTop - kViewTop) * far.h - kSignTop * g.h, g.w,
                        g.h};
    const int end = page->buttons ? kButtonsLeft - 1 : kViewRight;
    PutSigns(p, &signs, writing, whole, kPanelRight, kViewTop, end, kViewBottom);
    PutSigns(p, &signs, writing, whole, kViewLeft, kPanelBottom, kPanelRight, kViewBottom);
    if (!page->buttons) {
      enum { kSide = 60, kAway = 8 };
      const float side = kSide * g.h;
      *corner = (PascalClassicCorner){(int)lroundf((x + w - side - kAway * g.w) * p->scale),
                                      (int)lroundf(kAway * g.h * p->scale), (int)(side * p->scale)};
    }

    /* The table is as large as what is left below allows. */
    enum { kAround = 8 };
    const float room = p->height - h - 2 * kSill - 2 * kAround;
    Grid t = {0, 0, 0, room / (float)(kTableBottom - kTableTop + 2 * kBorder)};
    t.w = t.h * aspect;
    const float narrow = (float)(kTableRight - kTableLeft + 2 * kBorder);
    if (t.w * narrow > p->width - 2 * kAround) t.w = (p->width - 2 * kAround) / narrow, t.h = t.w / aspect;
    const float extra = fminf((p->width - 2 * kAround) / t.w - narrow, 0.55f * (p->width / t.w - narrow));
    const float inside = narrow - 2 * kBorder + extra;
    t.x = (p->width - inside * t.w) / 2 - kTableLeft * t.w;
    t.y = h + 2 * kSill + kAround + (float)(kBorder - kTableTop) * t.h;
    Box(p, &t, t.x + kTableLeft * t.w, t.y + kTableTop * t.h, inside * t.w, (float)(kTableBottom - kTableTop) * t.h, c);
    DrawTable(p, &t, Table(l, page), page->party, extra);
  }
  const Grid windows = PlaceWindows(p, &g, l, page, h);
  DrawWindows(p, &windows, l, page, whole, true);
}

static void Hand(const PascalPaint *p, SnesDesktopPresentSurface *out) {
  *out = (SnesDesktopPresentSurface){.pixels = p->pixels, .width = p->pixel_width, .height = p->pixel_height,
                                     .pitch = (size_t)p->pixel_width * sizeof(uint32_t)};
  s_fills = true;
}

static float PixelAspect(void) {
  int across, down;
  SnesDisplayAspect_GetPixelAspect(SnesDisplayAspect_Clamp(g_config.display_aspect), &across, &down);
  return (float)across / (float)down;
}

bool PascalClassic_Present(const uint32_t *field, const PascalCanvas *whole, bool only_whole, int drawable_width,
                           int drawable_height, PascalClassicCorner *corner, SnesDesktopPresentSurface *out) {
  enum { kLeast = 540, kMost = 1440, kMostWide = 7680, kFrameX = 3, kFrameY = 60, kTableX = 1, kTableY = 170,
         kGap = 6 };
  static PascalPaint paint;
  PascalPaint *p = &paint;
  *corner = (PascalClassicCorner){0};
  s_fills = false;
  const PascalLayers *l = PascalLayers_Get();
  if (!l || drawable_width < drawable_height || drawable_height <= 0) return false;
  const int height = drawable_height < kLeast ? kLeast : drawable_height > kMost ? kMost : drawable_height;
  int width = (int)lroundf((float)drawable_width * (float)height / (float)drawable_height);
  if (width > kMostWide) width = kMostWide;
  const bool same_size = p->pixel_width == width && p->pixel_height == height;
  if (!PascalPaint_Begin(p, width, height)) return false;
  p->fade = 1; /* the colors here are the game's, and dark when it is */
  const PascalPage *page = PascalPage_Read(l, g_pascal_config.english);
  const float aspect = PixelAspect();
  const uint32_t ground = FrameColor(l, page, kFrameX, kFrameY);
  const Colors colors = {ground, Lit(ground)};
  const bool view = page->screen == kPascalScreen_View && l->shown & 1 << kPascalParty &&
      l->pixels[kPascalParty][kTableY][kTableX] >> 24;
  const bool city = page->screen == kPascalScreen_City && g_pascal_config.remaster == kPascalScreenMode_ClassicScene;
  const bool anew = !only_whole && ground && (view || city);
  const int now = snes_frame_counter;
  const bool between = !only_whole && (page->framed || page->screen == kPascalScreen_View);
  if (!anew && between && same_size && s_drawn_at && now >= s_drawn_at && now - s_drawn_at <= kGap) {
    corner->side = -1; /* the game only clears its screen, or the table, for the next page */
    Hand(p, out);
    return true;
  }
  s_drawn_at = anew && !PascalMenu_IsOpen() ? now : 0;
  if (!anew) DrawWhole(p, l, page, whole, aspect, corner);
  else if (g_pascal_config.remaster == kPascalScreenMode_ClassicScene)
    DrawScene(p, l, page, field, whole, aspect, &colors, corner);
  else if (!DrawFrame(p, l, page, field, whole, aspect, &colors, corner)) DrawWhole(p, l, page, whole, aspect, corner);
  PascalSoften_Apply(kPascalSoften_Wide, p->pixels, width, height, width);
  Hand(p, out);
  return true;
}
