#pragma once
#include <stdbool.h>

/* The game stands still while the book or the map is open, and its music plays on. In the settings the game is silent,
 * and only their own sounds are heard (ui/sounds.h). */

/* Whether anything can be heard while the game is paused. */
bool PascalMusic_Plays(void);
/* Once for every picture while the game is paused. */
void PascalMusic_Update(bool paused);
/* From now on the game's sound waits where it is, or goes on from there. */
void PascalMusic_Hold(bool held);
/* Asked by the host with the sound chip locked. */
bool PascalMusic_IsHeld(void);
