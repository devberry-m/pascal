#pragma once

/* Randomizer. Chests, what demons drop or give, and if wanted what shops sell, hold something else in every
 * playthrough, but the same as long as it lasts. Demons can trade places too, each with one of about its level. It
 * rearranges the game's tables in the memory that holds the ROM, so that maps and lists show what is really there, and puts them back
 * when it is off: it can be switched at any time. */

enum { kPascalRandomizer_Off, kPascalRandomizer_Finds, kPascalRandomizer_FindsAndShops };

/* Once a frame. */
void PascalRandomizer_Update(void);
