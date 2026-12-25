#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Reads the English out of a cartridge image with a fan translation in it.
 *
 * Aeon Genesis kept the game's messages in their order, with the commands
 * between the words, and moved them to the added half of the ROM. So a message
 * of the original and its translation can be walked side by side. */

/* A piece of the game's own script, as in translations/en, and what it says there. */
typedef struct PascalPatchPiece {
  uint32_t address, length;
  char *english;   /* in the form of translations/en, \f between pages; NULL if there is none */
  int cost;        /* how badly the two lengths match */
  int room;        /* the lines its box holds, or 0 if no message has it */
  bool rows;       /* a list: the original begins several of its lines further right */
  bool waits;      /* the game waits for the player after it */
  int hold;        /* or it goes on by itself after so many frames, if this is known */
  bool alone;      /* no English is beside it in one of its boxes */
} PascalPatchPiece;

/* Fills in the English of pieces whose boxes are known. They must be in the order of their addresses. */
void PascalPatchText_Read(const uint8_t *stock, const uint8_t *image, PascalPatchPiece *pieces, int count);
/* Fills in `room`, `rows`, `waits` and `hold`. */
void PascalPatchText_Boxes(const uint8_t *stock, PascalPatchPiece *pieces, int count);
/* Several pieces may share a box. One without English beside others that have it gets an empty
 * one, as the others say it all. If the English is too long for the box together, the later
 * piece gets a page of its own: its English then begins with \f. */
void PascalPatchText_Share(const uint8_t *stock, PascalPatchPiece *pieces, int count);
/* The sentence at an address: the labels of the status screen are cut to four letters there,
 * and are not read. A name is at the address that its table holds. */
char *PascalPatchText_Line(const uint8_t *image, uint32_t address);
char *PascalPatchText_Name(const uint8_t *image, uint32_t pointer);

/* The signs over doors, such as STAIRS. The game keeps them apart from its script, in letters of their own. */
enum { kPascalSignCount = 19, kPascalSignSize = 9 };
/* False if there is something else than letters. */
bool PascalPatchText_Sign(const uint8_t *image, int sign, char text[kPascalSignSize]);
