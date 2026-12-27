#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The game's own characters inside a text. Each is a code of three bytes from the range that Unicode leaves to
 * private use: the font's tile, and which voicing mark stands above it. So Japanese can take every way that English
 * does, and only who draws the letters has to know. */

enum { kPascalCell_First = 0xE000, kPascalCell_Voiced = 0x100, kPascalCell_HalfVoiced = 0x200, kPascalCell_End = 0xE300,
       kPascalCell_Bytes = 3 };
enum { kPascalMark_Voiced = 0x9E, kPascalMark_HalfVoiced = 0x9F }; /* tiles */

static inline bool PascalCell_Is(int codepoint) {
  return codepoint >= kPascalCell_First && codepoint < kPascalCell_End;
}
static inline int PascalCell_Tile(int codepoint) { return codepoint & 0xFF; }
/* The tile of the mark, or 0. */
static inline int PascalCell_Mark(int codepoint) {
  return codepoint & kPascalCell_Voiced ? kPascalMark_Voiced : codepoint & kPascalCell_HalfVoiced
      ? kPascalMark_HalfVoiced : 0;
}

/* Writes the three bytes for a cell of PascalTextRow: the tile, and the mark's tile in the high byte. */
static inline void PascalCell_Put(char *out, uint16_t cell) {
  const int mark = cell >> 8, code = kPascalCell_First | (cell & 0xFF) |
      (mark == kPascalMark_Voiced ? kPascalCell_Voiced : mark == kPascalMark_HalfVoiced ? kPascalCell_HalfVoiced : 0);
  out[0] = (char)(0xE0 | code >> 12), out[1] = (char)(0x80 | (code >> 6 & 0x3F)), out[2] = (char)(0x80 | (code & 0x3F));
}

/* The code at this place of a text, or 0 if none begins here. */
static inline int PascalCell_At(const char *text) {
  const unsigned char *s = (const unsigned char *)text;
  if (s[0] != 0xEE || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80) return 0;
  const int code = 0xE000 | (s[1] & 0x3F) << 6 | (s[2] & 0x3F);
  return PascalCell_Is(code) ? code : 0;
}

static inline bool PascalCell_In(const char *text) {
  while ((text = strchr(text, '\xEE'))) {
    if (PascalCell_At(text)) return true;
    text++;
  }
  return false;
}
