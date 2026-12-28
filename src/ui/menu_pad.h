#pragma once
#include <stdbool.h>

struct SDL_Window;

/* Host hook, once SDL is up: lets a controller open and drive the settings
 * menu, and keeps those presses from the game. */
void PascalMenuPad_Attach(struct SDL_Window *window);

/* What the player uses as the game's A and B, as buttons of SDL, or -1. */
int PascalMenuPad_Accept(void);
int PascalMenuPad_Back(void);
int PascalMenuPad_Upper(void); /* and as its X */
/* Whether a click of the left stick, or a trigger, is free: the player has given it no use of its own. */
bool PascalMenuPad_LeftStickFree(void);
bool PascalMenuPad_TriggerFree(bool right);
