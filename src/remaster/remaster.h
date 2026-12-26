#pragma once
#include <stdbool.h>

#include "host_main.h"

/* The wide screen: the game's view as wide as the window, with the party, menus and
 * messages drawn anew around it. Off unless the player turns it on. */

/* Fills in the surface to show. False when the ordinary picture has to do. */
bool PascalRemaster_Present(const uint32_t *field, int drawable_width, int drawable_height,
                            SnesDesktopPresentSurface *out);
/* Before each picture: it is not this mode's until PascalRemaster_Present has filled it in. */
void PascalRemaster_Reset(void);
/* Whether the last picture shown was this mode's, which fills the window by itself. */
bool PascalRemaster_FillsWindow(void);
/* Heals the party with the spells it knows, and says so. False if that is switched off or this is no time for it. */
bool PascalRemaster_Heal(void);
/* Whether a game is running that the player's own pages can tell about. */
bool PascalRemaster_Ready(void);
void PascalRemaster_Forget(bool session_reset);
