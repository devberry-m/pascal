#pragma once
#include <stdbool.h>
#include <stddef.h>

/* What the settings menu offers: every option with its texts, and what each preset sets it to. A preset only fills
 * in values. Afterwards every option is the player's own again. */

typedef enum PascalGroup {
  kPascalGroup_Display,
  kPascalGroup_Comfort,
  kPascalGroup_Intel,     /* what the original kept hidden */
  kPascalGroup_Challenge,
  kPascalGroup_Rules,
  kPascalGroup_Achievements,
  kPascalGroup_Controls,
  kPascalGroup_Accessibility,
  kPascalGroup_Language,
  kPascalGroupCount,
} PascalGroup;

typedef enum PascalPreset {
  kPascalPreset_Original,
  kPascalPreset_Enhanced,
  kPascalPreset_Experimental,
  kPascalPreset_Custom,
  kPascalPresetCount,
} PascalPreset;

typedef struct PascalOption PascalOption;

const char *PascalOptions_GroupName(PascalGroup group);
/* The option in a row of a group, or NULL past the last one. */
const PascalOption *PascalOptions_At(PascalGroup group, int row);
int PascalOptions_Count(PascalGroup group);
/* The options of Challenge and Rules that are not as in 1992, by name, and how many. For a game that has begun, a
 * Nuzlocke run is one of them, whatever the setting for the next one says. */
int PascalOptions_OtherRules(char *names, size_t size);
/* Whether a setting makes the game easier than it was in 1992. */
bool PascalOptions_Easier(void);
/* Whom a Nuzlocke run has cost so far, or NULL. */
const char *PascalOptions_Losses(void);

const char *PascalOption_Label(const PascalOption *o);
/* The value as the menu shows it; good until the next call. */
const char *PascalOption_Value(const PascalOption *o);
/* What the option does, or does as it is set now. */
const char *PascalOption_Help(const PascalOption *o);
/* Why it has no effect with the others as they are, or NULL. */
const char *PascalOption_Blocked(const PascalOption *o);
/* Whether it can go one step down, or up. */
bool PascalOption_CanStep(const PascalOption *o, int by);
/* One step. With `around` the last is followed by the first. False if nothing changed. */
bool PascalOption_Step(const PascalOption *o, int by, bool around);
/* What to ask before the next step, because it cannot be taken back, or NULL. */
const char *PascalOption_Question(const PascalOption *o);
bool PascalOption_IsOff(const PascalOption *o);
/* Whether the player has changed it since choosing a preset. */
bool PascalOption_Changed(const PascalOption *o);

const char *PascalPreset_Name(PascalPreset preset);
/* A sentence about it, and what it brings, line by line; NULL past the last one. `chosen`: a preset is in
 * force already. Valid until the next call. */
const char *PascalPreset_About(PascalPreset preset);
const char *PascalPreset_Point(PascalPreset preset, int line, bool chosen);
/* Fills in the values. Custom changes none: it only marks them as the player's own. */
void PascalPreset_Use(PascalPreset preset);
/* The one in force: Custom as soon as an option differs. */
PascalPreset PascalPreset_Now(void);
/* The one the values came from, never Custom. */
PascalPreset PascalPreset_Base(void);
int PascalPreset_Changes(void);
