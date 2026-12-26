#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Read-only view of the game's own WRAM. Nothing here writes guest memory. */

enum { PASCAL_MAP_WIDTH = 128, PASCAL_MAP_HEIGHT = 64 };

typedef enum PascalAlignment {
  kPascalAlignment_Law,
  kPascalAlignment_Neutral,
  kPascalAlignment_Chaos,
} PascalAlignment;

typedef struct PascalGameState {
  bool in_game;      /* the protagonist has a name */
  bool outdoors;     /* on the city map; x and y are then city coordinates */
  bool exploring;    /* walking a first-person area, no menu or battle open */
  int x, y;          /* y grows to the south */
  int facing;        /* 0 north, 1 east, 2 south, 3 west */
  int moon;          /* 0 new .. 8 full .. 15 */
  uint32_t money;
  uint32_t magnetite;
  int alignment_value;
  PascalAlignment alignment;
} PascalGameState;

typedef enum PascalRoom {
  kPascalRoom_Plain,
  kPascalRoom_Exit,   /* leads to the city map */
  kPascalRoom_Stairs,
  kPascalRoom_Lift,
} PascalRoom;

void PascalGameState_Read(PascalGameState *state);
/* The side that a value of alignment is on, by the game's own thresholds. */
PascalAlignment PascalGameState_AlignmentOf(int value);
/* The player is standing still outside any menu, message or battle. */
bool PascalGameState_Idle(void);
bool PascalGameState_Visited(int x, int y);
/* What kind of square it is, from the game's map. */
PascalRoom PascalGameState_Room(int x, int y);
void PascalGameState_Forget(void);
struct PascalRollback;
void PascalGameState_Rollback(struct PascalRollback *r);
