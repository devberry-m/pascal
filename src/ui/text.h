#pragma once
#include "ui/canvas.h"

/* Shows the game's text in English over the picture. The canvas holds the game
 * picture enlarged by `scale`. */
void PascalText_Draw(PascalCanvas *c, int scale);
/* The same for the lower box alone, on a canvas that has it without the windows over it. */
void PascalText_DrawParty(PascalCanvas *c, int scale);
/* The same for BG3 windows alone, on a canvas built from BG3 + interface cursor without field sprites. */
void PascalText_DrawWindows(PascalCanvas *c, int scale);
