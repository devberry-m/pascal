#pragma once
#include <stdbool.h>
#include <stdint.h>

/* What an enemy would do if it thought about it. The original leaves the choice of attack and target to luck alone.
 * This only reads and may be called on any frame. It knows what a forecast knows (game/battle.h), and not what the
 * player has chosen for this round. Fighters are named by their records, as there. */

typedef struct PascalDecision {
  int action; /* the game's flag for it: 1 plain blow, 2 a demon's own attack, 4 spell */
  int skill;  /* -1 for the plain blow */
  int ally;   /* whom a spell that helps goes to, else -1 */
} PascalDecision;

/* Weighs the plain blow, the enemy's own three skills and `extra` (or -1). The better something is, the likelier it is
 * chosen: `luck` from 0 to 65535 decides. `last` is the skill it used before (or -1 for the plain blow, -2 for nothing
 * yet), which it is slow to repeat: otherwise the best move of some would be to keep the whole party shocked for good.
 * False if there is nothing to decide, as without a battle. */
bool PascalMind_Decide(int enemy, int extra, int last, int luck, PascalDecision *out);

/* What the attack is worth against this one target: 0 for nothing, around 1 for one that puts it out of action. */
double PascalMind_Worth(int enemy, int action, int skill, int target);

/* An order in which to strike `count` targets (records), best ones likelier first. `luck` as above. */
void PascalMind_Aim(int enemy, int action, int skill, int luck, int *targets, int count);
