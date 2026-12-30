#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "host_main.h"
#include "ui/canvas.h"

/* The windows, lettering and table of 1992 on a wide window. Either the frame of that picture is made wider, with the
 * scene in its middle, or the scene is as wide as the window and the rest lies over it. Nothing is stretched. */

/* Where a small map has room, in pixels; `side` is 0 if there is none, and -1 if the picture is the last one again, with
 * all that was on it. */
typedef struct PascalClassicCorner { int left, top, side; } PascalClassicCorner;

/* `whole` is the original picture enlarged, with all that this port adds to it. It is shown as it is on pages of their
 * own, or if `only_whole` is set. False when the ordinary picture has to do. */
bool PascalClassic_Present(const uint32_t *field, const PascalCanvas *whole, bool only_whole, int drawable_width,
                           int drawable_height, PascalClassicCorner *corner, SnesDesktopPresentSurface *out);
void PascalClassic_Reset(void);
void PascalClassic_Forget(void);
/* Whether the last picture shown was one of these, which fill the window by themselves. */
bool PascalClassic_FillsWindow(void);
