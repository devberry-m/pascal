#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The demons and bosses as the game defines them, for the Compendium. Everything is read from the ROM, changes nothing
 * and may be called on any frame. Demons are named by their number, as in translations/en/names.txt.
 *
 * The game keeps its own record of the demons beaten with the analyzer: PascalDemon_Known() in game/battle.h.
 * A book that shows more than that, or than the demons in the stock, gives things away. */

enum {
  PASCAL_DEMON_COUNT = 255, /* demon.00 to demon.FE */
  PASCAL_BOSS_COUNT = 38,   /* boss.00 to boss.25; the later names belong to things, not enemies */
  PASCAL_RACE_COUNT = 39,   /* class.00 and on */
};

typedef struct PascalDemonSkill {
  int id;     /* as in game/items.h, or -1 for none */
  int chance; /* percent of its turns in which it uses this as an enemy, if nothing keeps it from it */
} PascalDemonSkill;

typedef struct PascalDemon {
  int id;
  bool boss;
  int race;               /* class.XX of names.txt */
  int level, hp, mp;
  int stats[6];           /* strength, intelligence, magic, vitality, speed, luck */
  int alignment;          /* as in game/alignment.h */
  int attack, hit, defence, evasion, magic_power, magic_effect;
  int blows_least, blows_most; /* of a plain attack. 0 at least: it can miss outright. */
  bool blows_all;         /* the plain attack goes once at everybody */
  int plain_chance;       /* percent of its turns; also what is left when a skill cannot be used */
  PascalDemonSkill skills[3];

  int group_least, group_most; /* how many come at once. 0 for bosses: they come as the story wants. */

  /* For each one beaten. */
  int money, magnetite;
  int drop;               /* an item, or -1 */
  int drop_permille;
  int stone_permille;     /* a magic stone, or once in eight a better one */

  /* In the party. 0 for bosses. */
  int summon_price;
  int upkeep;             /* magnetite for each step, in tenths */

  bool can_join;          /* some way of talking can win it, at the right level and side: see game/talk.h */
} PascalDemon;

/* False, with everything 0, if there is no such demon or boss. */
bool PascalDemon_Read(int demon, PascalDemon *out);
bool PascalBoss_Read(int boss, PascalDemon *out);

/* Whether the demon is in the party or waits in the computer. */
bool PascalDemon_Owned(int demon);
/* Whether the player may be told about it by a setting that says "Known": it was with them at some time, or the game's
 * own analyzer has it on record. The analyzer never says what hurts a demon: see patches/demon_memory.h. */
bool PascalDemon_OnRecord(int demon);

/* Experience for each human of that level, for each one beaten. */
int PascalDemon_Experience(const PascalDemon *demon, int level);

/* Whether two demons can make it in the fusion house, by the story as it stands. The first call after certain story
 * events takes some milliseconds. */
bool PascalDemon_Fusable(int demon);

/* Where demons are met by chance. Fights that belong to the story are not in here. */
typedef struct PascalHome {
  bool city;
  int area;   /* of game/places.h, or -1 in the city */
  int x, y;   /* a square there, for PascalPlaces_NameAt or PascalCity_District */
  int chance; /* percent of the fights there that are with this demon, at least 1 */
} PascalHome;

/* All homes of a demon, the most likely first: one for each area, and one for each district of the city of today.
 * Returns their number, at most max. */
int PascalDemon_Homes(int demon, PascalHome *out, int max);

typedef struct PascalMeeting {
  int demon;
  int chance; /* percent, rounded, at least 1 */
} PascalMeeting;

/* The demons that can be met on a square, the most likely first. At most 16; none where it is safe. */
int PascalDemon_MetAt(bool city, int x, int y, PascalMeeting *out, int max);
/* The same for the square the party stands on. */
int PascalDemon_MetHere(PascalMeeting *out, int max);
/* Which of them can be met by chance anywhere, at any time of the story. The game also has groups that wait nowhere. */
void PascalDemon_MarkMet(bool met[256]);
