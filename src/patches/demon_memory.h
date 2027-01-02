#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "game/items.h"

/* What the player has found out about demons: which kinds of attack have met each one, and which were ever theirs. The
 * original keeps no such record. It is stored in the bytes that the game's save files leave empty, so it belongs to
 * the save, and in save states. */

/* Whether the demon was with the party at some time, which tells everything about it. */
bool PascalMemory_Owned(int demon);
/* Whether an attack of that kind has met it. Almighty is not kept for demons: none of them takes it in a way of its
 * own. */
bool PascalMemory_Tried(int demon, bool boss, PascalKind kind);

/* Once a frame: takes note of the demons that are with the party. */
void PascalMemory_Update(void);
void PascalMemory_Clear(void);

/* The end of a save state. States from before there was this record have none. */
struct SaveLoadInfo;
void PascalMemory_SaveState(struct SaveLoadInfo *sli);
void PascalMemory_LoadState(struct SaveLoadInfo *sli);

/* PROTOTYPE: the same for Press Turn, whose block comes before that record. */
struct PascalRollback;
struct CpuState;
/* Whether the battle at hand, or the next one, is fought with Press Turn. */
bool PascalPress_Active(void);
/* A member's turn menu is up, with its own question where the game's messages are. */
bool PascalPress_Asking(void);
void PascalPress_RoundStart(void);
/* Returns where to wait while a turn's menu is open, or 0. */
uint32_t PascalPress_TurnStart(struct CpuState *cpu, int who);
void PascalPress_Reset(void);
size_t PascalPress_StateSize(const void *state, size_t size);
void PascalPress_SaveState(struct SaveLoadInfo *sli);
void PascalPress_LoadState(struct SaveLoadInfo *sli);
void PascalPress_StateLoaded(void);
void PascalPress_Rollback(struct PascalRollback *r);
/* The bytes that it takes at the end of a state, or 0. */
size_t PascalMemory_StateSize(const void *state, size_t size);
