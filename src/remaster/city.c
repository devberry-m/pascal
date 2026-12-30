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

/* ---- The rim ---- */

/* The game has room for 32 by 32 tiles of the map, which it uses in a circle. At the start of a step to the right or
 * down it writes the next column or row over one that still shows at the other side, where its frame used to be: the
 * second column and row of the picture, as long as it stands between two tiles. Those are remembered from the picture
 * before, as tiles and not as pixels, for the water over the city moves. On a step to the left or up they are right. */
enum { kTile = kPascalTile, kTiles = kWorld / kTile, kColumns = 33, kRows = 29, kFarthest = 64, kOnMap = 2 /* layers */ };

typedef struct Kept {
  unsigned number;                 /* of the picture */
  int x, y, column, row;           /* how far the map is scrolled, and the tile at the top left */
  bool late;                       /* the column that a step to the left brings into sight is still to be written */
  uint16_t given[kRows][kColumns]; /* the tiles as the game has them, */
  uint16_t tile[kRows][kColumns];  /* and as they should be */
  bool right[kRows][kColumns];     /* whether that is known */
} Kept;

/* The way from one place to another on a map that starts over. */
static int Way(int from, int to, int size) { return ((to - from + size / 2) & (size - 1)) - size / 2; }

static uint16_t *Beside(Kept *k, uint16_t (*of)[kColumns], int column, int row, bool **right) {
  if (column < 0 || column >= kColumns || row < 0 || row >= kRows) return NULL;
  *right = &k->right[row][column];
  return &of[row][column];
}

/* The tiles of a layer. `last` is the picture before. */
static void Remember(const PascalLayers *l, int layer, Kept *last, Kept *now) {
  now->number = l->number;
  now->x = l->scroll_x[layer], now->y = l->scroll_y[layer] + 1; /* the picture begins with row 1 */
  now->column = now->x / kTile & (kTiles - 1), now->row = now->y / kTile & (kTiles - 1);
  const int by_x = Way(last->x, now->x, kWorld), by_y = Way(last->y, now->y, kWorld);
  const int across = Way(last->column, now->column, kTiles), down = Way(last->row, now->row, kTiles);
  const int into_x = now->x % kTile, into_y = now->y % kTile;
  const bool same = last->number && abs(by_x) <= kFarthest && abs(by_y) <= kFarthest;
  /* In the first picture of a step to the left one of the layers may not be written yet. */
  const bool first = by_x < 0 && by_x >= -kTile && into_x == kTile - 1;
  now->late = same && first;
  for (int row = 0; row < kRows; row++)
    for (int column = 0; column < kColumns; column++) {
      const uint16_t given = PascalLayers_Entry(layer, now->column + column, now->row + row);
      bool *known = NULL;
      const uint16_t *was = same ? Beside(last, last->tile, column + across, row + down, &known) : NULL;
      const bool sure = (column > 1 || (column && !into_x)) && (row > 1 || (row && into_y <= 1));
      const bool back = (column > 1 || (column && (!into_x || (by_x < 0 && !first)))) &&
                        (row > 1 || (row && (into_y <= 1 || by_y < 0)));
      now->given[row][column] = given;
      now->right[row][column] = sure || (was && *known) || (same && back);
      now->tile[row][column] = !sure && was && *known ? *was : given;
      if (column != 1 || !row || now->right[row][column] || !now->late) continue;
      was = Beside(last, last->given, column + across, row + down, &known);
      if (was && *was != given) now->late = false;
    }
}

typedef struct Whole {
  Kept kept[2];
  int last;
  uint32_t pixels[kPascalFieldHeight][kPascalFieldWidth];
} Whole;

/* A layer of the picture with the right tiles at the rim. */
static const Whole *WithRim(const PascalLayers *l, int layer) {
  static Whole s_whole[kOnMap];
  Whole *w = &s_whole[layer];
  if (w->kept[w->last].number == l->number) return w; /* the same picture once more */
  Kept *last = &w->kept[w->last], *now = &w->kept[w->last ^= 1];
  Remember(l, layer, last, now);
  memcpy(w->pixels, l->pixels[layer], sizeof(w->pixels));
  for (int row = 0; row < kRows; row++)
    for (int column = 0; column < kColumns; column++) {
      if (now->tile[row][column] == now->given[row][column]) continue;
      uint32_t tile[kTile][kTile];
      const int left = column * kTile - now->x % kTile, top = row * kTile - now->y % kTile;
      PascalLayers_DrawEntry(layer, now->tile[row][column], tile);
      for (int y = 0; y < kTile; y++)
        for (int x = 0; x < kTile; x++)
          if (left + x >= 0 && left + x < kPascalFieldWidth && top + y >= 0 && top + y < kPascalFieldHeight)
            w->pixels[top + y][left + x] = tile[y][x];
    }
  return w;
}

/* Whether the first column that shows still has the wrong tile on this line. */
static bool IsLate(const Kept *k, int y) { return k->late && !k->right[(y + k->y % kTile) / kTile][1]; }

static uint32_t Mix(uint32_t a, uint32_t b) { return 0xFF000000u | (((a & 0xFEFEFE) + (b & 0xFEFEFE)) >> 1); }

/* Whether two layers are mostly the same: the map, and around the domes the map once more. Over a flood it is water. */
static bool AreAlike(const Kept *a, const Kept *b) {
  int same = 0;
  for (int row = 0; row < kRows; row++)
    for (int column = 0; column < kColumns; column++) same += a->tile[row][column] == b->tile[row][column];
  return same > kRows * kColumns / 2;
}

/* The domes over the districts and the water are half clear, everything else is not. */
void PascalUi_CityScene(const PascalLayers *l, uint32_t *out) {
  const bool dome = l->shown & 1 << kPascalFigures;
  const Whole *domes = WithRim(l, kPascalFigures), *map = WithRim(l, kPascalView);
  const Kept *over_tiles = &domes->kept[domes->last], *view_tiles = &map->kept[map->last];
  /* The game writes one of the two layers a picture later than the other. For that long, the first column that shows is
   * the other layer's if that has the same. Or else the water is as it is a square further, for it repeats, and the map
   * is like the pixels beside it. */
  const bool lends = over_tiles->late != view_tiles->late && AreAlike(over_tiles, view_tiles);
  for (int y = 0; y < kPascalFieldHeight; y++) {
    const bool late_over = IsLate(over_tiles, y), late_view = IsLate(view_tiles, y);
    for (int x = 0; x < kPascalFieldWidth; x++, out++) {
      const uint32_t sprite = l->pixels[kPascalSprites][y][x];
      uint32_t over = domes->pixels[y][x], view = map->pixels[y][x];
      if (x == kLeft && late_over) over = lends ? view : domes->pixels[y][x + kSquare];
      if (x == kLeft && late_view) view = lends && over >> 24 ? over : map->pixels[y][x + 1];
      *out = sprite >> 24 ? sprite | 0xFF000000u : over >> 24 && dome ? Mix(over, view) : view | 0xFF000000u;
    }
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
