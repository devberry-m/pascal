#include <stdio.h>
#include <string.h>

#include "game/places.h"
#include "ui/panels.h"

enum { kW = PASCAL_MAP_WIDTH, kH = PASCAL_MAP_HEIGHT, kMargin = 40, kHeader = 44, kFooter = 44 };

static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
static const uint32_t kFloor = 0xFF274B78, kWall = 0xFFE6EDF5, kDoor = 0xFFFFA040;

static const struct {
  PascalRoom room;
  const char *symbol, *legend;
  uint32_t color;
} kMarks[] = {
  {kPascalRoom_Exit, "X", "X way out   ", 0xFF7FE08A},
  {kPascalRoom_Stairs, "S", "S stairs   ", 0xFFFFE070},
  {kPascalRoom_Lift, "L", "L lift   ", 0xFF9AD0FF},
};
enum { kMarkCount = sizeof(kMarks) / sizeof(kMarks[0]) };

/* All places share one 128 by 64 grid, so only the squares of this floor count. Fills in the bounds and returns how
 * many there are. */
static int FindArea(const PascalGameState *s, uint8_t (*seen)[kW], int box[4]) {
  const int area = PascalPlaces_Area(s->x, s->y);
  int count = 0;
  box[0] = box[2] = s->x, box[1] = box[3] = s->y;
  for (int y = 0; y < kH; y++)
    for (int x = 0; x < kW; x++) {
      if (!PascalGameState_Visited(x, y) || PascalPlaces_Area(x, y) != area) continue;
      seen[y][x] = 1, count++;
      if (x < box[0]) box[0] = x;
      if (y < box[1]) box[1] = y;
      if (x > box[2]) box[2] = x;
      if (y > box[3]) box[3] = y;
    }
  return count;
}

void PascalAutomap_Draw(PascalCanvas *c, const PascalGameState *s) {
  static uint8_t seen[kH][kW];
  PascalCanvas_Fill(c, 0, 0, c->width, c->height, PascalPanel_Back() | 0xE8000000u);
  if (s->outdoors || !PascalGameState_Visited(s->x, s->y)) {
    const char *text = s->outdoors ? "There is no map of the city" : "Nothing mapped here yet";
    PascalCanvas_Text(c, (c->width - PascalCanvas_TextWidth(34, text)) / 2, c->height / 2 - 20,
                      34, PascalPanel_Text(), text);
    return;
  }
  memset(seen, 0, sizeof(seen));
  int box[4];
  const int count = FindArea(s, seen, box);
  const int columns = box[2] - box[0] + 1, rows = box[3] - box[1] + 1;
  int cell = (c->width - 2 * kMargin) / columns;
  const int fit = (c->height - 2 * kMargin - kHeader - kFooter) / rows;
  if (fit < cell) cell = fit;
  if (cell > 48) cell = 48;
  const int left = (c->width - columns * cell) / 2;
  const int top = kMargin + kHeader +
                  (c->height - 2 * kMargin - kHeader - kFooter - rows * cell) / 2;
  const int line = cell / 10 + 1;
  bool used[kMarkCount] = {false};
  for (int y = box[1]; y <= box[3]; y++)
    for (int x = box[0]; x <= box[2]; x++) {
      if (!seen[y][x]) continue;
      const int px = left + (x - box[0]) * cell, py = top + (y - box[1]) * cell;
      PascalCanvas_Fill(c, px, py, cell, cell, kFloor);
      const PascalRoom room = PascalGameState_Room(x, y);
      for (int i = 0; i < kMarkCount; i++) {
        if (kMarks[i].room != room) continue;
        used[i] = true;
        PascalCanvas_Text(c, px + (cell - PascalCanvas_TextWidth(cell, kMarks[i].symbol)) / 2, py,
                          cell, kMarks[i].color, kMarks[i].symbol);
      }
    }
  for (int y = box[1]; y <= box[3]; y++)
    for (int x = box[0]; x <= box[2]; x++)
      for (int d = 0; seen[y][x] && d < 4; d++) {
        const PascalWall side = PascalPlaces_SideKnown(x, y, d);
        if (side == kPascalWall_Open) continue;
        int px = left + (x - box[0]) * cell, py = top + (y - box[1]) * cell;
        if (d == 1) px += cell - line;
        if (d == 2) py += cell - line;
        PascalCanvas_Fill(c, px, py, d & 1 ? line : cell, d & 1 ? cell : line,
                          side == kPascalWall_Wall ? kWall : kDoor);
      }
  const int px = left + (s->x - box[0]) * cell, py = top + (s->y - box[1]) * cell;
  const int body = cell / 4, half = cell / 2;
  PascalCanvas_Fill(c, px + half - body, py + half - body, 2 * body, 2 * body, 0xFFFF5060);
  PascalCanvas_Fill(c, px + half + kStep[s->facing][0] * body - body / 2,
                    py + half + kStep[s->facing][1] * body - body / 2, body + 1, body + 1,
                    0xFFFFFFFF);

  static const char *const kFacing[] = {"north", "east", "south", "west"};
  char text[96];
  snprintf(text, sizeof(text), "%d squares seen, facing %s", count, kFacing[s->facing]);
  PascalCanvas_Text(c, kMargin, kMargin - 8, 30, PascalPanel_Text(), text);
  int x = kMargin;
  const int y = c->height - kMargin - 24;
  x = PascalCanvas_Text(c, x, y, 26, 0xFFFF5060, "You   ");
  x = PascalCanvas_Text(c, x, y, 26, kDoor, "Door, passage   ");
  for (int i = 0; i < kMarkCount; i++)
    if (used[i]) x = PascalCanvas_Text(c, x, y, 26, kMarks[i].color, kMarks[i].legend);
}
