#pragma once

struct PascalRollback;

/* Keeps the game's cooperative tasks in compiled code across task switches.
 * Safe to skip: without it a resumed routine is interpreted to its end. */
void PascalTasks_Init(void);
/* Forget suspended routines, after a reset or a loaded state. */
void PascalTasks_Reset(void);
void PascalTasks_Rollback(struct PascalRollback *r);
