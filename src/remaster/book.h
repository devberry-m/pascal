#pragma once
#include <stdbool.h>

#include "remaster/ui.h"

/* The player's own pages: map, goals, what was said, demons and fusions. The game stands still
 * while they are open. ui/controls.h says what opens them. */
union SDL_Event;

bool PascalBook_IsOpen(void);
void PascalBook_Close(void);
/* Opens the page that was open last. False where there is none, as on the title screen. */
bool PascalBook_Show(void);
bool PascalBook_ShowMap(void);
bool PascalBook_HandleEvent(const union SDL_Event *event);
/* Looks at the controllers; to be called once for every turn of the host's loop. */
void PascalBook_Poll(void);
/* Whether it can be opened now. */
bool PascalBook_CanShow(void);
/* What to press for the game's L, or its R: on the gamepad if there is one. */
const char *PascalBook_TurnName(bool next);
/* The same for the game's X. */
const char *PascalBook_UpperName(void);
/* Whether any key is held, or a button that has a use here. */
bool PascalBook_KeysHeld(void);
void PascalBook_Draw(PascalFrame *f);
