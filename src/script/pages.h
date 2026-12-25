#pragma once
#include <stdbool.h>

/* Lays out another translation's text in the game's text box. */

enum { kPascalMaxText = 4096 };

/* Turns the line ends of a text made for lines of 24 letters into | where a new line says
 * something, such as after a speaker's name, and into spaces elsewhere. With `rows` the text
 * is a list, and what its lines had room for begins a new row. */
void PascalPages_Reflow(char *text, bool rows);
/* Whether it begins with who speaks. */
bool PascalPages_HasSpeaker(const char *text);
/* Whether the text fits a box with this many lines. */
bool PascalPages_Fits(const char *text, int room);
/* Joins and divides pages so that each fits a box with this many lines, \f between them.
 * `waits`: the game waits for the player after this text. The result is to be freed. */
char *PascalPages_Set(char *const *page, int count, int room, bool waits, bool rows);
