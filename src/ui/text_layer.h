#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ui/script.h"

/* What the game has written on one of its text backgrounds, and the English for it.
 * The game writes text to background 3, over the party list on background 4, and both use
 * the same font: a tile's number is the character's code. The row above a line holds only
 * the voicing marks. */

enum { kPascalTextRows = 32, kPascalMaxLabels = 96 };

typedef struct PascalTextLayer {
  const uint16_t *map;
  uint32_t tiles;
  uint8_t source[256]; /* the row of pixels of the map that each scanline shows */
  PascalTextRow rows[kPascalTextRows];
  int count, labels;
  bool english, original;
  unsigned version; /* of the script the labels are from */
  int wiped; /* the frame when the game began to take this text away, or 0 */
  bool gone[kPascalTextRows]; /* then, the rows it has taken already */
  PascalLabel label[kPascalMaxLabels];
  /* How ui/text.c draws each label over the game's picture. */
  uint32_t ink[kPascalMaxLabels]; /* 0: nothing to draw */
  int size[kPascalMaxLabels];     /* names: the largest that fits */
  bool brief[kPascalMaxLabels];   /* names: whether only the shorter form fits */
} PascalTextLayer;

/* Reads a background (0 to 3). `dialogue`: look for whole messages too; `letters`: for the
 * single kana of the name entry too; `english` off leaves out the labels. */
void PascalTextLayer_Read(PascalTextLayer *l, int layer, int height, bool dialogue, bool letters, bool english);
/* The same with whole messages in the game's own characters, for who plays in Japanese. */
void PascalTextLayer_ReadOriginal(PascalTextLayer *l, int layer, int height);
/* The scanline where a row starts, or -1 if none of it is on screen. */
int PascalTextLayer_RowTop(const PascalTextLayer *l, int row, int height);
