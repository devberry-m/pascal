#pragma once
#include "remaster/paint.h"
#include "ui/settings_menu.h"

/* The settings menu and the page with the presets, which take up the whole window in both layouts. */

/* Room for a small picture of the game in the settings, in units of the page. */
enum { kPascalPreviewWidth = 820, kPascalPreviewHeight = 461 };
typedef struct PascalPreview {
  const uint32_t *pixels; /* NULL for none */
  int width, height;
} PascalPreview;

/* Begins a page on a canvas of that many pixels. The page is wide enough for its parts in any window. */
bool PascalUi_BeginOptions(PascalPaint *p, int pixel_width, int pixel_height);
void PascalUi_Options(PascalPaint *p, const PascalPreview *preview);
/* What is at a place of the page drawn last, as parts of its width and height. */
bool PascalUi_OptionsAt(float x, float y, PascalMenuTarget *out);

/* The picture on the card of a preset, drawn here from nothing. */
enum { kPascalCardWidth = 196, kPascalCardHeight = 110 };
const uint32_t *PascalUi_CardPicture(PascalPreset preset);
