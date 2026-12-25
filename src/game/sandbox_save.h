#pragma once
#include <stdint.h>

/* The save file that the Demo Sandbox begins with (ui/sandbox.h), as the game itself writes one. It holds what a player
 * owns and has done, and nothing of the ROM. */
enum { kPascalSandboxSaveSize = 0x1000 };
extern const uint8_t kPascalSandboxSave[kPascalSandboxSaveSize];
