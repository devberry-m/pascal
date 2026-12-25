#pragma once
#include <stdbool.h>
#include <stdint.h>

/* A 32-bit ARGB drawing surface with antialiased TrueType text. */
typedef struct PascalCanvas {
  uint32_t *pixels;
  int width, height;
} PascalCanvas;

/* Draws with this font from now on; false if it cannot be loaded. */
bool PascalFont_Use(const char *path);
/* Draws with the lettering of the game's own menus from now on, in whole pixels. */
void PascalFont_UseMenus(void);
/* Sets the menus' letters closer together, for a name in a narrow column, or uses the narrow ones. */
typedef enum PascalLetters { kPascalLetters_Usual, kPascalLetters_Close, kPascalLetters_Narrow } PascalLetters;
void PascalFont_Tighten(PascalLetters letters);
bool PascalFont_IsMenus(void);
void PascalCanvas_Fill(PascalCanvas *c, int x, int y, int w, int h, uint32_t argb);
/* Draws UTF-8 text with its top at y; returns the x just past the last glyph. */
int PascalCanvas_Text(PascalCanvas *c, int x, int y, int size, uint32_t argb,
                      const char *text);
int PascalCanvas_TextWidth(int size, const char *text);
