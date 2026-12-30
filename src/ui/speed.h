#pragma once
#include <stdbool.h>

#include "ui/controls.h"

/* The game at one and a half times, twice and three times its speed: while a key or button is held, or from one press to
 * the next. The player chooses the keys and buttons in the settings under Controls. At first there are none. */

/* Speeds are counted in halves of the usual one. */
enum { kPascalSpeed_Usual = 2 };
/* Host hook: the speed now. */
int PascalSpeed_Now(void);
/* Host hook, to be asked once for each picture: how many frames of the game go by until it is shown. */
int PascalSpeed_Frames(void);
/* The speed as a sign for the screen, or NULL for the usual one. */
const char *PascalSpeed_Sign(void);
/* Host hook: the speed, if the host has to say it on the screen, or 0. The wide layout does it by itself. */
int PascalSpeed_ForHost(void);

/* One of the three that switch a speed on and off. False while pages lie over the game. */
bool PascalSpeed_Toggle(PascalAction action);
