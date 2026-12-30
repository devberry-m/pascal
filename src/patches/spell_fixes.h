#pragma once
#include <stdbool.h>

struct PascalRollback;

/* The spells that the original never finished: Sukukaja, Sukunda and Fog Breath count steps that nothing reads, and
 * Sabbatmaon is hidden from the demons that have it. Also those that fail where they should undo each other: Tarukaja
 * and Tarunda, Rakukaja and Rakunda. Arms the hooks for them, or gives the original back. */
void PascalSpells_Apply(bool fixed);
void PascalSpells_Forget(void);
void PascalSpells_Rollback(struct PascalRollback *r);
