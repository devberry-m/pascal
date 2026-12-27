#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/journal.h"
#include "game/places.h"
#include "gfx/soften.h"
#include "remaster/lower.h"
#include "remaster/ui.h"
#include "snes/ppu.h"

/* The city: the game's own map without its frame, the names of the buildings on it, and the
 * party beside it. */

extern struct Ppu *g_ppu;

/* The part of the map that is drawn in full; the game hides the rim behind its frame. Its place on the screen
 * starts over every so many squares. */
enum { kLeft = 8, kTop = 8, kWidth = 248, kHeight = 208, kSquare = 16, kWorld = 1024, kRepeat = kWorld / kSquare };

static uint32_t Mix(uint32_t a, uint32_t b) { return 0xFF000000u | (((a & 0xFEFEFE) + (b & 0xFEFEFE)) >> 1); }

/* The domes over the districts are half clear, everything else is not. */
void PascalUi_CityScene(const PascalLayers *l, uint32_t *out) {
  const bool dome = l->shown & 1 << kPascalFigures;
  for (int y = 0; y < kPascalFieldHeight; y++)
    for (int x = 0; x < kPascalFieldWidth; x++, out++) {
      const uint32_t sprite = l->pixels[kPascalSprites][y][x], over = l->pixels[kPascalFigures][y][x],
          view = l->pixels[kPascalView][y][x];
      *out = sprite >> 24 ? sprite | 0xFF000000u : over >> 24 && dome ? Mix(over, view) : view | 0xFF000000u;
    }
}

void PascalUi_CityPart(int *left, int *top, int *right, int *bottom) {
  *left = kLeft, *top = kTop, *right = kLeft + kWidth, *bottom = kTop + kHeight;
}

/* Where a square of the city lies in the game's picture. */
static void Place(int x, int y, int *px, int *py) {
  *px = (x * kSquare - (int)g_ppu->hScroll[kPascalView]) & (kWorld - 1);
  *py = (y * kSquare - (int)g_ppu->vScroll[kPascalView] - 1) & (kWorld - 1);
  if (*px >= kWorld / 2) *px -= kWorld;
  if (*py >= kWorld / 2) *py -= kWorld;
}

static void Tag(PascalPaint *p, float x, float y, uint32_t edge, const char *text) {
  text = PascalUi_WithSides(text);
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 22, text) + 22;
  PascalUi_Box(p, kPascalBox_Tag, x - w / 2, y - 34, w, 32, edge);
  PascalPaint_Text(p, kPascalFace_Strong, 22, x, y - 32, kPascalAlign_Center, PascalTheme_Text(), text);
}

static bool IsGoal(int x, int y) {
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  for (int i = 0; goal && i < goal->place_count; i++)
    if (goal->places[i].city && goal->places[i].x == x && goal->places[i].y == y) return true;
  return false;
}

void PascalUi_City(PascalFrame *f, const PascalLayers *layers) {
  enum { kMaxEntrances = 160, kLeastSide = 380 };
  static uint32_t view[kPascalFieldWidth * kPascalFieldHeight];
  static PascalEntrance entrance[kMaxEntrances];
  PascalPaint *p = &f->paint;
  PascalUi_CityScene(layers, view);
  PascalSoften_Apply(kPascalSoften_View, view + kTop * kPascalFieldWidth + kLeft, kWidth, kHeight, kPascalFieldWidth);
  float w = p->height * f->pixel_aspect * kWidth / kHeight, h = p->height;
  if (w > p->width - kLeastSide) w = p->width - kLeastSide, h = w * kHeight / kWidth / f->pixel_aspect;
  const float fade = p->fade, sx = w / kWidth, sy = h / kHeight, top = (p->height - h) / 2;
  PascalUi_Ground(p, 0, 0, p->width, p->height);
  p->fade = 1;
  PascalPaint_Picture(p, view, kPascalFieldWidth, kLeft, kTop, kWidth, kHeight, 0, top, w, h);
  p->fade = fade;
  f->view_x = 0, f->view_y = top, f->view_w = w, f->view_h = h;
  const int count = g_pascal_config.area_map ? PascalCity_Entrances(entrance, kMaxEntrances) : 0;
  int hx, hy;
  PascalCity_Here(&hx, &hy);
  for (int i = 0; i < count; i++) {
    const PascalEntrance *e = &entrance[i];
    int px, py;
    if (abs(e->x - hx) >= kRepeat / 2 || abs(e->y - hy) >= kRepeat / 2) continue; /* it would seem to be near */
    Place(e->x, e->y, &px, &py);
    if (!e->open || px < kLeft + 4 || px > kLeft + kWidth - 20 || py < kTop + 8 || py > kTop + kHeight - 8) continue;
    const float x = (float)(px - kLeft + kSquare / 2) * sx, y = top + (float)(py - kTop) * sy;
    const bool goal = IsGoal(e->x, e->y);
    if (e->visited && *e->name) Tag(p, x, y, goal ? PascalTheme_Gold() : PascalTheme_Edge(), e->name);
    else if (goal) PascalIcon_Draw(p, kPascalIcon_Quest, x, y - 18, 33, PascalTheme_Gold()); /* others would be given away */
  }
  const float x = w + 16, side = p->width - x - 16;
  PascalUi_Sill(p, w, 0, 2, p->height);
  const float used = PascalLower_IsOn() ? -12 : PascalUi_Place(f, x, 16, side);
  PascalUi_PartyColumn(f, x, 16 + used + 12, side, f->strip_y - used - 40);
  PascalUi_Strip(f);
  PascalUi_Windows(f);
}
