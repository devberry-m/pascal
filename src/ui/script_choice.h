#pragma once
#include <stdbool.h>

/* The player's choice between the Japanese and the English scripts there are. */

enum { kPascalMaxChoices = 5 };

/* Puts the settings into effect; to be called every frame. */
void PascalScriptChoice_Apply(void);
/* The names of those to choose from, Japanese first. Returns how many. */
int PascalScriptChoice_List(const char *name[kPascalMaxChoices]);
/* The place in that list. */
int PascalScriptChoice_Get(void);
void PascalScriptChoice_Set(int choice);
