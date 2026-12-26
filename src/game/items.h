#pragma once
#include <stdbool.h>
#include <stdint.h>

/* What items, spells and attacks do, read from the player's ROM. Nothing here changes the game's memory.
 * Items and skills are numbered as in translations/en/names.txt.
 *
 * Skills below 0x40 are spells. The rest are attacks that only demons have; they cost nothing. */

enum { PASCAL_ITEMS = 256, PASCAL_SKILLS = 128, PASCAL_STATS = 6 };

/* What an attack counts as. Armor and demons take each kind differently. The names are those of the official English
 * version, whose help on armor lists them. */
typedef enum PascalKind {
  kPascalKind_Sword, /* also every demon's plain attack */
  kPascalKind_Gun,
  kPascalKind_Fire,
  kPascalKind_Ice,
  kPascalKind_Electric,
  kPascalKind_Force,
  kPascalKind_Nerve,
  kPascalKind_Almighty,
  kPascalKind_Expel,
  kPascalKind_Death,
  kPascalKind_Mind,
  kPascalKind_Bind,
  kPascalKind_Charge, /* bites and body blows */
  kPascalKind_Dex,    /* claws, tails and lucky hits */
  kPascalKind_Needle,
  kPascalKind_Support, /* helps the user's own side */
  kPascalKind_Count,
} PascalKind;

typedef enum PascalTarget {
  kPascalTarget_None,       /* nobody: a place, or the game itself */
  kPascalTarget_Enemy,      /* of the group the player chose; the user picks the enemy, a wise one the weakest */
  kPascalTarget_Enemies,    /* hits_min to hits_max of one group, each once */
  kPascalTarget_Group,      /* one whole group */
  kPascalTarget_AllEnemies, /* both groups */
  kPascalTarget_Self,
  kPascalTarget_Ally,
  kPascalTarget_Ailing,     /* an ally with something to cure, or a fallen one */
  kPascalTarget_Person,     /* an ally who is not a demon */
  kPascalTarget_Party,
} PascalTarget;

typedef enum PascalAilment { /* by weight: one can join those before it, but not itself or anything after it */
  kPascalAilment_None,
  kPascalAilment_Happy,
  kPascalAilment_Panic,
  kPascalAilment_Seal,  /* no magic */
  kPascalAilment_Shock,
  kPascalAilment_Freeze,
  kPascalAilment_Bind,
  kPascalAilment_Sleep,
  kPascalAilment_Charm,
  kPascalAilment_Curse,
  kPascalAilment_Frog,
  kPascalAilment_Fly,
  kPascalAilment_Poison,
  kPascalAilment_Paralysis,
  kPascalAilment_Stone,
  kPascalAilment_Down,  /* HP 0; can be revived by anything that revives */
  kPascalAilment_Dead,  /* only Samarecarm, Hangon Incense and healers help */
  kPascalAilment_Count,
} PascalAilment;

typedef enum PascalEffect {
  kPascalEffect_None,       /* it does nothing at all, whatever the game's messages say */
  kPascalEffect_Damage,     /* power times the user's magic power, against defense and magic power */
  kPascalEffect_Strike,     /* power percent of the user's plain attack */
  kPascalEffect_Ailment,    /* only an ailment, or death */
  kPascalEffect_Kiss,       /* paralyzes, and takes a level from people already paralyzed */
  kPascalEffect_DrainHp,    /* damage that heals the user */
  kPascalEffect_DrainMp,
  kPascalEffect_Attack,     /* `step` moves the side's sword, gun and strike power */
  kPascalEffect_Defense,
  kPascalEffect_MagicPower,
  kPascalEffect_Accuracy,   /* and evasion. Only with the option for broken spells, else None */
  kPascalEffect_Ward,       /* keeps some attacks away for a time */
  kPascalEffect_Reflect,
  kPascalEffect_Heal,
  kPascalEffect_HealMp,
  kPascalEffect_Cure,
  kPascalEffect_Revive,
  kPascalEffect_Sacrifice,  /* the user falls */
  kPascalEffect_Stat,       /* a lasting point */
  kPascalEffect_Travel,     /* leaves, returns or shows the way */
  kPascalEffect_Escape,
  kPascalEffect_Peace,      /* fewer encounters or traps */
  kPascalEffect_Summon,
  kPascalEffect_Guard,
  kPascalEffect_Kill,       /* slays without a chance roll against the target */
  kPascalEffect_Random,
} PascalEffect;

typedef struct PascalSkill {
  PascalEffect effect;
  PascalKind kind;
  PascalTarget target;
  int hits_min, hits_max;  /* how many targets; 0 for whole groups and sides */
  int fails;               /* how often it hits nobody whatever happens, in percent; hits_min is then still 1 */
  int power;               /* for damage and strikes, else 0 */
  int step;                /* +1 or -1 for the effects on a side's figures */
  PascalAilment ailment;   /* that it causes */
  int chance;              /* of the ailment, in percent; 100 whenever damage is done */
  bool by_wisdom;          /* the chance is for equal Wisdom, and grows with user's / target's */
  int cost;                /* MP */
  bool battle, field;      /* where it can be used */
  bool demons_only;
} PascalSkill;

/* How much of a kind of attack armor lets through, in percent, or one of these. */
enum { PASCAL_REFLECTS_HALF = -1, PASCAL_REFLECTS = -2, PASCAL_ABSORBS = -3 };

typedef enum PascalItemType {
  kPascalItem_Sword,
  kPascalItem_Gun,
  kPascalItem_Bullets,
  kPascalItem_Head,
  kPascalItem_Body,
  kPascalItem_Arms,
  kPascalItem_Legs,
  kPascalItem_Use,
  kPascalItem_Gem, /* only for trading */
  kPascalItem_Key,
} PascalItemType;

typedef struct PascalItem {
  PascalItemType type;

  /* Equipment. */
  int power, hit;          /* swords and guns; bullets add their power to the gun's */
  int hits_min, hits_max;  /* blows of a sword on one enemy, targets of a gun; 0 for a whole group */
  int fails;               /* as in PascalSkill */
  int defense, evasion;    /* armor */
  int bonuses[PASCAL_STATS]; /* strength, wisdom, magic, vitality, speed, luck */
  bool men, heroine;       /* who may wear it, and with which alignment */
  bool law, neutral, chaos;
  bool cursed;             /* curses its wearer, who cannot take it off again */
  int taken[kPascalKind_Count]; /* armor. Of four pieces the best one counts, not their sum */

  /* Bullets and used items: what it does to its target. */
  PascalKind kind;
  PascalAilment ailment;
  int chance;
  bool by_wisdom;

  /* Used items. All of them are used up. */
  PascalEffect effect;
  PascalTarget target;     /* hits_min and hits_max as in PascalSkill */
  int skill;               /* the spell it casts, or -1 */
  bool battle, field;

  int trade;               /* what a gem is traded for, or -1 */
  int buy, sell;           /* in today's money; 0 if shops do not */
} PascalItem;

/* Each returns false for numbers the game does not use, and then clears `out`. */
bool PascalSkill_Read(int skill, PascalSkill *out);
bool PascalItem_Read(int item, PascalItem *out);

/* What the player's side pays, 0 if nothing. */
int PascalSkill_Cost(int skill);

/* Whether person 0..3 (hero, heroine, Law's friend, Chaos's friend) may wear it, by the game's rules and the
 * person's alignment as it is now. The game's own list also shows things of the wrong alignment and refuses them. */
bool PascalItem_CanWear(int item, int record);

/* Prices are in Macca after the great destruction and in yen before it. */
bool PascalItem_MaccaNow(void);
