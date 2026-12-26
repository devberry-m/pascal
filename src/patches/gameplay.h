#pragma once
#include <stdbool.h>

/* Gameplay options. Arms and disarms the hooks declared as mod_hook and
 * mod_operand in recomp/bank*.cfg to match the settings. Call before each
 * guest frame. */
void PascalGameplay_BeforeFrame(void);

/* On the way from the terminal back to the title. The picture is no good until then: it has to stay black. */
bool PascalGameplay_IsLeaving(void);
void PascalGameplay_Forget(void);
struct PascalRollback;
void PascalGameplay_Rollback(struct PascalRollback *r);
