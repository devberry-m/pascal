#pragma once

/* Reads out what the game shows, with the Speech setting on: messages, the
 * selected choice of its menus and lists, and the player's surroundings. Text
 * comes in English from translations/en. Call once per picture. */
void PascalNarrate_Update(void);
void PascalNarrate_Forget(void);
