#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The fusion house: what demons make together, and what the player is choosing there.
 * Nothing here changes the game's memory. Demons are named by their number, as in translations/en/names.txt.
 *
 * What decides a result: the kinds and levels of the demons, which story events have happened, and with some
 * kinds the order in which they are chosen. The moon plays no part and there are no accidents. Chance only
 * enters with Messians and Gaians, and with a few sets of three (kPascalFusion_Unknown).
 * The new demon inherits nothing: its figures are always those of its kind. */

enum {
  PASCAL_FUSION_DOG = 0x134,  /* the hero's dog, offered beside the demons for a part of the story */
  PASCAL_FUSION_VASE = 0x109, /* a demon carried in a vase, offered beside the demons for swords */
  PASCAL_FUSION_SLIME = 0xF5, /* what fusions that go wrong by rule make */
  PASCAL_FUSION_STOCK = 13,   /* the most demons a list of the house can hold */
};

typedef enum PascalFusionKind {
  kPascalFusion_Impossible,
  kPascalFusion_Normal,
  kPascalFusion_Element,
  kPascalFusion_Dark,     /* a demon of the dark classes, Vile God and after */
  kPascalFusion_RankUp,   /* an element raised the demon within its kind */
  kPascalFusion_RankDown,
  kPascalFusion_Slime,
  kPascalFusion_Unknown,  /* left to chance; ask PascalFusion_Outcomes */
  kPascalFusion_Item,     /* a sword */
  kPascalFusion_Broken,   /* the house offers it, but makes a demon that does not exist: better not */
} PascalFusionKind;

typedef struct PascalFusionResult {
  PascalFusionKind kind;
  int demon;        /* -1 for none, chance or a sword */
  int demon_class;  /* as the game will show it, and for a few demons not the one in its table; -1 for none */
  int item;         /* the new sword, else -1 */
  int level;        /* of the new demon, and so the level the hero needs; 0 if there is none */
  bool too_strong;  /* the hero's level is too low */
  bool twin;        /* one like it is in the stock already, and the house refuses */
  bool opposed;     /* it stands against the hero, who cannot summon it; the house asks once more */
  bool allowed;     /* the house will do it: neither of the refusals above, and room in the bag for a sword.
                     * With chance, false in PascalFusion_Screen if the house happens to refuse this time. */
  int alignment;    /* the way it moves the hero: -1 toward Law, 1 toward Chaos, by a tenth of a point */
} PascalFusionResult;

/* The part of the game's memory that decides a fusion. */
typedef struct PascalFusionState {
  uint8_t flags[32];
  int hero_level;
  int hero_alignment;
  int alignment_fraction;
  bool twins[256];  /* demons in the stock */
} PascalFusionState;

/* The state as it is now. Everywhere below, NULL for the state means this. */
void PascalFusion_ReadState(PascalFusionState *state);

/* Demons in the order they are chosen. Each returns whether the house takes them. */
bool PascalFusion_Two(const PascalFusionState *state, int a, int b, PascalFusionResult *out);
bool PascalFusion_Three(const PascalFusionState *state, int a, int b, int c, PascalFusionResult *out);
/* An item of the inventory and a demon. */
bool PascalFusion_Sword(int demon, int item, PascalFusionResult *out);

/* What swords can be made of: an item of the inventory and a demon. There are six. */
typedef struct PascalFusionSword {
  int item, demon, made; /* the demon may be PASCAL_FUSION_VASE */
} PascalFusionSword;
int PascalFusion_Swords(PascalFusionSword *out, int max);

/* What can come of a fusion left to chance, likeliest first. For a fusion that is certain, its one result.
 * Give c as -1 for two demons. Returns how many there are, at most max.
 * For a few pairs the shares fall short of 1000. The rest are draws that find no demon: the game then gives the
 * demon of an earlier draw, whatever it was, or hangs on the page of the result if the demon drawn is banned. */
typedef struct PascalFusionOutcome {
  int demon;
  int permille; /* rounded, at least 1 */
} PascalFusionOutcome;
int PascalFusion_Outcomes(const PascalFusionState *state, int a, int b, int c, PascalFusionOutcome *out, int max);

/* The new demon as the game will write it into the stock. */
typedef struct PascalFusionFigures {
  int level, hp, mp;
  int stats[6]; /* strength, intelligence, magic, vitality, speed, luck */
  int alignment;
  int power, accuracy, defense, evasion, magic_power, magic_effect;
  int skills[3];
} PascalFusionFigures;
bool PascalFusion_Figures(int demon, PascalFusionFigures *out);

/* What the player is doing in the fusion house right now. */
typedef enum PascalFusionStage {
  kPascalFusionStage_First, /* choosing the first demon, or the sword */
  kPascalFusionStage_Second,
  kPascalFusionStage_Third,
  kPascalFusionStage_Result,  /* the page of the new demon is open */
  kPascalFusionStage_Confirm, /* asked whether to go on, once or twice */
} PascalFusionStage;

typedef struct PascalFusionRow {
  int demon;  /* or the item, in the list of swords */
  int record; /* 4..15, or -1 for the dog, the vase and swords */
} PascalFusionRow;

typedef struct PascalFusionScreen {
  int demons;  /* 2 or 3 for that many demons, 1 for a demon and a sword */
  PascalFusionStage stage;
  PascalFusionRow picked[3]; /* with a sword, the sword comes first */
  int picked_count;
  PascalFusionRow rows[PASCAL_FUSION_STOCK]; /* the list on the screen, without those picked */
  int row_count;
  int cursor;   /* -1 while no list is open */
  bool waits;   /* for a choice; while the game still writes the list, the cursor is on its first row */
  bool complete; /* the row under the cursor would complete the fusion, or it is complete */
  PascalFusionResult result; /* if complete */
} PascalFusionScreen;

bool PascalFusion_Screen(PascalFusionScreen *out);
/* The house is on its way to one of these screens: choosing, or on to the result. */
bool PascalFusion_Opens(bool *choosing);
/* What another row of the list would make. */
bool PascalFusion_ScreenRow(const PascalFusionScreen *screen, int row, PascalFusionResult *out);

/* Everything the stock can make, one entry for each demon, by rising level. Fusions left to chance are left out.
 * Of several ways to the same demon this is the cheapest: two demons before three, then the lowest levels. */
typedef struct PascalFusionPlan {
  int records[3]; /* in the order to choose them, 4..15; -1 for the dog, and in the third place for a fusion of two */
  int demons[3];  /* -1 in the third place for a fusion of two */
  int ways;       /* how many fusions of the stock make this demon */
  PascalFusionResult result;
} PascalFusionPlan;
int PascalFusion_Plan(PascalFusionPlan *plans, int max);
/* Every way the stock has to one demon, cheapest first. */
int PascalFusion_Ways(int demon, PascalFusionPlan *plans, int max);

/* The pairs that make a demon, by rising sum of their levels. Pairs that only might are left out.
 * The first call, and the first after certain story events, works out all pairs and may cost a frame or two:
 * call it when a page opens. */
typedef struct PascalFusionPair {
  int a, b;
  bool ordered; /* only if a is chosen first */
  int levels;   /* the sum of the two */
} PascalFusionPair;
int PascalFusion_Recipes(int demon, PascalFusionPair *pairs, int max);

/* Replacement for an invalid Messian or Gaian draw. The roll uses two bytes of random state. */
int PascalFusion_Redraw(int a, int b, uint16_t roll, int *race, int *level);
