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
  [kPascalPlace_Exit] = {kPascalIcon_Exit, "Way out", 0xFF7FE08A},
  [kPascalPlace_StairsUp] = {kPascalIcon_StairsUp, "Stairs up", 0xFFFFD84A},
  [kPascalPlace_StairsDown] = {kPascalIcon_StairsDown, "Stairs down", 0xFFFFD84A},
  [kPascalPlace_Lift] = {kPascalIcon_Lift, "Lift", 0xFF9AD0FF},
  [kPascalPlace_Warp] = {kPascalIcon_Warp, "Warp", 0xFFC79BFF},
  [kPascalPlace_Hole] = {kPascalIcon_Hole, "Hole", 0xFFFF7668},
  [kPascalPlace_Turner] = {kPascalIcon_Turner, "Turns you round", 0xFFFF7668},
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
  [kPascalPlace_Person] = {kPascalIcon_Person, "Somebody", 0xFFC8D4E6},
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
