#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What the challenge modes have to remember about a playthrough. It lies in a part of the game's memory that the game
 * saves and loads but never uses, so it belongs to a save file, a save state or a rewound moment as the party does.
 * The item count lasts only for the battle, even when the limit is off. */

struct PascalRollback;

/* When a save file has been read, see demon_memory.c. */
void PascalRun_Loaded(void);
void PascalRun_Forget(bool session_reset);
void PascalRun_Rollback(struct PascalRollback *r);
/* When a save state is about to be loaded, and when it was. A Nuzlocke run cannot go back, so one that is in there goes
 * on as a standard game. Only a state with which the program goes on where it was closed or restarted is the run
 * itself. The framework says so, see cmake/patch_framework.cmake. */
void PascalRun_Resuming(bool on);
bool PascalRun_IsResuming(void);
void PascalRun_StateComes(void);
void PascalRun_StateLoaded(void);
/* Once a frame: writes to the disk what a loss has changed. */
void PascalRun_Store(void);
void PascalRun_FlushStore(void);
/* Once a frame. A new game that begins while the setting for it is on becomes a Nuzlocke run here. Also notes in the
 * save whether the playthrough was Hard or random from its start. */
void PascalRun_Update(void);

/* There is a hero with a name. */
bool PascalRun_IsOn(void);
/* The story has not begun yet: the moment to choose a Nuzlocke run. */
bool PascalRun_AtStart(void);
/* The seed: shuffles the finds of a playthrough in a way of its own. 0 if this one has no number yet. */
int PascalRun_Number(void);
/* Gives it one if need be: that of the settings, or else by chance. */
int PascalRun_Take(void);

bool PascalRun_IsNuzlocke(void);
/* Only at the start, and not a second time. */
void PascalRun_BeginNuzlocke(void);
/* It was one once, until the player left it. There is no way back. */
bool PascalRun_WasNuzlocke(void);
/* What to say about a save file: a Nuzlocke run and what it has cost. False if there is nothing to say. */
bool PascalRun_FileNote(int file, char *text, size_t size);
/* From now on, and in every save of the same run, it is a standard game. */
void PascalRun_EndNuzlocke(void);
/* False while a Nuzlocke run is on, and tells the player so: its losses are for good, so no rewinding and no loading of
 * states. The framework asks, see cmake/patch_framework.cmake. */
bool PascalRun_MayGoBack(void);

/* Where the party is, as the rule of one demon for each area counts: a building with all its floors, or a district of
 * the city. -1 if nowhere. */
int PascalRun_Area(void);
bool PascalRun_AreaUsed(int area);
void PascalRun_UseArea(int area);

/* How many items the party has used in this battle. For patches/limits.c. */
int PascalRun_ItemsUsed(void);

/* Story rewards waiting for room in the bag. The bit assignments live in bug_fixes.c. */
int PascalRun_Pending(void);
void PascalRun_SetPending(int mask);
void PascalRun_SetItemsUsed(int count);

/* The demon in this record has fallen: it is taken down in the run and in all its saves, where it goes too. A second
 * call for the same fall changes nothing, until the record is free for another one. */
void PascalRun_Lose(int record);
void PascalRun_FreeRecord(int record);
int PascalRun_Lost(void);
/* The latest first. Returns how many of them were written; only the last ones are kept. */
int PascalRun_LostDemons(uint8_t *demons, int max);
