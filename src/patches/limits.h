#pragma once
#include <stdbool.h>

/* Two rules for those who want fewer means: how many items a party uses in one battle, and how many of its demons it
 * can have with it. */

enum { kPascalNoLimit = 99 };

/* What the settings allow, or kPascalNoLimit. */
int PascalLimits_Items(void);
/* The game itself takes three demons, and four from some point of the story on. */
int PascalLimits_Demons(void);

/* When a setting has changed, and before each frame. */
void PascalLimits_Apply(void);
void PascalLimits_Update(void);
