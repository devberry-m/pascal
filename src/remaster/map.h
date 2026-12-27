#pragma once
#include "game/places.h"
#include "remaster/ui.h"

/* A piece of a floor on the screen. Centre and squares are in squares of the grid. */
typedef struct PascalMapView {
  int area;
  float x, y, w, h, cell;
  float center_x, center_y;
  int here_x, here_y, facing; /* the party, or here_x -1 */
  const uint8_t *route, *route_y; /* squares to mark on the way */
  int route_length;
} PascalMapView;
void PascalMap_DrawFloor(PascalPaint *p, const PascalMapView *view);
/* The whole city, as large as it fits. Fills in where that is: the center and the cell. */
void PascalMap_DrawCity(PascalPaint *p, PascalMapView *view);
/* The square under a point of the canvas; false beside the map. */
bool PascalMap_SquareAt(const PascalMapView *view, float x, float y, int *square_x, int *square_y);
/* The squares of a floor that the party has seen; false if there are none. */
bool PascalMap_KnownBounds(int area, int *left, int *top, int *right, int *bottom);
/* What the marks on a floor mean, line by line down to `bottom`. */
void PascalMap_DrawLegend(PascalPaint *p, int area, float x, float y, float bottom);
/* Whether a way on from the squares the party knows is still to be taken, and the mark for it. */
bool PascalMap_MoreToSee(int area);
void PascalMap_UnexploredMark(PascalPaint *p, float x, float y, float size);
/* What the mark for a PascalPlaceKind stands for, or NULL if there is none. */
const char *PascalMap_Legend(int kind);
void PascalMap_QuestMark(PascalPaint *p, float x, float y, float size, bool sign);
/* Draws that mark around a point. */
void PascalMap_Mark(PascalPaint *p, int kind, float x, float y, float size, bool faded);
