#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "game/items.h"

/* The battle as the game has it in memory, and what an attack would do. Everything here only reads, and may be
 * called on any frame.
 *
 * Fighters are named by the offset of their record: four people from 0, their demons from 0x180 and the enemies from
 * 0x600, 0x60 apart. There is no luck in the game's damage: only in how many blows there are, whether they land, and in
 * ailments. Level, moon, alignment and the place in the party change nothing here, except through a fighter's
 * figures, which already hold them. */

enum { PASCAL_PARTY = 6, PASCAL_FOES = 8, PASCAL_FOE_GROUPS = 2, PASCAL_BOSSES = 54 };

typedef enum PascalAffinityKind {
  kPascalAffinity_Unknown, /* also: does not apply, as for spells that help */
  kPascalAffinity_Weak,
  kPascalAffinity_Normal,
  kPascalAffinity_Resist,
  kPascalAffinity_Null,
  kPascalAffinity_Repel,
  kPascalAffinity_Drain,
} PascalAffinityKind;

typedef struct PascalAffinity {
  PascalAffinityKind kind;
  int percent; /* of the damage, or of the chance for spells that only cause an ailment. For Repel, what comes back. */
} PascalAffinity;

typedef enum PascalAttack {
  kPascalAttack_None,
  kPascalAttack_Plain, /* a person's sword, or what a demon does without a skill */
  kPascalAttack_Gun,
  kPascalAttack_Skill,
  kPascalAttack_Item,
  kPascalAttack_Defend,
} PascalAttack;

typedef struct PascalFighter {
  int record;         /* names the fighter, or -1 for an empty place */
  int demon;          /* demon or boss number; for people 0..3, as in the names of the party */
  bool person, boss;
  bool alive;         /* not fallen, dead or gone */
  int level, hp, max_hp, mp, max_mp;
  uint16_t ailments;  /* bit n is PascalAilment n+1 */
  PascalAilment worst; /* the one the game shows */
  bool defending;     /* until the own turn comes */
  PascalAttack action; /* what was chosen for this round */
  int action_id;      /* skill or item of it, else -1 */
} PascalFighter;

typedef struct PascalFoes {
  bool active;        /* somebody is left */
  int demon;          /* as in PascalFighter */
  bool boss;
  int started, left;
  PascalFighter members[PASCAL_FOES];
} PascalFoes;

/* The most steps that Sukukaja and Sukunda take, and Fog Breath, with the option for broken spells. */
enum { kPascalMostAimStep = 4, kPascalMostBreathStep = 2 };

/* What is in force for one side. */
typedef struct PascalBattleSide {
  int attack, defense, magic, accuracy;                     /* steps, 0 if unchanged. See PascalBattle_StepGap. */
  int attack_percent, defense_percent, magic_percent;       /* what the steps make of the figures */
  bool reflects_magic, reflects_blows;  /* until the end of the round; guns and demons' skills are no blows */
  bool stops_tricks;                    /* demons' skills that are not spells */
  bool stops_fire, stops_ice;
} PascalBattleSide;

typedef enum PascalBattleMenu {
  kPascalMenu_None,    /* nothing is asked */
  kPascalMenu_Main,    /* fight, escape, talk, auto */
  kPascalMenu_Command, /* what one member does */
  kPascalMenu_Confirm, /* yes or no before the round */
  kPascalMenu_Skills,
  kPascalMenu_Items,
  kPascalMenu_Foes,    /* which of two groups */
  kPascalMenu_Ally,    /* which member of the party */
  kPascalMenu_Comp,    /* the computer: order of the party, summon, analyze */
  kPascalMenu_Other,   /* talking, the order of the party, whom to summon */
} PascalBattleMenu;

typedef struct PascalBattle {
  PascalFoes foes[PASCAL_FOE_GROUPS];
  PascalFighter party[PASCAL_PARTY];   /* in marching order */
  PascalBattleSide ours, theirs;
  bool surprise, ambushed;             /* we caught them, they caught us */
  bool fighting;                       /* the round is being fought: no menu will open */
  bool no_talk;

  PascalBattleMenu menu;
  int row;                             /* the cursor, from 0; in lists, the entry of the whole list */
  int actor;                           /* record of who is being commanded or acting, or -1 */
  PascalAttack attack;                 /* what the cursor stands for or has been chosen, or None */
  int id;                              /* skill or item under the cursor or chosen, or -1 */
  int other_id;                        /* a demon's Extra: luck decides between id and this; else -1 */
  int third_id;                        /* a third Extra skill when BugFixes enables all three; else -1 */
  int target;                          /* record of the ally under the cursor, or -1 */
  int target_group;                    /* the enemies aimed at, 0 or 1 */
} PascalBattle;

/* What the accuracy steps of both sides add to the target's evasion over the attacker's accuracy, by record. In the
 * original nothing reads those steps, and without the option for broken spells this is 0. */
int PascalBattle_StepGap(int attacker, int target);

/* Shared with the optional corrections to the battle routines. */
int PascalBattle_ForceHigh(int attacker);
bool PascalBattle_WallBlocks(int attacker, int side);

/* False if no battle is on, or its enemies have not come yet. */
bool PascalBattle_Read(PascalBattle *out);

/* How a demon or boss takes a kind of attack. Some bullets count as kPascalKind_Support: demons take that in their
 * own way too. */
PascalAffinity PascalBattle_KindAffinity(int demon, bool boss, PascalKind kind);
PascalAffinity PascalBattle_Affinity(int demon, bool boss, int skill);
/* A sword, or with a gun the bullets alone: the gun itself does not matter. */
PascalAffinity PascalBattle_WeaponAffinity(int demon, bool boss, int item);
/* A demon's plain attack. */
PascalAffinity PascalBattle_PlainAffinity(int demon, bool boss);
/* How a member of the party takes it, by the armor worn or the kind of demon. */
PascalAffinity PascalBattle_OwnAffinity(int record, PascalKind kind);

typedef enum PascalFate {
  kPascalFate_Lands,
  kPascalFate_NoEffect,  /* the target or a ward lets nothing through */
  kPascalFate_Returns,   /* the attacker takes it, unless it has no effect there: then most is 0 */
  kPascalFate_Heals,     /* the target gains HP by it */
} PascalFate;

typedef struct PascalForecast {
  PascalAffinity affinity;
  PascalKind kind;
  PascalFate fate;
  bool warded;                /* the fate is a ward's doing and may be gone next round */
  int least, most;            /* HP that a blow which lands takes, or gives if the fate is Heals */
  int hit_chance;             /* percent for each blow */
  PascalAilment ailment;      /* that a landing blow may cause. Down and Dead take all HP. */
  int ailment_chance;         /* percent, of a blow that lands */
  int blows_least, blows_most; /* in all; 0 means the whole attack can go wide */
  bool same_target;           /* they stay on one enemy until it falls; otherwise each goes to another one */
  int total;                  /* HP taken from the group in all, on average */
  int kills_percent;          /* enemies that fall on average, times 100 */
  bool dims;                  /* takes accuracy and evasion, as Fog Breath does with the option for broken spells */
} PascalForecast;

/* What an attack does to a group, 0 or 1 for the enemies. For attackers on the other side the group is the party
 * and `group` does not matter. `id` is a skill or item; swords and guns are the ones carried. False if it is no
 * attack, somebody is missing, or no battle is on. What keeps the attacker from acting at all is not counted: see
 * its ailments (Seal stops spells; Happy and Panic every second or fourth time). */
bool PascalBattle_Predict(int attacker, PascalAttack attack, int id, int group, PascalForecast *out);
/* The same against one fighter only; total and kills then mean one blow. */
bool PascalBattle_PredictOn(int attacker, PascalAttack attack, int id, int target, PascalForecast *out);

/* Whether the player's computer has data on the demon: it was beaten while the analyzer was installed. The game
 * never keeps data on bosses, nor on the demon numbered 0. */
bool PascalDemon_Known(int demon);
