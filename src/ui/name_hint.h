#pragma once
#include <stdbool.h>

/* The screen where the player types a name has four pages of letters. The game opens the first one, which has only
 * kana, and never says that its X and Y turn to the others. A to Z are on the second and on the fourth. */
typedef struct PascalNameHint {
  const char *button; /* what to press for the game's X */
  bool to_letters;    /* it leads to A to Z, or else to kana */
} PascalNameHint;

/* False where no name is being typed. */
bool PascalNameHint_Read(PascalNameHint *out);
