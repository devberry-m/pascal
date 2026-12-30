#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The game's picture taken apart: every background and the sprites by themselves, as they
 * were on each line. The remaster layout uses it to show the view without the windows that
 * the game lays over it, and to find out what is written where. */

enum { kPascalFieldWidth = 256, kPascalFieldHeight = 224, kPascalLayerCount = 6 };
enum {
  kPascalFigures = 0,   /* background 1: pictures and marks in front of the view */
  kPascalView = 1,      /* background 2: the first-person view, or the city */
  kPascalText = 2,      /* background 3: the frame, windows and text */
  kPascalParty = 3,     /* background 4: the list of the party */
  kPascalSprites = 4,   /* people and demons */
  kPascalInterface = 5, /* sprites of the menus: the blue panels and the cursor's bar */
};

typedef struct PascalLayers {
  bool valid;                          /* false while the screen is off or in mode 7 */
  unsigned number;                     /* another one for every picture */
  uint8_t shown;                       /* a bit for each layer seen on some line */
  uint8_t mode[kPascalFieldHeight];    /* video mode of each line; 0xFF is a dark one */
  uint8_t brightness;                  /* 0 to 15, of the middle line */
  uint8_t row[4][kPascalFieldHeight];  /* the row of pixels of each background's map on each line */
  int scroll_x[4], scroll_y[4];        /* of each background, on the middle line; the picture's first row is row 1 there */
  int cursor[4];                       /* the cursor's bar: left, top, right, bottom; empty if there is none */
  uint32_t pixels[kPascalLayerCount][kPascalFieldHeight][kPascalFieldWidth]; /* ARGB; alpha 0 is nothing */
} PascalLayers;

/* Draws the finished frame, keeping the layers if somebody asked for them. */
void PascalLayers_DrawFrame(void);
/* Whether to keep the layers from the next frame on. */
void PascalLayers_Want(bool wanted);
/* An entry of a background's map as video memory has it now, by its column and row of tiles, and its 8 by 8 pixels. */
enum { kPascalTile = 8 };
uint16_t PascalLayers_Entry(int layer, int column, int row);
void PascalLayers_DrawEntry(int layer, uint16_t entry, uint32_t out[kPascalTile][kPascalTile]);
/* The last frame's layers, or NULL if they were not kept. */
const PascalLayers *PascalLayers_Get(void);
/* The view without windows: what the picture shows where nothing covers it, and elsewhere the
 * layers below put together again. `out` has room for the whole field. */
void PascalLayers_ComposeView(const PascalLayers *l, const uint32_t *field, uint32_t *out);
void PascalLayers_Forget(void);
bool PascalLayers_IsSpeculativePresent(void);
bool PascalLayers_EnterSpeculativePresent(void);
void PascalLayers_LeaveSpeculativePresent(void);
