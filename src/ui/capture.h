#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Screenshots and videos, saved in captures/ beside the game. Videos need ffmpeg on the computer. */

struct SnesDesktopPresentSurface;
union SDL_Event;

/* Whether a finished picture has to pass through PascalCapture_Picture. */
bool PascalCapture_Busy(void);
/* Saves what was asked for, then puts messages over the picture: they are not in what is saved. `whole`: the picture
 * fills the window; if not it is the game's own, with pixels that are not square. */
void PascalCapture_Picture(struct SnesDesktopPresentSurface *picture, bool whole, int window_width, int window_height);
bool PascalCapture_HandleEvent(const union SDL_Event *event);
/* True if a button of the gamepad was meant for this. */
bool PascalCapture_HandleButton(int button, bool back_held);
/* Ends a video that is still running and waits until everything is on the disk. */
void PascalCapture_Quit(void);
