#pragma once
#include <stdbool.h>

/* Whom the battle messages have named, and on whose side they fight: the same demon may be on both. */

typedef struct PascalBattleName {
  int who; /* a demon, from 0x100 on a boss, or with 0x8000 one of the four people */
  bool enemy;
} PascalBattleName;

/* The latest first. None outside of battle. */
int PascalBattleNames_Read(PascalBattleName *names, int most);
/* Once a frame. */
void PascalBattleNames_Update(bool wanted);
void PascalBattleNames_Forget(void);
struct PascalRollback;
void PascalBattleNames_Rollback(struct PascalRollback *r);
