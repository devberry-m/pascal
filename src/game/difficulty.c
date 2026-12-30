#include "game/difficulty.h"

#include "common_rtl.h"
#include "config/runtime_config.h"

enum { kRecords = 0x1000, kId = 0x04, kLevel = 0x0A, kMaxHp = 0x30, kEnemies = 0x600, kFirstBoss = 0x100 };
enum { kEndless = 5000 };

/* Percent for enemies of level 1, kMiddle and kHighest, and in between in proportion. */
typedef struct Curve { int low, middle, high; } Curve;
enum { kMiddle = 45, kHighest = 90 };

typedef struct Rules {
  Curve taken, dealt;           /* ordinary enemies */
  Curve boss_taken, boss_dealt;
  int guard;                    /* turns for which a boss cannot be held again */
  Curve second_turn;            /* percent of its health below which a boss gets one */
  Curve cunning;                /* percent of its turns in which an enemy thinks */
  int boss_cunning;
} Rules;

/* Found with many thousands of simulated fights between parties and enemies of the same level. */
static const Rules kRules[kPascalDifficultyCount] = {
  [kPascalDifficulty_Easy] = {
    .taken = {65, 65, 65}, .dealt = {130, 130, 130}, .boss_taken = {65, 65, 65}, .boss_dealt = {130, 130, 130},
  },
  [kPascalDifficulty_Normal] = {
    .taken = {100, 100, 100}, .dealt = {100, 100, 100}, .boss_taken = {100, 100, 100}, .boss_dealt = {100, 100, 100},
  },
  [kPascalDifficulty_Hard] = {
    .taken = {115, 125, 130}, .dealt = {95, 90, 85}, .boss_taken = {115, 125, 175}, .boss_dealt = {95, 90, 72},
    .guard = 1, .cunning = {10, 30, 30}, .boss_cunning = 100,
  },
  [kPascalDifficulty_Merciless] = {
    .taken = {125, 135, 140}, .dealt = {90, 85, 80}, .boss_taken = {125, 130, 200}, .boss_dealt = {90, 88, 68},
    .guard = 2, .second_turn = {15, 20, 40}, .cunning = {15, 40, 40}, .boss_cunning = 100,
  },
};

static const Rules *Now(void) {
  const int chosen = g_pascal_config.difficulty;
  return &kRules[chosen < 0 || chosen >= kPascalDifficultyCount ? kPascalDifficulty_Normal : chosen];
}

static int At(Curve c, int level) {
  if (level < 1) level = 1;
  if (level > kHighest) level = kHighest;
  return level < kMiddle ? c.low + (c.middle - c.low) * (level - 1) / (kMiddle - 1)
                         : c.middle + (c.high - c.middle) * (level - kMiddle) / (kHighest - kMiddle);
}

int PascalDifficulty_TakenPercent(int level, bool boss) { return At(boss ? Now()->boss_taken : Now()->taken, level); }
int PascalDifficulty_DealtPercent(int level, bool boss) { return At(boss ? Now()->boss_dealt : Now()->dealt, level); }

enum { kBosses = 0x26 };
/* Bosses of the same level are far from equally strong, so each has a figure of its own on top of that for its level:
 * how much harder it hits on Hard and on Merciless, in percent. */
static const signed char kOwn[kBosses][2] = {
  [0x01] = {30, 50} /* Ama-no-Sakugami */, [0x02] = {-10, -10} /* Douman */,      [0x03] = {30, 50} /* Gotou */,
  [0x04] = {-15, -15} /* Thor */,        [0x07] = {30, 50} /* Take-Minakata */, [0x08] = {-15, -15} /* Arachne */,
  [0x0A] = {-20, -15} /* Nebiros */,     [0x0B] = {-10, -10} /* Security System */, [0x0C] = {30, 50} /* Kafziel */,
  [0x0D] = {5, 30} /* Haniel */,         [0x0F] = {30, 50} /* Nio */,           [0x10] = {30, 30} /* Ladon */,
  [0x11] = {-5, -10} /* Echidna */,      [0x12] = {20, 15} /* Vishnu */,        [0x13] = {5, 50} /* Ravana */,
  [0x14] = {20, 15} /* Indrajit */,      [0x16] = {25, 40} /* Uriel */,         [0x17] = {-35, -35} /* Raphael */,
  [0x18] = {10, 5} /* Arioch */,         [0x19] = {5, 0} /* Astaroth */,        [0x1A] = {0, -5} /* Surt */,
  [0x1B] = {15, 25} /* Law Hero */,      [0x1C] = {15, 10} /* Chaos Hero */,    [0x1D] = {-35, -35} /* Lilith */,
  [0x1E] = {-15, -20} /* Beelzebub */,   [0x23] = {0, 25} /* David */,          [0x24] = {0, 25} /* Pale Rider */,
};

static int WithOwn(int percent, int boss) {
  if (boss < 0 || boss >= kBosses || g_pascal_config.difficulty <= kPascalDifficulty_Normal) return percent;
  return percent * (100 + kOwn[boss][g_pascal_config.difficulty == kPascalDifficulty_Merciless]) / 100;
}

static int Field(int record, int field) {
  const int at = kRecords + record + field;
  return g_ram[at] | g_ram[at + 1] << 8;
}

/* What the difficulty makes of a blow that this foe gives or takes. */
static int Percent(int foe, bool gives) {
  const int level = Field(foe, kLevel);
  bool boss = Field(foe, kId) >= kFirstBoss;
  if (boss && Field(foe, kMaxHp) >= kEndless) { /* the last ones have ten thousand, which is hard enough */
    if (!gives && g_pascal_config.difficulty >= kPascalDifficulty_Normal) return 100;
    boss = false;
  }
  if (!gives) return PascalDifficulty_DealtPercent(level, boss);
  const int percent = PascalDifficulty_TakenPercent(level, boss);
  return boss ? WithOwn(percent, Field(foe, kId) - kFirstBoss) : percent;
}

int PascalDifficulty_Damage(int attacker, int target, int damage) {
  enum { kMost = 0x7FFF, kWhole = 100 * 100 };
  const bool enemy = attacker >= kEnemies;
  if (damage <= 0 || enemy == (target >= kEnemies)) return damage;
  const int slider = enemy ? g_pascal_config.damage_taken : g_pascal_config.damage_dealt;
  const int percent = Percent(enemy ? attacker : target, enemy) * slider;
  if (percent == kWhole) return damage;
  const int64_t scaled = ((int64_t)damage * percent + kWhole / 2) / kWhole;
  return scaled < 1 ? 1 : scaled > kMost ? kMost : (int)scaled;
}

int PascalDifficulty_BossGuard(void) { return Now()->guard; }

bool PascalDifficulty_BossActsTwice(int level, int hp, int max_hp) {
  return hp > 0 && hp * 100 < max_hp * At(Now()->second_turn, level);
}

int PascalDifficulty_Cunning(int level, bool boss) { return boss ? Now()->boss_cunning : At(Now()->cunning, level); }

int PascalDifficulty_LevelCap(void) {
  enum { kFlags = 0x07C0, kNoLimit = 99 };
  /* What has happened, and how far one can go from there. All that hold count, for the story has more than one end. */
  static const struct { unsigned char flag, level; } kSteps[] = {
    {0x1C /* the first Terminal */, 30}, {0x2F /* the war */, 33}, {0x47 /* Ozawa */, 46}, {0x54 /* Arachne */, 50},
    {0x57 /* Roppongi is open */, 75}, {0x9E /* the flood */, 88},
    {0xA9, kNoLimit}, {0xAA, kNoLimit}, {0xAB, kNoLimit}, /* the heart of the Cathedral, on each side */
  };
  int limit = 17;
  for (unsigned i = 0; i < sizeof(kSteps) / sizeof(*kSteps); i++)
    if (g_ram[kFlags + kSteps[i].flag / 8] >> kSteps[i].flag % 8 & 1 && kSteps[i].level > limit)
      limit = kSteps[i].level;
  return limit;
}

/* By the game's numbers for bosses and skills: see boss.XX and skill.XX in translations/en/names.txt. Each fits who the
 * boss is, and is good enough beside its own three to be chosen: an ailment where there was only damage, a blow at
 * everybody where there was none. */
int PascalDifficulty_BossMove(int boss) {
  enum { kMoves = 0x26 };
  static const unsigned char kMove[kMoves] = {
    [0x00] = 0x00 /* Agi */,           [0x01] = 0x0C /* Zan */,          [0x02] = 0x06 /* Mabufu */,
    [0x03] = 0x65 /* Rampage */,       [0x04] = 0x67 /* Deathblow */,    [0x05] = 0x26 /* Makakaja */,
    [0x06] = 0x65 /* Rampage */,       [0x07] = 0x07 /* Mabufula */,     [0x08] = 0x1A /* Shibaboo */,
    [0x09] = 0x10 /* Tentarafoo */,    [0x0A] = 0x42 /* Road to Death */, [0x0B] = 0x62 /* 99 Needles */,
    [0x0C] = 0x0B /* Mazionga */,      [0x0D] = 0x11 /* Rimudora */,     [0x0E] = 0x18 /* Mudoon */,
    [0x0F] = 0x49 /* Panic Voice */,   [0x10] = 0x4F /* Ice Breath */,   [0x11] = 0x5E /* Stun Claw */,
    [0x12] = 0x11 /* Rimudora */,      [0x13] = 0x65 /* Rampage */,      [0x14] = 0x62 /* 99 Needles */,
    [0x15] = 0x07 /* Mabufula */,      [0x16] = 0x03 /* Maragion */,     [0x17] = 0x11 /* Rimudora */,
    [0x18] = 0x65 /* Rampage */,       [0x19] = 0x11 /* Rimudora */,     [0x1A] = 0x65 /* Rampage */,
    [0x1B] = 0x12 /* Megido */,        [0x1C] = 0x67 /* Deathblow */,    [0x1D] = 0x45 /* Sexy Dance */,
    [0x1E] = 0x13 /* Megidolaon */,    [0x1F] = 0x11 /* Rimudora */,     [0x20] = 0x65 /* Rampage */,
    [0x21] = 0x5E /* Stun Claw */,     [0x22] = 0x06 /* Mabufu */,       [0x23] = 0x10 /* Tentarafoo */,
    [0x24] = 0x65 /* Rampage */,       [0x25] = 0x48 /* Lullaby */,
  };
  return g_pascal_config.difficulty == kPascalDifficulty_Merciless && boss >= 0 && boss < kMoves ? kMove[boss] : -1;
}
