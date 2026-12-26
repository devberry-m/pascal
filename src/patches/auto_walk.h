#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Walks the party to a square of the floor or the city it is on, by pressing the buttons for it. It keeps to squares
 * the party knows and off those that do something to it, and any button of the player ends it. */

/* False if no way is known. */
bool PascalWalk_Start(int x, int y);
/* Goes on to the last goal, after a fight for example. */
bool PascalWalk_Resume(void);
bool PascalWalk_Active(void);
/* Another moment or another game: no walk, and no goal to go on to. */
void PascalWalk_Forget(void);
/* The buttons the game is to see, from those of the player. To be called once a frame. */
uint16_t PascalWalk_Buttons(uint16_t pressed);
/* To be called when the game asks the player something: the walk ends there. */
void PascalWalk_Interrupt(void);

typedef enum PascalWalkEnd {
  kPascalWalkEnd_None,
  kPascalWalkEnd_Arrived,
  kPascalWalkEnd_Player,      /* a button was pressed */
  kPascalWalkEnd_Interrupted, /* a fight, somebody talking, or a square that led elsewhere */
  kPascalWalkEnd_NoWay,
} PascalWalkEnd;
/* How the last walk ended, once. */
PascalWalkEnd PascalWalk_TakeEnd(void);
struct PascalRollback;
void PascalWalk_Rollback(struct PascalRollback *r);
