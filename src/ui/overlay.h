#pragma once
#include "host_main.h"

/* Host hooks for this port's overlays; see SnesDesktopHostGame. */
int PascalOverlay_Present(const uint8_t *field, int field_width, int field_height,
                          int drawable_width, int drawable_height,
                          SnesDesktopPresentSurface *out);
int PascalOverlay_HandleEvent(const union SDL_Event *event);
/* Leaves the place of the picture to the host, except on the wide screen, which fills the window. */
void PascalOverlay_ComputeViewport(int width, int height, int drawable_width, int drawable_height,
                                   SnesDisplayViewport *view);
/* The whole picture of the game four times as large, with the English text in it if that is on. */
const uint32_t *PascalOverlay_Compose(const uint32_t *field, int *width, int *height);
