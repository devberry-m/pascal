#pragma once
#include <stdbool.h>

/* The Demo Sandbox: a prepared game to try the port with, in Tokyo before the flood. While it is on, saves and save
 * states go to saves/sandbox and settings are not written, so nothing of the player's own changes. Each of these
 * restarts the console, so they may only be called between two frames. */

bool PascalSandbox_IsOn(void);
/* Goes on from the sandbox's first save file, which is the prepared one until the player saves there. False, with
 * everything as it was, if the player's own game could not be written to its file first. */
bool PascalSandbox_Enter(void);
/* Puts the prepared save back in the first file and begins there. */
void PascalSandbox_StartOver(void);
/* Back to the title with the player's own saves and settings. */
void PascalSandbox_Leave(void);
