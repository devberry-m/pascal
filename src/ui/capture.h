#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Screenshots and videos, saved in captures/ beside the game. Videos need ffmpeg on the computer. */

struct SnesDesktopPresentSurface;

/* Whether a finished picture has to pass through PascalCapture_Picture. */
bool PascalCapture_Busy(void);
/* Saves what was asked for, then puts messages over the picture: they are not in what is saved. `whole`: the picture
 * fills the window; if not it is the game's own, with pixels that are not square. `taken`: so much of it at the top has
 * something else already. */
void PascalCapture_Picture(struct SnesDesktopPresentSurface *picture, bool whole, int taken, int window_width,
                           int window_height);
/* A picture, or the start or end of a video, with the next picture that is shown. */
void PascalCapture_Shot(void);
void PascalCapture_Video(void);
/* Ends a video that is still running and waits until everything is on the disk. */
void PascalCapture_Quit(void);
