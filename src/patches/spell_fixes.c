#include "patches/spell_fixes.h"

#include <stdint.h>

#include "common_rtl.h"
#include "game/battle.h"
#include "game_rtl.h"
#include "mod_hook.h"
#include "mod_operand.h"
#include "patches/arm.h"
#include "patches/limits.h"

enum { kSabbatma = 0x3D, kSabbatmaon = 0x3E, kFirstRow = 0x1F /* of two tables for the spells of support */ };

enum {
  kBattleOn = 0x0400,   /* bit 6 */
  kActing = 0x0518, kTarget = 0x051A,
  kPicked = 0x0680, kSentAway = 0x0682,  /* records, in the list of whom to call */
  kParty = 0x0700,      /* six records in marching order, then FFFF */
  kUser = 0x0715,
  kFlags = 0x07C0, kFourthDemon = 0xF0, /* the computer takes four instead of three */
  kSkill = 0x0A52,      /* at work */
  kPlaces = 6, kFirstDemon = 0x0180, kDemonsEnd = 0x0600, kRecordSize = 0x60,
};
/* Fields of a record. */
enum {
  kState = 0x1000, kAilments = 0x1002, kAction = 0x1008, kAlignment = 0x101C, kActionId = 0x1058,
  kCalled = 0x105A, kPlace = 0x105C, kInsteadOf = 0x105E,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}

/* ---- Accuracy and evasion ---- */

static int s_hit_gap = -1;

/* $01:D03F, where weapons and spells meet: A holds how far the target's evasion is above the attacker's accuracy. The
 * next instruction adds 24, and the more there is, the likelier the attack misses. */
uint32 PascalHook_HitGap(CpuState *cpu, uint32 pc24) {
  enum { kUsual = 24 };
  (void)cpu, (void)pc24;
  s_hit_gap = (uint16)(kUsual + PascalBattle_StepGap(Word(kActing), Word(kTarget)));
  snes_mod_operand_set(0x01D040, (uint16)s_hit_gap);
  return 0;
}

/* ---- Steps up and down ---- */

/* Just after the game has compared the new step in A with the limit, as if there were no numbers below 0. With that a
 * lowered side can hardly raise itself again, and a raised one cannot be lowered. Carry decides what comes next. The
 * limits are the game's own, but for accuracy, which it would let go up to 8. Magic is left out: nothing lowers it. */
enum { kMostAttackStep = 8, kMostStep = 4 /* of defense and accuracy, and of all three downward */ };

/* $01:EE02 Rakukaja, $01:EE14 Sukukaja. */
uint32 PascalHook_StepUp(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  cpu->_flag_C = (int16_t)cpu->A > kMostStep;
  return 0;
}
/* $01:EDF0 Tarukaja. */
uint32 PascalHook_AttackUp(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  cpu->_flag_C = (int16_t)cpu->A > kMostAttackStep;
  return 0;
}
/* $01:ED9C Tarunda, $01:EDB8 Rakunda, $01:EDD4 Sukunda. */
uint32 PascalHook_StepDown(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  cpu->_flag_C = (int16_t)cpu->A >= -kMostStep;
  return 0;
}
/* $01:F450. The breath takes a step for everybody it reaches, so it stops sooner. */
uint32 PascalHook_BreathDown(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  cpu->_flag_C = (int16_t)cpu->A >= -kPascalMostBreathStep;
  return 0;
}

/* ---- Sabbatmaon ---- */

static bool InBattle(void) { return Word(kBattleOn) & 0x40; }
static bool IsDemon(int record) { return record >= kFirstDemon && record < kDemonsEnd && record % kRecordSize == 0; }
static bool Waits(int record) { return (Word(kState + record) & 0xC000) == 0x8000; } /* ours, and in the computer */

/* As the game's own list has it: not fallen or stone, and not on the side against the hero. */
static bool CanCome(int record) {
  enum { kNeutral = 0x70, kChaos = 0x91 };
  if (!IsDemon(record) || !Waits(record) || Word(kAilments + record) & 0xE000) return false;
  const int hero = Word(kAlignment), own = Word(kAlignment + record);
  return hero < kNeutral ? own < kChaos : hero < kChaos || own >= kNeutral;
}

/* The demon that a member of the party is about to call with Sabbatma in this round, or -1. */
static int Promised(int member) {
  if (!InBattle() || !(Word(kAction + member) & 4) || Word(kActionId + member) != kSabbatma) return -1;
  const int demon = Word(kCalled + member);
  return IsDemon(demon) && Waits(demon) ? demon : -1;
}

/* Whether another member has already queued Sabbatmaon for this round, leaving no further demon or slot unpromised. */
static bool OtherSabbatmaonQueued(int except) {
  if (!InBattle()) return false;
  for (int i = 0; i < kPlaces; i++) {
    const int member = Word(kParty + 2 * i);
    if (member & 0x8000) break;
    if (member == except || !(Word(kAction + member) & 4) || Word(kActionId + member) != kSabbatmaon) continue;
    const int demon = Word(kCalled + member);
    if (IsDemon(demon) && Waits(demon)) return true;
  }
  return false;
}

/* How many more can be with the party, those promised a place set aside. */
static int Room(void) {
  if (OtherSabbatmaonQueued(Word(kUser))) return 0;
  int members = 0, demons = 0, promised = 0;
  for (; members < kPlaces; members++) {
    const int record = Word(kParty + 2 * members);
    if (record & 0x8000) break;
    demons += record >= kFirstDemon;
    promised += Promised(record) >= 0;
  }
  int most = g_ram[kFlags + kFourthDemon / 8] >> kFourthDemon % 8 & 1 ? 4 : 3;
  if (most > PascalLimits_Demons()) most = PascalLimits_Demons();
  const int places = kPlaces - members, more = most - demons;
  return (places < more ? places : more) - promised;
}

/* The first in the computer that can come, or -1. */
static int NextDemon(void) {
  if (Room() <= 0) return -1;
  for (int record = kFirstDemon; record < kDemonsEnd; record += kRecordSize) {
    bool taken = !CanCome(record);
    for (int i = 0; i < kPlaces && !(Word(kParty + 2 * i) & 0x8000); i++)
      taken |= Promised(Word(kParty + 2 * i)) == record;
    if (!taken) return record;
  }
  return -1;
}

static bool Casts(int skill) { return Word(kActionId + Word(kUser)) == skill; }
static uint32 GoTo(uint32 pc24, uint32 target) { return (pc24 & 0xFF0000u) | target; }

/* Behind everybody else, so that the order of the party stays. */
static void Call(int demon) {
  const int user = Word(kUser);
  SetWord(kCalled + user, demon);
  SetWord(kPlace + user, kPlaces - 1);
  SetWord(kInsteadOf + user, 0);
}

/* $01:ACD5, a spell was picked from the list. Sabbatma asks whom to call, and the checks before that are needed here
 * too. */
uint32 PascalHook_SpellPicked(CpuState *cpu, uint32 pc24) {
  return cpu->A == kSabbatmaon ? GoTo(pc24, 0xACDA) : 0;
}

/* $01:9262, the party is full. Outside battle Sabbatma asks who should go instead. */
uint32 PascalHook_PartyFull(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  return Casts(kSabbatmaon) ? GoTo(pc24, 0x926A) : 0;
}

/* $01:9284, where Sabbatma would show the list. */
uint32 PascalHook_WhomToCall(CpuState *cpu, uint32 pc24) {
  if (Casts(kSabbatma) && OtherSabbatmaonQueued(Word(kUser))) return GoTo(pc24, 0x924B);
  if (!Casts(kSabbatmaon)) return 0;
  const int demon = NextDemon();
  if (demon < 0) return GoTo(pc24, 0x924B);
  SetWord(kPicked, demon);
  SetWord(kSentAway, 0);
  cpu->A = kPlaces - 1;
  return GoTo(pc24, 0x935F);
}

/* $01:E9EF, X is the spell's row in the table of what they do. That of Sabbatmaon only says that it failed; the one of
 * Sabbatma does what it needs. For Sabbatma the place or the demon may be gone since the round began, now that others
 * can call too. */
uint32 PascalHook_SpellRow(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  const int user = Word(kUser);
  if (Word(kSkill) == kSabbatmaon) {
    const int demon = NextDemon();
    if (demon < 0) return 0;
    Call(demon);
    cpu->X = (kSabbatma - kFirstRow) * 2;
  } else if (Word(kSkill) == kSabbatma) {
    /* Its own place is set aside in battle, and this is it. */
    const bool fits = Word(kInsteadOf + user) || Room() + (Promised(user) >= 0) > 0;
    if (!fits || !CanCome(Word(kCalled + user))) cpu->X = (kSabbatmaon - kFirstRow) * 2;
  }
  return 0;
}

/* $01:EA19, X is the row of the message for a spell that worked. Sabbatmaon has none; Sabbatma says who came. */
uint32 PascalHook_SpellMessage(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  if (cpu->X == (kSabbatmaon - kFirstRow) * 4) cpu->X = (kSabbatma - kFirstRow) * 4;
  return 0;
}

/* $01:EA31, the spell is over. If the last one came and there is room, it goes on with the next. */
uint32 PascalHook_SpellOver(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  if (Word(kSkill) != kSabbatmaon || !Casts(kSabbatmaon)) return 0;
  const int last = Word(kCalled + Word(kUser));
  return IsDemon(last) && !Waits(last) && NextDemon() >= 0 ? GoTo(pc24, 0xE9E6) : 0;
}

/* ---- */

void PascalSpells_Apply(bool fixed) {
  ARM(fixed, 0x01D03F, 0x01F450);
  ARM(fixed, 0x01EDF0, 0x01EE02, 0x01EE14, 0x01ED9C, 0x01EDB8, 0x01EDD4);
  ARM(fixed, 0x01ACD5, 0x019262, 0x019284, 0x01E9EF, 0x01EA19, 0x01EA31);
  s_hit_gap = -1;
  PascalArm_Operand(false, 0x01D040, 0); /* the hook sets it for every attack */
  PascalArm_Operand(fixed, 0x01AC12, kSabbatmaon + 1); /* demons' spells from here on are not listed */
}

void PascalSpells_Forget(void) {
  s_hit_gap = -1;
  PascalArm_Operand(false, 0x01D040, 0);
}

void PascalSpells_Rollback(PascalRollback *r) {
  int gap = s_hit_gap;
  PascalRollback_Move(r, &gap, sizeof(gap));
  if (r->in && r->ok) {
    s_hit_gap = gap;
    if (gap >= 0) snes_mod_operand_set(0x01D040, (uint16)gap);
    else snes_mod_operand_clear(0x01D040);
  }
}
