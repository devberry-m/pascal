#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "cpu_state.h"

/* The menu's "Status" in the wide screen: the party first and the reserves on pages of their own, L and R to turn the
 * list or to go on to the next one's page, and none of the game's waits while it draws. The game's own state is all
 * this draws on, but for where the cursor goes after a page. */

/* To be called before every frame. */
void PascalRoster_BeforeFrame(void);
/* Whether it needs to see the buttons, and the buttons the game is to see. To be called once in each of the game's
 * frames, before it looks for what is new in them. */
bool PascalRoster_WantsButtons(void);
uint16_t PascalRoster_Buttons(CpuState *cpu, uint16_t buttons);

/* The game is between two of its screens there, and the picture can stay as it was. */
bool PascalRoster_Busy(void);
/* The list is open: which page it shows and how many there are. The first is the party. */
bool PascalRoster_List(int *page, int *pages);
/* Somebody's page is open and nothing on it: whose place in the list it is, from 0, and the records of the one before
 * and the one after, as offsets from the first. Where there are reserves, also which of the two they are of. */
typedef struct PascalViewing { int place, count, previous, next; bool party, reserve; } PascalViewing;
bool PascalRoster_Viewing(PascalViewing *v);
void PascalRoster_Forget(void);
struct PascalRollback;
void PascalRoster_Rollback(struct PascalRollback *r);
