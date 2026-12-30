#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ui/controls.h"

struct SDL_Window;

/* Controllers: what the player does with one goes to the settings, to the player's pages, to what this port adds, or
 * to the game. Buttons are numbered as in ui/controls.h. */

/* Host hook, once SDL is up. */
void PascalMenuPad_Attach(struct SDL_Window *window);
/* Does what was asked for by a button since the last call. To be called once for every turn of the host's loop. */
void PascalMenuPad_Poll(void);

bool PascalMenuPad_IsThere(void);
/* Whether the button for this is held on any controller: one that was pressed for it while the game ran, or any on the
 * player's pages. */
bool PascalMenuPad_IsHeld(PascalAction action);
bool PascalMenuPad_HoldsOnPage(PascalAction action);

/* What is written on a button, as far as it is known. Up to four such names can be in use at a time. */
const char *PascalMenuPad_NameOf(int button);
/* What config.ini calls it, or NULL if the host does not know it. */
const char *PascalMenuPad_HostName(int button);
/* What config.ini has the host do with it, or 0. */
int PascalMenuPad_HostCommand(int button);
