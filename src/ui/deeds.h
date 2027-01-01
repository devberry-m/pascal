#pragma once
#include <stdbool.h>

/* What players have done that no rule about the game's memory can tell. RecompLauncher's list for Pascal has these by
 * name. All others in the list are such rules, see achievements.h. */

/* `earlier`: the save that was loaded had it already. */
typedef void (*PascalDeedFn)(const char *name, bool earlier);
/* Once a frame that has really happened. */
void PascalDeeds_Look(PascalDeedFn tell);
/* What the player is in now comes from a save file or a state. */
void PascalDeeds_Loaded(void);
