#pragma once
#include <stdbool.h>
#include <stddef.h>

/* The party heals itself with the spells it knows, as if they had been cast one by one from the MAGIC menu: the same
 * MP, the same points, and chance by the game's own random numbers. The fallen are left alone, since a revival can
 * fail for good. */

enum { PASCAL_MOST_CASTS = 64 };

typedef struct PascalCast {
  int caster, target; /* offsets of their records; -1 for the whole party */
  int spell, cost;
} PascalCast;

typedef struct PascalHealing {
  PascalCast casts[PASCAL_MOST_CASTS];
  int count, cost;
  int healed, cured;    /* points of HP and ailments */
  int hurt, ailing;     /* members still below their maximum, and with an ailment of any kind, afterwards */
  int fallen;           /* dead or dying */
  bool more;            /* it stopped at the most casts for one go, with MP left for others */
  bool short_of_mp;     /* another spell would have been cast, had there been MP for it */
  bool held_back;       /* there is a spell, but most of it would go to waste */
} PascalHealing;

/* Works out what would be cast now, and with `cast` does it. False if there is nothing to cast. The caller sees to it
 * that the party stands in a dungeon or the city with no menu open. */
bool PascalQuickHeal(PascalHealing *out, bool cast);
