#pragma once
#include <stdbool.h>

/* How much easier or harder the chosen difficulty makes a fight. Only numbers and rules are here, so that forecasts and
 * the game agree. src/patches/difficulty.c puts them into effect.
 *
 * The original is hardest at its start and gets easier from there. So Hard and Merciless ask for a little more at
 * first, and for most of it from the middle of the story on: what counts is the level of the enemy. */

enum { kPascalDifficulty_Easy, kPascalDifficulty_Normal, kPascalDifficulty_Hard, kPascalDifficulty_Merciless,
       kPascalDifficultyCount };

/* Of the original damage, for an enemy of this level: what the party takes and what it deals. */
int PascalDifficulty_TakenPercent(int level, bool boss);
int PascalDifficulty_DealtPercent(int level, bool boss);

/* The damage of one blow as it reaches the target, with the difficulty and the two settings for damage. Fighters are
 * named by their records, see game/battle.h. A blow that comes back to its own side keeps its strength. */
int PascalDifficulty_Damage(int attacker, int target, int damage);

/* How many of its turns a boss cannot be kept from after it has lost one. 0 is the original: it can be held forever. */
int PascalDifficulty_BossGuard(void);
/* Whether a boss with this much of its health left acts a second time at the end of the round. */
bool PascalDifficulty_BossActsTwice(int level, int hp, int max_hp);
/* The attack a boss has on Merciless besides its own three, or -1. */
int PascalDifficulty_BossMove(int boss);

/* With the level limit on, who has reached this level learns nothing more for now. It rises with the story, always a
 * little above the bosses that come next. */
int PascalDifficulty_LevelCap(void);

/* How often an enemy thinks about what it does, in percent. Otherwise it leaves that to luck, as in the original. */
int PascalDifficulty_Cunning(int level, bool boss);
