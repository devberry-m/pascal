#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Reads the official English of the game's iOS version out of the player's own copy of the
 * app: the .ipa file, or the program file in it. translations/ios.txt says where each text is.
 * Nothing in the app is run or changed, and one that is still encrypted is refused. */

/* Hands over each text with its key as in translations/en, in order. There is more than one
 * page where the app has a new page; a text may be empty where the one before says it all.
 * False if the player has not chosen the app, or it cannot be used. */
bool PascalAppText_Read(void (*take)(const char *key, char *const *page, int count));
