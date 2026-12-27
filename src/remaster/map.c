#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/journal.h"
#include "remaster/icons.h"
#include "remaster/map.h"

/* The map of a floor: squares the party has been on, with walls, doors and what stands there. */

static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
static const uint32_t kFloorInk = 0xFF22406B, kDarkInk = 0xFF16223A, kWallInk = 0xFFDCE6F4, kDoorInk = 0xFFFFA84C,
                      kUnknownInk = 0x60FFFFFF;

typedef struct Mark {
  PascalIcon icon;
  const char *legend;
  uint32_t color;
} Mark;

/* In the order of PascalPlaceKind. No icon: not marked. */
static const Mark kMarks[kPascalPlace_Count] = {
  [kPascalPlace_Exit] = {kPascalIcon_Exit, "Exit", 0xFF7FE08A},
  [kPascalPlace_StairsUp] = {kPascalIcon_StairsUp, "Stairs up", 0xFFFFD84A},
  [kPascalPlace_StairsDown] = {kPascalIcon_StairsDown, "Stairs down", 0xFFFFD84A},
  [kPascalPlace_Lift] = {kPascalIcon_Lift, "Elevator", 0xFF9AD0FF},
  [kPascalPlace_Warp] = {kPascalIcon_Warp, "Warp", 0xFFC79BFF},
  [kPascalPlace_Hole] = {kPascalIcon_Hole, "Pit", 0xFFFF7668},
  [kPascalPlace_Turner] = {kPascalIcon_Turner, "Spinning floor", 0xFFFF7668},
  [kPascalPlace_Poison] = {kPascalIcon_Poison, "Poison floor", 0xFFC080FF},
  [kPascalPlace_HurtsNotChaos] = {kPascalIcon_Hurts, "Hurts all but Chaos", 0xFFFF7668},
  [kPascalPlace_HurtsNotLaw] = {kPascalIcon_Hurts, "Hurts all but Law", 0xFF7EB6FF},
  [kPascalPlace_Terminal] = {kPascalIcon_Terminal, "Terminal", 0xFF5FE8E0},
  [kPascalPlace_Healer] = {kPascalIcon_Heart, "Healer", 0xFFFF8AB6},
  [kPascalPlace_MessianChurch] = {kPascalIcon_Cross, "Messian church", 0xFF7EB6FF},
  [kPascalPlace_GaianTemple] = {kPascalIcon_Torii, "Gaian temple", 0xFFFF7A66},
  [kPascalPlace_CathedralOfShadows] = {kPascalIcon_Star, "Fusion", 0xFFC79BFF},
  [kPascalPlace_WeaponShop] = {kPascalIcon_Sword, "Weapon shop", 0xFFEBC76E},
  [kPascalPlace_ArmorShop] = {kPascalIcon_Shield, "Armor shop", 0xFFEBC76E},
  [kPascalPlace_ItemShop] = {kPascalIcon_Bottle, "Item shop", 0xFFEBC76E},
  [kPascalPlace_JewelShop] = {kPascalIcon_Gem, "Jewel shop", 0xFFEBC76E},
  [kPascalPlace_Bar] = {kPascalIcon_Mug, "Bar", 0xFFE0AC6C},
  [kPascalPlace_Cafe] = {kPascalIcon_Cup, "Cafe", 0xFFE0AC6C},
  [kPascalPlace_Person] = {kPascalIcon_Person, "Person", 0xFFC8D4E6},
  [kPascalPlace_Event] = {kPascalIcon_Event, "Event", 0xFFFFFFFF},
  [kPascalPlace_Jewel] = {kPascalIcon_Gem, "Jewel", 0xFF7FE0C8},
  [kPascalPlace_Chest] = {kPascalIcon_Chest, "Chest", 0xFFEBC76E},
};

const char *PascalMap_Legend(int kind) {
  return kind >= 0 && kind < kPascalPlace_Count && kMarks[kind].icon ? kMarks[kind].legend : NULL;
}

static bool Known(int area, int x, int y) {
  return x >= 0 && y >= 0 && x < kPascalMapWidth && y < kPascalMapHeight && PascalPlaces_Area(x, y) == area &&
         PascalPlaces_Visited(x, y);
}

/* The next square on from a known one, through an opening or a door the player can see. */
static bool Unexplored(int area, int x, int y) {
  if (Known(area, x, y)) return false;
  for (int d = 0; d < 4; d++) {
    const int nx = x + kStep[d][0], ny = y + kStep[d][1];
    if (!Known(area, nx, ny)) continue;
    const PascalWall wall = PascalPlaces_SideKnown(nx, ny, (d + 2) % 4);
    if (wall == kPascalWall_Open || wall == kPascalWall_Door) return true;
  }
  return false;
}

bool PascalMap_MoreToSee(int area) {
  int left, top, right, bottom;
  if (!PascalPlaces_AreaBounds(area, &left, &top, &right, &bottom)) return false;
  for (int y = top - 1; y <= bottom + 1; y++)
    for (int x = left - 1; x <= right + 1; x++)
      if (Unexplored(area, x, y)) return true;
  return false;
}

void PascalMap_UnexploredMark(PascalPaint *p, float x, float y, float size) {
  PascalPaint_Spot(p, x, y, size * 0.2f, kUnknownInk);
}

static void DrawSide(PascalPaint *p, float x, float y, float cell, int d, PascalWall wall) {
  const float line = fmaxf(cell / 11, 1.6f);
  const bool flat = d == 0 || d == 2;
  const float sx = d == 1 ? x + cell - line : x, sy = d == 2 ? y + cell - line : y;
  const float w = flat ? cell : line, h = flat ? line : cell;
  if (wall == kPascalWall_Open) return;
  if (wall == kPascalWall_Wall) {
    PascalPaint_Fill(p, sx, sy, w, h, kWallInk);
  } else if (wall == kPascalWall_Door) {
    PascalPaint_Fill(p, sx, sy, w, h, kWallInk);
    if (flat) PascalPaint_Fill(p, sx + cell * 0.28f, sy - line * 0.6f, cell * 0.44f, line * 2.2f, kDoorInk);
    else PascalPaint_Fill(p, sx - line * 0.6f, sy + cell * 0.28f, line * 2.2f, cell * 0.44f, kDoorInk);
  } else { /* a passage that does not look like one */
    for (int i = 0; i < 3; i++) {
      const float at = cell * (0.08f + 0.33f * (float)i);
      PascalPaint_Fill(p, flat ? sx + at : sx, flat ? sy : sy + at, flat ? cell * 0.18f : line, flat ? line
                       : cell * 0.18f,
                       wall == kPascalWall_Hidden ? 0xFF9FE88D : PascalTheme_Chaos());
    }
  }
}

void PascalMap_Mark(PascalPaint *p, int kind, float x, float y, float size, bool faded) {
  const Mark *mark = &kMarks[kind];
  PascalIcon_Draw(p, mark->icon, x, y, size, faded ? (mark->color & 0xFFFFFF) | 0x70000000 : mark->color);
}

/* The corners of a square, and the sign of a quest in it if there is nothing else to see. */
void PascalMap_QuestMark(PascalPaint *p, float x, float y, float size, bool sign) {
  const float thick = fmaxf(floorf(size * p->scale / 11 + 0.15f), 1) / p->scale, half = size / 2, arm = size * 0.28f;
  for (int i = 0; i < 4; i++) {
    const float cx = i & 1 ? x + half : x - half, cy = i & 2 ? y + half : y - half;
    PascalPaint_Fill(p, i & 1 ? cx - arm : cx, i & 2 ? cy - thick : cy, arm, thick, PascalTheme_Gold());
    PascalPaint_Fill(p, i & 1 ? cx - thick : cx, i & 2 ? cy - arm : cy, thick, arm, PascalTheme_Gold());
  }
  if (sign) PascalIcon_Draw(p, kPascalIcon_Quest, x, y, size * 0.75f, PascalTheme_Gold());
}

/* The goal of the journal, if it lies on this floor. */
static bool GoalAt(int x, int y) {
  if (!g_pascal_config.journal) return false;
  const PascalJournalEntry *goal = PascalJournal_Current();
  for (int i = 0; goal && i < goal->place_count; i++)
    if (!goal->places[i].city && goal->places[i].x == x && goal->places[i].y == y) return true;
  return false;
}

void PascalMap_DrawFloor(PascalPaint *p, const PascalMapView *v) {
  const int first_x = (int)floorf(v->center_x - v->w / v->cell / 2) - 1,
      last_x = (int)ceilf(v->center_x + v->w / v->cell / 2) + 1;
  const int first_y = (int)floorf(v->center_y - v->h / v->cell / 2) - 1,
      last_y = (int)ceilf(v->center_y + v->h / v->cell / 2) + 1;
  const float ox = v->x + v->w / 2 - v->center_x * v->cell, oy = v->y + v->h / 2 - v->center_y * v->cell;
#define INSIDE(cx, cy) \
  ((cx) >= v->x - 0.5f && (cy) >= v->y - 0.5f && \
   (cx) + v->cell <= v->x + v->w + 0.5f && (cy) + v->cell <= v->y + v->h + 0.5f)
  for (int y = first_y; y <= last_y; y++)
    for (int x = first_x; x <= last_x; x++) {
      const float cx = ox + (float)x * v->cell, cy = oy + (float)y * v->cell;
      if (!INSIDE(cx, cy)) continue;
      if (Known(v->area, x, y)) {
        PascalPaint_Fill(p, cx, cy, v->cell + 0.5f, v->cell + 0.5f, PascalPlaces_Dark(x, y) ? kDarkInk : kFloorInk);
        continue;
      }
      if (Unexplored(v->area, x, y)) PascalPaint_Spot(p, cx + v->cell / 2, cy + v->cell / 2, v->cell * 0.12f,
                                                      kUnknownInk);
    }
  for (int y = first_y; y <= last_y; y++)
    for (int x = first_x; x <= last_x; x++) {
      const float cx = ox + (float)x * v->cell, cy = oy + (float)y * v->cell;
      if (!INSIDE(cx, cy)) continue;
      const bool here = v->here_x == x && v->here_y == y;
      if (GoalAt(x, y) && !Known(v->area, x, y)) PascalMap_QuestMark(p, cx + v->cell / 2, cy + v->cell / 2, v->cell, true);
      if (!Known(v->area, x, y)) continue;
      for (int d = 0; d < 4; d++) DrawSide(p, cx, cy, v->cell, d, PascalPlaces_SideKnown(x, y, d));
      PascalPlace place;
      const bool marked = PascalPlaces_At(x, y, &place) && kMarks[place.kind].icon;
      if (marked && !here) PascalMap_Mark(p, place.kind, cx + v->cell / 2, cy + v->cell / 2, v->cell * 0.86f, place.empty);
      if (GoalAt(x, y)) PascalMap_QuestMark(p, cx + v->cell / 2, cy + v->cell / 2, v->cell, !marked && !here);
    }
  for (int i = 0; i < v->route_length; i++) {
    const float cx = ox + ((float)v->route[i] + 0.5f) * v->cell, cy = oy + ((float)v->route_y[i] + 0.5f) * v->cell;
    PascalPaint_Spot(p, cx, cy, v->cell * 0.13f, PascalTheme_Gold());
  }
  if (v->here_x >= 0) {
    const float cx = ox + (float)v->here_x * v->cell, cy = oy + (float)v->here_y * v->cell;
    if (INSIDE(cx, cy)) {
      PascalIcon_DrawTurned(p, kPascalIcon_Arrow, cx + v->cell / 2, cy + v->cell / 2, v->cell * 0.9f, 0xFFFFFFFF,
                            v->facing);
    }
  }
#undef INSIDE
}

void PascalMap_DrawLegend(PascalPaint *p, int area, float x, float y, float bottom) {
  bool there[kPascalPlace_Count] = {false};
  int left, top, right, low;
  if (!PascalPlaces_AreaBounds(area, &left, &top, &right, &low)) return;
  for (int j = top; j <= low; j++)
    for (int i = left; i <= right; i++) {
      PascalPlace place;
      if (PascalPlaces_Area(i, j) == area && PascalPlaces_Visited(i, j) &&
          PascalPlaces_At(i, j, &place)) there[place.kind] = true;
    }
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  for (int i = 0; goal && i < goal->place_count; i++) {
    if (goal->places[i].city || PascalPlaces_Area(goal->places[i].x, goal->places[i].y) != area) continue;
    PascalMap_QuestMark(p, x + 14, y + 17, 28, true);
    PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(), "Your quest");
    y += 36;
    break;
  }
  for (int kind = 0; kind < kPascalPlace_Count && y < bottom; kind++) {
    const char *words = PascalMap_Legend(kind);
    if (!there[kind] || !words) continue;
    PascalMap_Mark(p, kind, x + 14, y + 17, 28, false);
    PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(),
                     PascalUi_WithSides(words));
    y += 36;
  }
  if (y >= bottom || !PascalMap_MoreToSee(area)) return;
  PascalMap_UnexploredMark(p, x + 14, y + 17, 28);
  PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(), "Not explored yet");
}

typedef struct Box { float x, y, w, h; const char *name; } Box;

/* Writes a name beside a point where it covers no other, or not at all. */
static void Name(PascalPaint *p, Box *box, int *boxes, int most, float x, float y, float away, uint32_t ink,
                 const char *name) {
  enum { kSize = 21, kNear = 90 };
  const char *drawn = PascalUi_WithSides(name);
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, kSize, drawn), h = kSize * 1.2f;
  const float at[][2] = {{x + away, y - h / 2}, {x - away - w, y - h / 2}, {x - w / 2, y - away - h},
                         {x - w / 2, y + away},
                         {x + away, y + away / 2}, {x + away, y - away / 2 - h}, {x - away - w, y + away / 2},
                             {x - away - w, y - away / 2 - h}};
  for (int i = 0; i < *boxes; i++)
    /* its other door */
    if (box[i].name && !strcmp(box[i].name, name) && fabsf(box[i].x - x) < kNear && fabsf(box[i].y - y) < kNear) return;
  for (int i = 0; *boxes < most && i < (int)(sizeof(at) / sizeof(at[0])); i++) {
    bool free = true;
    for (int k = 0; k < *boxes && free; k++)
      free = at[i][0] > box[k].x + box[k].w || at[i][0] + w < box[k].x || at[i][1] > box[k].y + box[k].h ||
          at[i][1] + h < box[k].y;
    if (!free) continue;
    box[(*boxes)++] = (Box){at[i][0], at[i][1], w, h, name};
    PascalUi_Box(p, kPascalBox_Tag, at[i][0] - 5, at[i][1], w + 10, h, 0);
    PascalPaint_Text(p, kPascalFace_Strong, kSize, at[i][0], at[i][1], kPascalAlign_Left, ink, drawn);
    return;
  }
}

/* The whole city, as large as it fits. Fills in the view's center and cell. */
void PascalMap_DrawCity(PascalPaint *p, PascalMapView *v) {
  static const uint32_t kInk[] = {0, 0xFF5B5636, 0xFF6E727C, 0xFF8A7A58, 0xFF4A4636, 0xFF3C5590, 0xFF9AA39A,
                                  0xFFEBE08A, 0xFF5B5636};
  enum { kMost = 160 };
  static PascalEntrance entrance[kMost];
  static Box box[2 * kMost + 1];
  int boxes = 0, left, top, right, bottom;
  PascalCity_Bounds(&left, &top, &right, &bottom);
  const float cell = v->cell = fminf(v->w / (float)(right - left + 1), v->h / (float)(bottom - top + 1));
  v->center_x = (float)(left + right + 1) / 2, v->center_y = (float)(top + bottom + 1) / 2;
  const float ox = v->x + (v->w - cell * (float)(right - left + 1)) / 2,
      oy = v->y + (v->h - cell * (float)(bottom - top + 1)) / 2;
#define X(square) (ox + ((float)((square) - left) + 0.5f) * cell)
#define Y(square) (oy + ((float)((square) - top) + 0.5f) * cell)
  for (int j = top; j <= bottom; j++)
    for (int i = left; i <= right; i++) {
      const PascalCityKind kind = PascalCity_Tile(i, j).kind;
      const uint32_t ink = kind == kPascalCity_Entrance ? kInk[kPascalCity_Buildings] : kInk[kind];
      if (ink) PascalPaint_Fill(p, ox + (float)(i - left) * cell, oy + (float)(j - top) * cell, cell + 0.4f,
                                cell + 0.4f, ink);
    }
  const int count = PascalCity_Entrances(entrance, kMost);
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  const float dot = fmaxf(cell * 0.6f, 5);
  for (int i = 0; i < count; i++) {
    const PascalEntrance *e = &entrance[i];
    if (!e->visited || !e->open) continue;
    PascalIcon_Draw(p, kPascalIcon_Entrance, X(e->x), Y(e->y), 30, 0xFFEBE08A);
    box[boxes++] = (Box){X(e->x) - dot, Y(e->y) - dot, 2 * dot, 2 * dot, NULL};
  }
  for (int i = 0; goal && i < goal->place_count; i++)
    if (goal->places[i].city)
      PascalIcon_Draw(p, kPascalIcon_Quest, X(goal->places[i].x), Y(goal->places[i].y), 30, PascalTheme_Gold());
  if (v->here_x >= 0) box[boxes++] = (Box){X(v->here_x) - 10, Y(v->here_y) - 10, 20, 20, NULL};
  for (int i = 0; i < count; i++)
    if (entrance[i].visited && entrance[i].open)
      Name(p, box, &boxes, 2 * kMost + 1, X(entrance[i].x), Y(entrance[i].y), dot + 7, 0xFFFFFFFF, entrance[i].name);
  if (v->here_x >= 0) PascalIcon_Draw(p, kPascalIcon_Here, X(v->here_x), Y(v->here_y), 30, 0xFF3C9CFF);
#undef X
#undef Y
}

bool PascalMap_KnownBounds(int area, int *left, int *top, int *right, int *bottom) {
  int l, t, r, b;
  *left = *top = 999, *right = *bottom = -1;
  if (!PascalPlaces_AreaBounds(area, &l, &t, &r, &b)) return false;
  for (int j = t; j <= b; j++)
    for (int i = l; i <= r; i++) {
      if (PascalPlaces_Area(i, j) != area || !PascalPlaces_Visited(i, j)) continue;
      if (i < *left) *left = i;
      if (i > *right) *right = i;
      if (j < *top) *top = j;
      if (j > *bottom) *bottom = j;
    }
  return *right >= 0;
}

bool PascalMap_SquareAt(const PascalMapView *v, float x, float y, int *square_x, int *square_y) {
  if (v->cell <= 0 || x < v->x || y < v->y || x >= v->x + v->w || y >= v->y + v->h) return false;
  *square_x = (int)floorf((x - v->x - v->w / 2) / v->cell + v->center_x);
  *square_y = (int)floorf((y - v->y - v->h / 2) / v->cell + v->center_y);
  return true;
}

void PascalUi_Minimap(PascalFrame *f) {
  enum { kSize = 272, kAcross = 11 };
  if (g_pascal_config.area_map != kPascalAreaMap_Corner || !f->state.exploring || f->state.outdoors) return;
  int x, y;
  if (!PascalPlaces_Here(&x, &y) || !PascalPlaces_Visited(x, y)) return; /* dreams leave no trace */
  PascalPaint *p = &f->paint;
  const float px = f->view_x + f->view_w - f->margin - kSize, py = f->margin;
  PascalUi_Box(p, kPascalBox_Glass, px, py, kSize, kSize, PascalTheme_Edge());
  const PascalMapView view = {.area = PascalPlaces_Area(x, y), .x = px + 9, .y = py + 9, .w = kSize - 18,
                              .h = kSize - 18,
                              .cell = (float)(kSize - 18) / kAcross, .center_x = (float)x + 0.5f,
                                  .center_y = (float)y + 0.5f,
                              .here_x = x, .here_y = y, .facing = f->state.facing};
  PascalMap_DrawFloor(p, &view);
}
