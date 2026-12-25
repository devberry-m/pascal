#pragma once
#include <stdbool.h>

/* The game stands still while the book or the map is open, and its music plays on. */

bool PascalMusic_Plays(void);
/* Once for every picture while the game is paused. */
void PascalMusic_Update(bool paused);
