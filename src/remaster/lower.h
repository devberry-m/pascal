#pragma once
#include <stdbool.h>

#include "remaster/ui.h"

/* The second screen: the lower one of a handheld with two, or a window of its own. It takes over what lies on the
 * view otherwise: where the party is, the map, the enemies, and the game's menus and lists. What somebody says or
 * asks stays with the view, and so does the party. */

/* Whether the upper screen is to leave these things out. */
bool PascalLower_IsOn(void);
/* To be called with every new picture of the upper one. `ready`: a game is on; `idle`: the party stands or walks. */
void PascalLower_Update(const PascalFrame *f, bool ready, bool idle);
/* The picture in that size, valid until the next call, or NULL. It is only drawn anew when it has to be. */
const uint32_t *PascalLower_Picture(int pixel_width, int pixel_height);
/* Changes with every new picture. */
unsigned PascalLower_Drawn(void);
/* A tap on it, as parts of its width and height. */
void PascalLower_Tap(float x, float y);
void PascalLower_Forget(void);
