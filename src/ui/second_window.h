#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "frame_views.h"

/* The second screen as a window beside the usual one (second_window.c), or the lower one of an Android handheld
 * (android.c): hooks for the host. */
struct SDL_Window;
union SDL_Event;

void PascalSecond_Attach(struct SDL_Window *window);
int PascalSecond_View(const uint8_t *field, int width, int height, unsigned index, int drawable_width,
                      int drawable_height, SnesSecondaryView *out);
/* Whether there is anything to draw it on. */
bool PascalSecond_IsThere(void);
/* Whether there are buttons on the screen that say what they do. */
bool PascalSecond_ShowsButtons(void);
bool PascalSecond_HandleEvent(const union SDL_Event *event);
