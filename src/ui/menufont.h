#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The lettering of the game's own menus. Capitals, digits and most signs are read
 * from the player's ROM; the game has no small letters, so those are drawn here
 * to match. */

enum {
  kMenuFontRows = 9,   /* a cell of eight lines and one for descenders */
  kMenuFontSize = 13,  /* the size in text that is one game pixel per pixel */
  kMenuFontGap = 2,    /* between letters, as between the game's own */
};

typedef struct PascalMenuGlyph {
  int width;
  uint8_t row[kMenuFontRows][8]; /* how much of each pixel is ink, 0 to 255 */
} PascalMenuGlyph;

const PascalMenuGlyph *PascalMenuFont_Glyph(int codepoint);
bool PascalMenuFont_Has(int codepoint);
/* A narrow lettering to go with it, for longer texts. All of it is drawn here. */
const PascalMenuGlyph *PascalMenuFont_Narrow(int codepoint);
/* A tile of the game's font as it is, all eight columns of it: for ui/cells.h. */
const PascalMenuGlyph *PascalMenuFont_Tile(int tile);
