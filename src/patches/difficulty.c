#include "patches/difficulty.h"

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/battle.h"
#include "patches/demon_memory.h"
#include "game/difficulty.h"
#include "game/enemy_mind.h"
#include "mod_hook.h"
#include "patches/arm.h"

/* As in gameplay.c, everything here is worked out from the game's own memory, so that a loaded state or a rewound fight
 * goes on as it did before. And a hook may be called twice in a row, so each gives the same result again or leaves a
 * mark in a register that the game is about to load. */
enum {
  kActing = 0x0518, kTarget = 0x051A, kDeciding = 0x0502, kTurn = 0x0548,
  kOrder = 0x052C, kPlaces = 14,          /* records in the order of their turns, then FFFF */
  kTargets = 0x0552, kMostTargets = 8,    /* the ones to strike, in order, then FFFF */
  kDamage = 0x0562, kAilment = 0x05AA,
  kRecords = 0x1000, kEnemies = 0x600, kEnemiesEnd = 0x900, kRecordSize = 0x60,
};
/* Fields of a record. The game does not use two of them for demons, and here they are for enemies: kGuard, turns for
 * which a boss cannot be held again, and kLast, what it did in its last turn (skill + 1, 0 for the plain blow). */
enum {
  kState = 0x00, kAilments = 0x02, kId = 0x04, kAction = 0x08, kLevel = 0x0A, kHp = 0x2E, kMaxHp = 0x30,
  kGuard = 0x50, kLast = 0x52, kActionId = 0x58, kAlly = 0x5A,
};
enum { kFirstBoss = 0x100, kDone = 0x5AA5, kNone = 0xFFFF };
enum {
  kFallen = 0xC000,
  kPlainOnly = 0x0604, /* sealed, a frog or a fly: the game leaves nothing but the plain blow */
  kCharmed = 0x0080,
  kHolds = 0x00F8,     /* shock, freeze, bind, sleep, charm */
  kNoTurn = 0xF078,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}
static int Field(int record, int field) { return Word(kRecords + record + field); }
static void SetField(int record, int field, int value) { SetWord(kRecords + record + field, value); }
static bool IsEnemy(int record) { return record >= kEnemies && record < kEnemiesEnd && record % kRecordSize == 0; }
static bool IsBoss(int record) {
  return IsEnemy(record) && Field(record, kId) >= kFirstBoss && Field(record, kId) != kNone;
}

/* 0 to 65535, another number for every use. */
static int Luck(int use) {
  enum { kRandom = 0x0ED5, kFrameCounter = 0x0451 };
  uint32_t h = 2166136261u ^ (uint32_t)use * 0x9E3779B1u;
  for (int i = 0; i < 5; i++) h = (h ^ g_ram[kRandom + i]) * 16777619u;
  h = (h ^ g_ram[kFrameCounter]) * 16777619u;
  return (int)((h ^ h >> 15) * 0x85EBCA6Bu >> 16);
}
static bool Chance(int percent, int use) { return Luck(use) * 100 < percent * 65536; }

enum { kUse_Think = 1, kUse_Choose, kUse_AimThink, kUse_Aim }; /* times 0x1000, plus the record */

/* ---- What an enemy does ---- */

static bool Decide(int enemy, PascalDecision *out) {
  const bool boss = IsBoss(enemy);
  if (Field(enemy, kAilments) & (kPlainOnly | kFallen) ||
      !Chance(PascalDifficulty_Cunning(Field(enemy, kLevel), boss), kUse_Think * 0x1000 + enemy)) return false;
  const int extra = boss ? PascalDifficulty_BossMove(Field(enemy, kId) - kFirstBoss) : -1;
  const int last = Field(enemy, kLast) == kNone ? -2 : Field(enemy, kLast) - 1;
  return PascalMind_Decide(enemy, extra, last, Luck(kUse_Choose * 0x1000 + enemy + g_ram[kTurn]), out);
}

static void Prepare(int enemy, const PascalDecision *d) {
  if (d->skill >= 0) SetField(enemy, kActionId, d->skill);
  if (d->ally >= 0) SetField(enemy, kAlly, d->ally);
}

/* $01:C14A, about to store what the enemy in X does this round, which is in A. */
uint32 PascalHook_EnemyDecides(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  PascalDecision d;
  if (!IsEnemy(cpu->X) || !Decide(cpu->X, &d)) return 0;
  Prepare(cpu->X, &d);
  cpu->A = (uint16)d.action;
  return 0;
}

/* $01:CB5E, when the targets of whoever acts have been drawn. An enemy that thinks strikes where it does most. */
uint32 PascalHook_EnemyAims(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  const int enemy = Word(kActing);
  if (!IsEnemy(enemy) || Field(enemy, kAilments) & kCharmed ||
      !Chance(PascalDifficulty_Cunning(Field(enemy, kLevel), IsBoss(enemy)), kUse_AimThink * 0x1000 + enemy)) return 0;
  int targets[kMostTargets], count = 0;
  for (; count < kMostTargets && Word(kTargets + 2 * count) < kEnemies; count++)
    targets[count] = Word(kTargets + 2 * count);
  if (count < 2) return 0;
  /* From the same start each time, whatever order they are in now. */
  for (int i = 1; i < count; i++)
    for (int j = i; j > 0 && targets[j - 1] > targets[j]; j--) {
      const int t = targets[j];
      targets[j] = targets[j - 1], targets[j - 1] = t;
    }
  PascalMind_Aim(enemy, Field(enemy, kAction) & 0xFF, Field(enemy, kActionId) & 0xFF,
                 Luck(kUse_Aim * 0x1000 + enemy), targets, count);
  for (int i = 0; i < count; i++) SetWord(kTargets + 2 * i, targets[i]);
  return 0;
}

/* ---- Bosses ---- */

/* $01:E0B9, a new enemy in Y. */
uint32 PascalHook_EnemyComes(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  if (IsEnemy(cpu->Y)) SetField(cpu->Y, kGuard, 0), SetField(cpu->Y, kLast, kNone);
  return 0;
}

/* $01:C48B, when the order of the round is complete: a boss in trouble gets a second turn at its end. */
uint32 PascalHook_RoundOrder(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  /* The hook is also there for Press Turn, on any difficulty. */
  const bool hard = g_pascal_config.difficulty > kPascalDifficulty_Normal;
  for (int enemy = kEnemies; hard && enemy < kEnemiesEnd; enemy += kRecordSize) {
    if (!IsBoss(enemy) || !(Field(enemy, kState) & 0x8000) || Field(enemy, kAilments) & kFallen ||
        !PascalDifficulty_BossActsTwice(Field(enemy, kLevel), Field(enemy, kHp), Field(enemy, kMaxHp))) continue;
    int turns = 0, free = -1;
    for (int i = 0; i < kPlaces; i++) {
      const int who = Word(kOrder + 2 * i);
      turns += who == enemy;
      if (who == kNone && free < 0) free = i;
    }
    if (turns == 1 && free >= 0) SetWord(kOrder + 2 * free, enemy);
  }
  /* After the bosses, so that a second turn is a second icon for the enemy's side. */
  if (PascalPress_Active()) PascalPress_RoundStart();
  return 0;
}

/* A boss can be held for one turn, but then not for the next ones. The original's can be shocked, frozen or bound again
 * and again without ever acting. */
static void ShakeOff(int boss) {
  const int guard = Field(boss, kGuard), ailments = Field(boss, kAilments);
  if (guard > 0) {
    SetField(boss, kGuard, guard - 1);
    SetField(boss, kAilments, ailments & ~kHolds);
  } else if (ailments & kHolds) {
    SetField(boss, kGuard, PascalDifficulty_BossGuard());
  }
}

/* $01:C0DB, about to load the ailments of the enemy in X and to plan its round. One that is frozen, bound or asleep now
 * gets no turn at all, so for a boss that counts as the turn it loses. */
uint32 PascalHook_EnemyPlans(CpuState *cpu, uint32 pc24) {
  enum { kNoPlan = 0x0070 };
  (void)pc24;
  const int who = cpu->X;
  if (cpu->A == kDone || !IsBoss(who)) return 0;
  cpu->A = kDone;
  if (!(Field(who, kAilments) & kNoPlan)) return 0;
  if (Field(who, kGuard) > 0) SetField(who, kAilments, Field(who, kAilments) & ~kHolds);
  else SetField(who, kGuard, PascalDifficulty_BossGuard());
  return 0;
}

/* $01:CAB0, at the start of a turn, about to load the ailments of the fighter in X. */
uint32 PascalHook_TurnStarts(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  const int who = cpu->X;
  if (PascalPress_Active()) {
    const uint32 wait = PascalPress_TurnStart(cpu, who);
    if (wait) return wait;
  }
  if (g_pascal_config.difficulty <= kPascalDifficulty_Normal || cpu->A == kDone || !IsEnemy(who)) return 0;
  cpu->A = kDone;
  if (IsBoss(who)) ShakeOff(who);
  if (Field(who, kAilments) & kNoTurn) return 0;
  /* Nothing is planned for a second turn, nor by a boss that was held when the round began. */
  if (IsBoss(who) && !(Field(who, kAction) & 0xFF)) {
    PascalDecision d;
    if (!Decide(who, &d)) d = (PascalDecision){1, -1, -1};
    Prepare(who, &d);
    SetField(who, kAction, (Field(who, kAction) & 0xFF00) | d.action);
  }
  SetField(who, kLast, (Field(who, kAction) & 0xFF) == 1 ? 0 : (Field(who, kActionId) & 0xFF) + 1);
  return 0;
}

/* ---- Damage and pay ---- */

/* $01:D17D, about to load the damage of a blow, when everything else about it is settled. What kills outright takes all
 * health, however much there is. */
uint32 PascalHook_Damage(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  if (cpu->A == kDone) return 0;
  cpu->A = kDone;
  if (!(Word(kAilment) & kFallen))
    SetWord(kDamage, PascalDifficulty_Damage(Word(kActing), Word(kTarget), Word(kDamage)));
  return 0;
}

static int Scaled(int amount, int percent) {
  const int scaled = (amount * percent + 50) / 100;
  return scaled > 0xFFFF ? 0xFFFF : scaled;
}

/* $01:D509, with somebody's experience for one enemy in A, and $01:D526, with the money for it. X is free in both. */
uint32 PascalHook_Experience(CpuState *cpu, uint32 pc24) {
  enum { kLearner = 0x0715 };
  (void)pc24;
  if (cpu->X == kDone) return 0;
  cpu->X = kDone;
  const int level = 0x1000 + (g_ram[kLearner] | g_ram[kLearner + 1] << 8) + kLevel;
  const bool full = g_pascal_config.level_cap && g_ram[level] >= PascalDifficulty_LevelCap();
  cpu->A = full ? 0 : (uint16)Scaled(cpu->A, g_pascal_config.experience);
  return 0;
}
uint32 PascalHook_Pay(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  if (cpu->X == kDone) return 0;
  cpu->X = kDone;
  cpu->A = (uint16)Scaled(cpu->A, g_pascal_config.money);
  return 0;
}

void PascalDifficulty_Apply(void) {
  const PascalRuntimeConfig *c = &g_pascal_config;
  ARM(c->difficulty != kPascalDifficulty_Normal || c->damage_taken != 100 || c->damage_dealt != 100, 0x01D17D);
  const bool hard = c->difficulty > kPascalDifficulty_Normal, press = c->press_turn || PascalPress_Active();
  ARM(hard, 0x01C0DB, 0x01C14A, 0x01CB5E, 0x01E0B9);
  ARM(hard || press, 0x01C48B, 0x01CAB0);
  ARM(press, 0x01D078, 0x01BD10, 0x01BD13, 0x01BD2E, 0x01BBFD, 0x01BDD9);
  ARM(c->experience != 100 || c->level_cap, 0x01D509);
  ARM(c->money != 100, 0x01D526);
}
