#include "game/battle.h"

#include <stddef.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/difficulty.h"

enum {
  kPersons = 0x180, kEnemies = 0x600, kSecondGroup = 0x780, kRecordsEnd = 0x900, kRecordSize = 0x60,
  kGroupPlaces = 4, /* of each group when there are two */
  kNothing = 0xFFFF,
};

/* WRAM offsets from $7E0000. */
enum {
  kBattleOn = 0x0400,       /* bit 6 */
  kCommanded = 0x0500,      /* place in the party, times 2 */
  kGroupDemon = 0x050A, kGroupStarted = 0x050E, kGroupLeft = 0x0512,
  kActing = 0x0518,
  kTwoGroups = 0x0524,      /* 0 for one group */
  kSurprise = 0x0528,       /* bit 15, and bit 14 too when it was theirs */
  kBattleFlags = 0x052A,
  kAimedGroup = 0x0564,     /* 0 or 1 under its cursor, 0 or 2 in the fight */
  kNoTalk = 0x057A,
  kPentagram = 0x057C,      /* sends one spell back */
  kAttackSteps = 0x058A, kDefenseSteps = 0x058E, kAccuracySteps = 0x0592, kMagicSteps = 0x0596, /* ours, theirs */
  kTrickWard = 0x059A, kMagicMirror = 0x059E, kBlowMirror = 0x05A2, kFireWard = 0x05AC, kIceWard = 0x05B0,
  kListPage = 0x0688, kList = 0x06A0,
  kMessage = 0x0A22,        /* the line of text shown */
  kParty = 0x0700,          /* records in marching order */
  kProgress = 0x07C0,
  kListColumn = 0x09F2, kListRow = 0x09F3, kListKind = 0x09F4,
  kMenuCursor = 0x0E9A, kMenuLast = 0x0EA8,
  kRecords = 0x1000,
  kTaskBanks = 0x1900, kTaskAddresses = 0x190C, kTasks = 3,
  kKnownDemons = 0x3500, kKnownSize = 0x100,
};
enum { kRoundOn = 0x0800 };                      /* kBattleFlags */
enum { kAnalyzer = 1 };                          /* kProgress */

/* A fighter's record. */
enum {
  kState = 0x00, kAilments = 0x02, kId = 0x04, kAction = 0x08, kLevel = 0x0A, kIntelligence = 0x12, kSpeed = 0x18,
  kLuck = 0x1A,
  kSwordPower = 0x1E, kSwordAim = 0x20, kGunPower = 0x22, kGunAim = 0x24, kDefense = 0x26, kEvasion = 0x28,
  kMagicPower = 0x2A, kMagicAim = 0x2C, kHp = 0x2E, kMaxHp = 0x30, kMp = 0x32, kMaxMp = 0x34, kTakes = 0x38,
  kPlainBlows = 0x3A, kSkillList = 0x3E, kSword = 0x42, kBullets = 0x46, kGun = 0x44, kArmor = 0x48,
  kActionId = 0x58,
};
enum { kFallen = 0xC000, kHelpless = 0x3070 }; /* kAilments: down or dead; and all who cannot dodge */
enum { kActPlain = 1, kActGun = 2, kActMagic = 4, kActItem = 8, kActDefend = 0x10 }; /* a demon's skill is kActGun */

/* What a task waits for. */
enum { kWait_Menu = 0x00902F, kWait_List = 0x02C90C, kWait_Group = 0x01C067 };
enum { kListOfThings = 0x8D, kListOfPeople = 0x8B, kListOfComp = 0x0B };

/* ROM. */
enum {
  kEquipment = 0x07ACC5, kEquipmentSize = 12, kEquipmentCount = 0xB0,
  kEquipHits = 3, kEquipAilment = 8, kEquipKind = 11,
  kUses = 0x07B505, kUseSize = 4,
  kSkills = 0x07B645, kSkillSize = 6, kSkillCount = 0x80,
  kDemons = 0x07CBFA, kDemonSize = 24, kDemonTakes = 13, kDemonCount = 0x100 + PASCAL_BOSSES,
  kBlowChances = 0x07CB0F, kMostBlows = 9,
  kSkillKinds = 0x01DAFE,
  kTakesTable = 0x01DB7E, kTakesSize = 8, kArmorTakes = 0x24,
  kStepTable = 0x01DDC8, kMagicStepTable = 0x01F663, kLeastStep = -4, kMostStep = 10,
};
enum { kWholeGroup = 15, kAlwaysHits = 0x80 }; /* how many blows */

/* Skills. */
enum {
  kFirstChance = 0x15, kLastChance = 0x1E, kFirstTrick = 0x40, kLastTrickChance = 0x48, /* only cause ailments */
  kFirstKiss = 0x4B, kLastKiss = 0x4D, kIceBreath = 0x4F, kFogBreath = 0x51, kFirstStrike = 0x57, kSkillsEnd = 0x6A,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static int Step(int at) { return (int16_t)Word(at); }
static int Field(int record, int field) { return Word(kRecords + record + field); }
static bool IsRecord(int record) { return record >= 0 && record < kRecordsEnd && record % kRecordSize == 0; }
static bool IsPresent(int record) { return IsRecord(record) && Field(record, kState) & 0x8000; }
static bool IsAlive(int record) { return IsPresent(record) && !(Field(record, kAilments) & kFallen); }
static int SideOf(int record) { return record >= kEnemies ? 2 : 0; }

static int EquipmentByte(int item, int at) { return RomPtr(kEquipment)[item * kEquipmentSize + at]; }
static bool IsSword(int item) { return item >= 0 && item < 0x40; }
static bool IsGun(int item) { return item >= 0x40 && item < 0x50; }
static bool IsBullets(int item) { return item >= 0x50 && item < 0x60; }
static bool NeedsNoBullets(int gun) { return gun == 0x4E || gun == 0x4F; }
static int SkillByte(int skill, int at) { return RomPtr(kSkills)[skill * kSkillSize + at]; }
static bool IsSkill(int skill) { return skill >= 0 && skill < kSkillsEnd; }

/* The spell an item casts, or -1. */
static int ItemSkill(int item) {
  if (item < kEquipmentCount || item > 0xFF) return -1;
  const int skill = RomPtr(kUses)[(item - kEquipmentCount) * kUseSize + 2];
  return IsSkill(skill) ? skill : -1;
}

/* Skills that go against the other side. */
static bool OnlyAils(int skill) {
  return (skill >= kFirstChance && skill <= kLastChance) || (skill >= kFirstTrick && skill <= kLastTrickChance);
}
static bool IsKiss(int skill) { return skill >= kFirstKiss && skill <= kLastKiss; }
static bool IsAttack(int skill) { return IsSkill(skill) && (OnlyAils(skill) || SkillByte(skill, 1)); }

static PascalAilment AilmentOf(int bits) {
  for (int i = 15; i >= 0; i--)
    if (bits >> i & 1) return (PascalAilment)(i + 1);
  return kPascalAilment_None;
}

/* ---- How somebody takes a kind of attack ---- */

/* The game's code for it: eighths up to 8, then half steps up to 12, then the ones that turn it around. */
enum { kTakesNothing = 0, kTakesAll = 8, kRepelsHalf = 13, kRepels = 14, kDrains = 15 };

/* Some bosses have rows past the end of the table. The game reads whatever is there, and so must this. */
static int TakesCode(int row, int kind) {
  if (row < 0 || row > 0xFF || kind < 0 || kind > 15) return kTakesAll;
  const int pair = RomPtr(kTakesTable)[row * kTakesSize + kind / 2];
  return kind & 1 ? pair & 15 : pair >> 4;
}

static int EighthsOf(int code) { return code <= kTakesAll ? code : 4 * code - 24; }

static PascalAffinity AffinityOf(int code) {
  if (code == kDrains) return (PascalAffinity){kPascalAffinity_Drain, 100};
  if (code >= kRepelsHalf) return (PascalAffinity){kPascalAffinity_Repel, code == kRepels ? 100 : 50};
  const int percent = EighthsOf(code) * 100 / 8;
  return (PascalAffinity){percent > 100    ? kPascalAffinity_Weak
                          : percent == 100 ? kPascalAffinity_Normal
                          : percent > 0    ? kPascalAffinity_Resist
                                           : kPascalAffinity_Null, percent};
}

static int CodeOfRecord(int record, int kind) {
  if (record >= kPersons) return TakesCode(Field(record, kTakes) & 0xFF, kind);
  /* The best piece of armor counts; one that turns the attack around ends the search. */
  int best = kNothing;
  for (int i = 0; i < 4; i++) {
    const int item = Field(record, kArmor + 2 * i);
    if (item >= kEquipmentCount) continue;
    const int code = TakesCode(kArmorTakes + EquipmentByte(item, kEquipHits), kind);
    if (code >= kRepelsHalf) return code;
    if (code < best) best = code;
  }
  return best == kNothing ? kTakesAll : best;
}

static const PascalAffinity kUnknownAffinity = {kPascalAffinity_Unknown, 0};

PascalAffinity PascalBattle_KindAffinity(int demon, bool boss, PascalKind kind) {
  if (demon < 0 || demon >= (boss ? PASCAL_BOSSES : 0x100) || (int)kind < 0 || kind >= kPascalKind_Count)
    return kUnknownAffinity;
  const int row = RomPtr(kDemons)[(demon + (boss ? 0x100 : 0)) * kDemonSize + kDemonTakes];
  return AffinityOf(TakesCode(row, (int)kind));
}

PascalAffinity PascalBattle_Affinity(int demon, bool boss, int skill) {
  if (!IsAttack(skill) || IsKiss(skill)) return kUnknownAffinity;
  return PascalBattle_KindAffinity(demon, boss, (PascalKind)(RomPtr(kSkillKinds)[skill] & 15));
}

PascalAffinity PascalBattle_WeaponAffinity(int demon, bool boss, int item) {
  if (!IsSword(item) && !IsBullets(item)) return kUnknownAffinity;
  return PascalBattle_KindAffinity(demon, boss, (PascalKind)(EquipmentByte(item, kEquipKind) & 15));
}

PascalAffinity PascalBattle_PlainAffinity(int demon, bool boss) {
  return PascalBattle_KindAffinity(demon, boss, kPascalKind_Sword);
}

PascalAffinity PascalBattle_OwnAffinity(int record, PascalKind kind) {
  if (!IsRecord(record) || (int)kind < 0 || kind >= kPascalKind_Count) return kUnknownAffinity;
  return AffinityOf(CodeOfRecord(record, (int)kind));
}

/* ---- One blow. The arithmetic follows the game's, with its 16 bits and its rounding. ---- */

static uint32_t Multiply(int a, int b) { return (uint32_t)((int16_t)a * (int8_t)b) & 0xFFFFFF; }

static int Scaled(int value, int step, uint32_t table) {
  if (step < kLeastStep) step = kLeastStep;
  if (step > kMostStep) step = kMostStep;
  return (int)(Multiply(value, RomPtr(table)[step - kLeastStep]) >> 3);
}
static int Stepped(int value, int step, uint32_t table) {
  return Scaled(value, step, table) & 0xFFFF;
}
static int StepPercent(int step, uint32_t table) { return Stepped(800, step, table) / 8; }

/* a / b to the nearest, less one, as every damage formula ends. */
static int Quotient(int a, int b) {
  if (!b) return 0;
  const int q = a / b + (a % b * 2 >= b) - 1;
  return q < 0 || q >= 0x8000 ? 0 : q;
}

static int PhysicalForce(int attacker, bool sword) {
  const int power = Field(attacker, sword ? kSwordPower : kGunPower);
  const int force = (int)(Multiply(power, power / 4 + (power >> 1 & 1) + 4) & 0xFFFF);
  return Scaled(force, Step(kAttackSteps + SideOf(attacker)), kStepTable);
}

/* Defense reuses the multiplication scratch words. Reconstruct the lost bits from the attacker's record. */
int PascalBattle_ForceHigh(int attacker) {
  return PhysicalForce(attacker, attacker < kPersons && (Field(attacker, kAction) & kActPlain)) >> 16;
}

static int Strike(int attacker, int target, bool sword) {
  const int force = PhysicalForce(attacker, sword);
  const int defense = Stepped(Field(target, kDefense), Step(kDefenseSteps + SideOf(target)), kStepTable);
  if (!g_pascal_config.bug_fixes) return Quotient(force & 0xFFFF, defense);
  if (defense && force >= 0x7FFF * defense) return 0x7FFE;
  return Quotient(force, defense);
}

static int Spell(int attacker, int target, int power) {
  const int force = Stepped(power, Step(kMagicSteps + SideOf(attacker)), kMagicStepTable);
  const int defense = Field(target, kDefense);
  return Quotient((int)(Multiply(force, Field(attacker, kMagicPower)) & 0xFFFF),
                  (defense / 8 + (defense >> 2 & 1) + Field(target, kMagicPower)) & 0xFFFF);
}

typedef struct Move {
  PascalAttack attack;
  int skill;          /* or -1 */
  int kind;
  int action;         /* the game's flag for it: some wards look at that */
  int blows;          /* row of the table of chances, kWholeGroup or kAlwaysHits */
} Move;

typedef struct Blow {
  PascalFate fate;
  bool warded;
  int code;           /* how the target takes it */
  int hit;            /* chance in 256 */
  int damage;         /* 0 means none or `graze`, evenly, unless there is an ailment too */
  int graze;          /* what a 1-point graze roll scales to under difficulty */
  int ailment;        /* bits */
  int ailment_chance; /* in 256 */
  bool ails_only;     /* no damage at all */
  bool dims;          /* only takes accuracy */
  bool grazes;        /* but `graze` with the ailment, as the target defends */
} Blow;

static bool ReadMove(int attacker, PascalAttack attack, int id, Move *out) {
  const bool person = attacker < kPersons;
  *out = (Move){attack, -1, kPascalKind_Sword, kActPlain, 0};
  switch (attack) {
    case kPascalAttack_Plain: {
      if (!person) {
        out->blows = Field(attacker, kPlainBlows) & 15;
        return true;
      }
      const int sword = Field(attacker, kSword);
      if (!IsSword(sword)) return false;
      out->kind = EquipmentByte(sword, kEquipKind) & 15;
      out->blows = EquipmentByte(sword, kEquipHits) & 15;
      return true;
    }
    case kPascalAttack_Gun: {
      const int gun = Field(attacker, kGun), bullets = Field(attacker, kBullets);
      if (!person || !IsGun(gun) || !(IsBullets(bullets) || (bullets == kNothing && NeedsNoBullets(gun)))) return false;
      /* Without bullets the game reads the row of item 0xFF. It does no harm, as such a gun has no power then. */
      out->kind = EquipmentByte(bullets & 0xFF, kEquipKind) & 15;
      out->blows = EquipmentByte(gun, kEquipHits) & 15;
      out->action = kActGun;
      return true;
    }
    case kPascalAttack_Skill:
    case kPascalAttack_Item: {
      const bool item = attack == kPascalAttack_Item;
      out->skill = item ? ItemSkill(id) : id;
      if (!IsAttack(out->skill) || (item && !person)) return false;
      out->kind = RomPtr(kSkillKinds)[out->skill] & 15;
      if (item && out->skill >= kFirstTrick) {
        out->blows = kAlwaysHits;
      } else {
        out->blows = SkillByte(out->skill, 2);
        out->blows = out->blows & 0x80 ? kAlwaysHits : out->blows & 15;
      }
      out->action = item ? kActItem : out->skill < kFirstTrick ? kActMagic : kActGun;
      return true;
    }
    default: return false;
  }
}

int PascalBattle_StepGap(int attacker, int target) {
  enum { kEach = 6 }; /* one step makes 7 misses in 100 about 12, and four make them 28 */
  if (!g_pascal_config.spell_fixes) return 0;
  int steps = 0;
  for (int i = 0; i < 2; i++) {
    int step = Step(kAccuracySteps + SideOf(i ? attacker : target));
    if (step > kPascalMostAimStep) step = kPascalMostAimStep;
    if (step < -kPascalMostAimStep) step = -kPascalMostAimStep;
    steps += i ? -step : step;
  }
  return kEach * steps;
}

static int HitChance(int attacker, int target, const Move *move) {
  if (move->blows == kAlwaysHits || move->action == kActItem || Field(target, kAilments) & kHelpless) return 256;
  const int luck = Field(target, kLuck);
  const int gap = move->skill >= 0 ? luck / 4 + (luck >> 1 & 1) + Field(target, kIntelligence)
      - Field(attacker, kMagicAim)
                  : Field(target, kEvasion) -
                        Field(attacker, attacker < kPersons && move->attack == kPascalAttack_Plain ? kSwordAim
                              : kGunAim);
  const int sum = (int16_t)(gap + 24 + PascalBattle_StepGap(attacker, target));
  if (sum < 0) return 256;
  const int a = sum / 4 + (sum >> 1 & 1), b = a / 2 + (a & 1);
  const int miss = (int)(Multiply(b, a) & 0xFFFF);
  return miss >= 256 ? 0 : 256 - miss;
}

/* Whether a new ailment can take hold: not over the same or a heavier one. */
static bool CanAil(int target, int bits) {
  if (!bits) return false;
  const int lowest = 1 << (AilmentOf(bits) - 1);
  return !(Field(target, kAilments) & (0x10000 - lowest));
}

static bool Blocked(int skill, int side) {
  if (skill < 0 || skill >= kSkillCount) return false;
  const int kind = RomPtr(kSkillKinds)[skill];
  return (kind == kPascalKind_Fire && Word(kFireWard + side)) || (kind == kPascalKind_Ice && Word(kIceWard + side));
}

static bool WallBlocks(int attacker, int action, int skill, int side) {
  if (action & kActItem) return attacker < kPersons && Blocked(skill, side);
  if ((attacker >= kRecordSize && (action & kActMagic)) || (attacker >= kPersons && (action & kActGun)))
    return Blocked(skill, side);
  return false;
}

bool PascalBattle_WallBlocks(int attacker, int side) {
  const int action = Field(attacker, kAction), id = Field(attacker, kActionId) & 0xFF;
  return WallBlocks(attacker, action, action & kActItem ? ItemSkill(id) : id, side);
}

/* The ward that turns an attack around or lets nothing through. */
static PascalFate Ward(int attacker, int target, const Move *move) {
  const int side = SideOf(target);
  if (Word(kTrickWard + side) && attacker >= kPersons && move->action == kActGun) return kPascalFate_NoEffect;
  if (move->action == kActMagic && Word(kMagicMirror + side) && attacker >= kRecordSize) return kPascalFate_Returns;
  if (move->action == kActPlain && Word(kBlowMirror + side)) return kPascalFate_Returns;
  if (move->action == kActMagic && target < kEnemies && Word(kPentagram)) return kPascalFate_Returns;
  if (g_pascal_config.bug_fixes)
    return WallBlocks(attacker, move->action, move->skill, side) ? kPascalFate_NoEffect : kPascalFate_Lands;
  /* For a gun the game looks up the item last used, by mistake: with none yet it passes for fire. */
  int skill = move->skill;
  if (move->attack == kPascalAttack_Gun)
    skill = RomPtr(kUses)[((Field(attacker, kActionId) - kEquipmentCount) & 0xFF) * kUseSize + 2];
  if (skill < 0 || skill >= kSkillCount || move->action == kActItem) return kPascalFate_Lands;
  const int kind = RomPtr(kSkillKinds)[skill];
  const bool fire_ward = Word(kFireWard + side);
  if (fire_ward && kind == kPascalKind_Fire) return kPascalFate_NoEffect;
  /* While the fire ward is up the game looks for the other one in a wrong place, where Ice Breath finds something. */
  const bool ice_ward = Word(kIceWard + (fire_ward ? skill : side)) || (fire_ward && skill == kIceBreath);
  if (ice_ward && kind == kPascalKind_Ice) return kPascalFate_NoEffect;
  return kPascalFate_Lands;
}

static void Stop(Blow *blow, PascalFate fate) {
  blow->fate = fate;
  blow->damage = blow->ailment = blow->ailment_chance = 0;
}

static void ReadBlow(int attacker, int target, const Move *move, Blow *out) {
  const int skill = move->skill;
  int victim = target;
  *out = (Blow){.fate = kPascalFate_Lands, .code = CodeOfRecord(target, move->kind),
                .hit = HitChance(attacker, target, move)};
  int code = out->code;

  if (skill >= 0 && OnlyAils(skill)) {
    /* Here the target's nature changes the chance and comes before the wards. */
    out->ails_only = true;
    const int mind = Field(target, kIntelligence) & 0xFF;
    int chance = mind ? (int)(Multiply(SkillByte(skill, 1), Field(attacker, kIntelligence)) & 0xFFFF) / mind : 0x7FFF;
    if (code == kTakesNothing || code == kDrains) { Stop(out, kPascalFate_NoEffect); return; }
    const bool some = chance;
    if (code >= kRepelsHalf) {
      if (code == kRepelsHalf) chance /= 2;
      out->fate = kPascalFate_Returns;
      victim = attacker;
    } else {
      chance = chance * EighthsOf(code) / 8;
    }
    out->ailment = SkillByte(skill, 4) | SkillByte(skill, 5) << 8;
    out->ailment_chance = chance >= 32 ? 256 : chance * 8;
    if (some && !chance) out->ails_only = false; /* the game then takes it for an attack without damage */
  } else if (skill >= 0) {
    const int power = SkillByte(skill, 1), ailment = SkillByte(skill, 4) | SkillByte(skill, 5) << 8;
    if (skill >= kFirstStrike) {
      out->damage = (int)(Multiply(Strike(attacker, target, false), power) & 0xFFFF) >> 1;
      out->ailment = ailment;
      out->ailment_chance = 64;
    } else {
      out->damage = Spell(attacker, target, power);
      out->ailment = out->damage ? ailment : 0;
      out->ailment_chance = 256;
    }
    if (IsKiss(skill) && out->damage) {
      /* It only paralyzes, whatever the target's nature. Somebody already paralyzed loses a level instead. */
      out->ails_only = true;
      out->damage = 0;
      out->code = -1;
      out->ailment = Field(target, kAilments) & 0x3000 ? 0 : 0x1000;
      return;
    }
    if (skill == kFogBreath && out->damage) { /* it lowers accuracy, which nothing reads in the original */
      out->ails_only = true;
      out->code = -1;
      out->dims = g_pascal_config.spell_fixes && Step(kAccuracySteps + SideOf(target)) > -kPascalMostBreathStep;
      if (out->dims) Stop(out, kPascalFate_Lands);
      else Stop(out, kPascalFate_NoEffect);
      return;
    }
  } else {
    out->damage = Strike(attacker, target, attacker < kPersons && move->attack == kPascalAttack_Plain);
    if (move->attack == kPascalAttack_Gun && out->damage &&
        (!g_pascal_config.bug_fixes || Field(attacker, kBullets) != kNothing)) {
      const int bullets = Field(attacker, kBullets) & 0xFF;
      out->ailment = EquipmentByte(bullets, kEquipAilment) | EquipmentByte(bullets, kEquipAilment + 1) << 8;
      out->ailment_chance = 64;
    }
  }
  const bool mute = out->ailment & 1 << (kPascalAilment_Seal - 1) && !Field(victim, kMaxMp);
  if (!out->ailment_chance || !CanAil(victim, out->ailment) || (skill >= 0 && skill < kFirstStrike && mute))
    out->ailment = out->ailment_chance = 0;

  const PascalFate ward = Ward(attacker, victim, move);
  if (ward != kPascalFate_Lands) {
    out->warded = true;
    if (ward == kPascalFate_NoEffect) { Stop(out, ward); return; }
    out->fate = ward;
    victim = attacker;
    code = CodeOfRecord(victim, move->kind);
  }
  if (out->ails_only) {
    if (ward != kPascalFate_Lands && code == kTakesNothing) Stop(out, kPascalFate_Returns);
    out->grazes = !g_pascal_config.bug_fixes && out->ailment && Field(victim, kAction) & kActDefend;
    if (out->grazes && out->fate != kPascalFate_NoEffect)
      out->graze = PascalDifficulty_Damage(attacker, victim, 1);
    return;
  }

  if (code == kTakesNothing) {
    Stop(out, out->fate == kPascalFate_Lands ? kPascalFate_NoEffect : out->fate);
    out->ails_only = true;
    return;
  }
  if (out->damage) {
    if (code == kDrains) {
      const int damage = out->damage;
      Stop(out, out->fate == kPascalFate_Lands ? kPascalFate_Heals : out->fate);
      if (out->fate == kPascalFate_Heals) out->damage = damage;
      else out->ails_only = true; /* the attacker gains by it */
      return;
    }
    if (code >= kRepelsHalf) {
      if (code == kRepelsHalf) out->damage /= 2;
      out->fate = kPascalFate_Returns;
      victim = attacker;
    } else {
      out->damage = out->damage * EighthsOf(code) / 8;
    }
    if (!out->damage) out->ailment = out->ailment_chance = 0;
  }
  if (Field(victim, kAction) & kActDefend && (out->damage || !out->ailment))
    out->damage = out->damage ? (out->damage / 4 ? out->damage / 4 : 1) : 0;
  out->damage = PascalDifficulty_Damage(attacker, victim, out->damage);
  if (!out->damage && out->fate != kPascalFate_NoEffect)
    out->graze = PascalDifficulty_Damage(attacker, victim, 1);
}

/* ---- Forecasts ---- */

/* The chance that there are at least `count` blows. All depend on one roll. */
static double ChanceOfBlows(int blows, int count) {
  double chance = 1;
  for (int i = 0; i < count; i++) {
    const int limit = RomPtr(kBlowChances)[blows * kMostBlows + i];
    if (limit && (255 - limit) / 256.0 < chance) chance = (255 - limit) / 256.0;
  }
  return count > kMostBlows ? 0 : chance;
}

/* 0 and 100 are kept for what never and always happens. */
static int Percent(int of256) {
  const int percent = (of256 * 100 + 128) / 256;
  return of256 <= 0 ? 0 : of256 >= 256 ? 100 : percent < 1 ? 1 : percent > 99 ? 99 : percent;
}

static void Describe(const Move *move, const Blow *blow, PascalForecast *out) {
  *out = (PascalForecast){.kind = (PascalKind)move->kind, .fate = blow->fate, .warded = blow->warded,
                          .affinity = blow->code < 0 ? kUnknownAffinity : AffinityOf(blow->code),
                          .least = blow->damage, .most = blow->damage, .hit_chance = Percent(blow->hit),
                          .ailment = AilmentOf(blow->ailment), .ailment_chance = Percent(blow->ailment_chance),
                          .dims = blow->dims};
  if (!blow->damage && blow->graze) out->most = blow->graze;
}

/* Of a blow that is struck: the HP it takes on average, and the chance that the fighter falls. */
static double Worth(int target, const Blow *blow, double *falls) {
  const double hit = blow->hit / 256.0, ailing = blow->ailment_chance / 256.0;
  const int hp = Field(target, kHp);
  *falls = 0;
  if (blow->fate != kPascalFate_Lands) return 0;
  double damage = 0, kills = 0;
  if (blow->damage) {
    damage = blow->damage < hp ? blow->damage : hp;
    kills = blow->damage >= hp ? 1 : 0;
  } else if (blow->graze) {
    damage = .5 * (blow->graze < hp ? blow->graze : hp);
    kills = blow->graze >= hp ? .5 : 0;
  }
  const double strikes_down = blow->ailment & kFallen ? ailing : 0;
  *falls = hit * (1 - (1 - kills) * (1 - strikes_down));
  return hit * (strikes_down * hp + (1 - strikes_down) * damage);
}

bool PascalBattle_PredictOn(int attacker, PascalAttack attack, int id, int target, PascalForecast *out) {
  Move move;
  Blow blow;
  memset(out, 0, sizeof(*out));
  if (!IsPresent(attacker) || !IsPresent(target) || !ReadMove(attacker, attack, id, &move)) return false;
  ReadBlow(attacker, target, &move, &blow);
  Describe(&move, &blow, out);
  double falls;
  out->total = (int)(Worth(target, &blow, &falls) + .5);
  out->kills_percent = (int)(falls * 100 + .5);
  out->blows_least = out->blows_most = 1;
  return true;
}

/* ---- Who is struck ---- */

typedef struct Targets {
  int places;                 /* a group's records, or the party's places; some may be empty or fallen */
  int records[PASCAL_FOES];
  bool alive[PASCAL_FOES];
  int living;
  double cunning;             /* chance that the healthy come first, instead of anybody */
  int order[PASCAL_FOES];     /* then this is the order */
} Targets;

/* Twice the wisdom and some speed and luck decide whether an attacker picks targets well. */
static int Wits(int record) {
  const int speed = Field(record, kSpeed), luck = Field(record, kLuck);
  return 2 * Field(record, kIntelligence) + speed / 2 + (speed & 1) + luck / 4 + (luck >> 1 & 1);
}

static bool FindTargets(int attacker, int group, Targets *out) {
  memset(out, 0, sizeof(*out));
  if (attacker >= kEnemies) {
    for (int i = 0; i < PASCAL_PARTY; i++) {
      const int record = Word(kParty + 2 * i);
      out->records[out->places++] = record;
      out->alive[i] = record < kEnemies && IsAlive(record);
      out->living += out->alive[i];
    }
    return out->living;
  }
  const bool two = Word(kTwoGroups);
  if (group < 0 || group > (two ? 1 : 0)) return false;
  const int base = group ? kSecondGroup : kEnemies;
  out->places = two ? kGroupPlaces : PASCAL_FOES;
  for (int i = 0; i < out->places; i++) {
    out->records[i] = base + i * kRecordSize;
    out->alive[i] = IsAlive(out->records[i]);
    out->living += out->alive[i];
  }
  if (!out->living) return false;

  int smart = 0;
  if (attacker < kPersons) {
    for (int r = 0; r < 16; r++) smart += r + 14 + Field(base, kLevel) / 2 < Wits(attacker);
    out->cunning = smart / 16.0;
  } else {
    for (int r = 0; r < 64; r++) smart += Wits(base) + r % 8 < Wits(attacker) + r / 8;
    out->cunning = smart / 64.0;
  }
  /* The healthy, then those with something light, then the rest. The game means to sort them by HP but does not. */
  static const int kAvoid[] = {0xFFFF, 0xF160, kFallen};
  bool taken[PASCAL_FOES] = {false};
  for (int pass = 0, n = 0; pass < 3; pass++) {
    const int first = n;
    for (int i = 0; i < out->places; i++)
      if (out->alive[i] && !taken[i] && !(Field(out->records[i], kAilments) & kAvoid[pass])) {
        taken[i] = true;
        int at = n++;
        if (g_pascal_config.bug_fixes)
          while (at > first && Field(out->records[out->order[at - 1]], kHp) > Field(out->records[i], kHp)) {
            out->order[at] = out->order[at - 1];
            at--;
          }
        out->order[at] = i;
      }
  }
  return true;
}

/* The chance that a draw among `left` falls on a place. The first three of the party are struck more often. */
static double DrawChance(int place, int left, bool party) {
  if (!party || left < 4) return place < left ? 1.0 / left : 0;
  static const double kFront[] = {68 / 256.0, 58 / 256.0, 50 / 256.0}, kBack[] = {52 / 256.0, 41 / 256.0, 106 / 768.0};
  return place < 3 ? kFront[left - 4] : place < left ? kBack[left - 4] : 0;
}

/* chance[n][i]: that blow n goes to place i, when each goes to somebody else. */
static void DrawTargets(const Targets *targets, bool party, double chance[PASCAL_FOES][PASCAL_FOES]) {
  double at[1 << PASCAL_FOES] = {1};
  memset(chance, 0, sizeof(double) * PASCAL_FOES * PASCAL_FOES);
  for (int struck = 0; struck < 1 << targets->places; struck++) {
    if (at[struck] <= 0) continue;
    int n = 0;
    for (int i = 0; i < targets->places; i++) n += struck >> i & 1;
    for (int draw = 0; n < targets->living && draw < targets->places; draw++) {
      const double p = at[struck] * DrawChance(draw, targets->living - n, party);
      int i = draw; /* a place that is out goes on to the next */
      while (i < targets->places && (!targets->alive[i] || struck >> i & 1)) i++;
      if (p <= 0 || i >= targets->places) continue;
      chance[n][i] += p;
      at[struck | 1 << i] += p;
    }
  }
}

/* Blows of a sword stay on one enemy until it falls. Adds what they do in this order, times `weight`. */
static void StrikeInOrder(const Targets *targets, const Blow *blows, const int *order, int row, double weight,
                          double *total, double *kills) {
  double at[PASCAL_FOES + 1][kMostBlows + 1] = {{1}}; /* [enemies fallen][damaging blows landed on the next] */
  for (int n = 1; n <= kMostBlows; n++) {
    const double comes = weight * ChanceOfBlows(row, n);
    double next[PASCAL_FOES + 1][kMostBlows + 1] = {{0}};
    if (comes <= 0) return;
    for (int k = 0; k < targets->living; k++) {
      const Blow *blow = &blows[order[k]];
      const double hp = Field(targets->records[order[k]], kHp);
      const double step = blow->damage ? blow->damage : blow->graze;
      const double hurts = (blow->fate == kPascalFate_Lands ? blow->hit / 256.0 : 0) * (blow->damage ? 1 : .5);
      for (int landed = 0; landed < n; landed++) {
        const double p = at[k][landed], left = hp - landed * step;
        if (p <= 0) continue;
        if (step <= 0 || hurts <= 0) {
          next[k][landed] += p;
          continue;
        }
        next[k][landed] += p * (1 - hurts);
        *total += comes * p * hurts * (step < left ? step : left);
        if (left <= step) next[k + 1][0] += p * hurts, *kills += comes * p * hurts;
        else next[k][landed + 1] += p * hurts;
      }
    }
    memcpy(at, next, sizeof(at));
  }
}

bool PascalBattle_Predict(int attacker, PascalAttack attack, int id, int group, PascalForecast *out) {
  Move move;
  Targets targets;
  memset(out, 0, sizeof(*out));
  if (!IsPresent(attacker) || !ReadMove(attacker, attack, id, &move) || !FindTargets(attacker, group, &targets))
    return false;

  Blow blows[PASCAL_FOES] = {{0}};
  double worth[PASCAL_FOES] = {0}, falls[PASCAL_FOES] = {0}, hit = 0;
  bool first = true;
  for (int i = 0; i < targets.places; i++) {
    if (!targets.alive[i]) continue;
    PascalForecast one;
    ReadBlow(attacker, targets.records[i], &move, &blows[i]);
    worth[i] = Worth(targets.records[i], &blows[i], &falls[i]);
    hit += blows[i].hit;
    Describe(&move, &blows[i], &one);
    if (first) { *out = one; first = false; continue; }
    if (one.least < out->least) out->least = one.least;
    if (one.most > out->most) out->most = one.most;
    if (one.fate != out->fate) out->fate = kPascalFate_Lands;
    if (one.affinity.kind != out->affinity.kind || one.affinity.percent != out->affinity.percent)
      out->affinity = kUnknownAffinity;
    if (one.ailment_chance > out->ailment_chance) out->ailment = one.ailment, out->ailment_chance = one.ailment_chance;
  }
  out->hit_chance = Percent((int)(hit / targets.living + .5));

  double total = 0, kills = 0;
  if (move.blows == kWholeGroup) {
    out->blows_least = out->blows_most = targets.living;
    for (int i = 0; i < targets.places; i++) total += worth[i], kills += falls[i];
  } else {
    double chance[PASCAL_FOES][PASCAL_FOES];
    DrawTargets(&targets, attacker >= kEnemies, chance);
    out->same_target = attacker < kPersons && attack == kPascalAttack_Plain;
    if (move.blows == kAlwaysHits) {
      out->blows_least = out->blows_most = 1;
    } else {
      for (int n = 1; n <= kMostBlows; n++) {
        if (ChanceOfBlows(move.blows, n) >= 1) out->blows_least = n;
        if (ChanceOfBlows(move.blows, n) > 0) out->blows_most = n;
      }
      if (!out->same_target) {
        if (out->blows_least > targets.living) out->blows_least = targets.living;
        if (out->blows_most > targets.living) out->blows_most = targets.living;
      }
    }
    if (out->same_target) {
      StrikeInOrder(&targets, blows, targets.order, move.blows, targets.cunning, &total, &kills);
      for (int i = 0; i < targets.places; i++) {
        if (!targets.alive[i]) continue;
        int order[PASCAL_FOES] = {i}, n = 1;
        for (int k = 0; k < targets.places; k++)
          if (targets.alive[k] && k != i) order[n++] = k;
        StrikeInOrder(&targets, blows, order, move.blows, (1 - targets.cunning) * chance[0][i], &total, &kills);
      }
    } else {
      for (int n = 0; n < targets.living; n++) {
        const double comes = move.blows == kAlwaysHits ? n == 0 : ChanceOfBlows(move.blows, n + 1);
        for (int i = 0; i < targets.places; i++) {
          const double p = comes * (targets.cunning * (targets.order[n] == i) + (1 - targets.cunning) * chance[n][i]);
          total += p * worth[i];
          kills += p * falls[i];
        }
      }
    }
  }
  out->total = (int)(total + .5);
  out->kills_percent = (int)(kills * 100 + .5);
  return true;
}

/* ---- What is going on ---- */

static void ReadFighter(int record, PascalFighter *out) {
  memset(out, 0, sizeof(*out));
  out->record = out->demon = out->action_id = -1;
  if (!IsPresent(record)) return;
  const int id = Field(record, kId), action = Field(record, kAction) & 0xFF;
  out->record = record;
  out->person = record < kPersons;
  out->boss = !out->person && id >= 0x100;
  out->demon = id < kDemonCount ? id & 0xFF : -1;
  out->ailments = (uint16_t)Field(record, kAilments);
  out->worst = AilmentOf(out->ailments);
  out->alive = !(out->ailments & kFallen);
  out->level = Field(record, kLevel);
  out->hp = Field(record, kHp);
  out->max_hp = Field(record, kMaxHp);
  out->mp = Field(record, kMp);
  out->max_mp = Field(record, kMaxMp);
  out->defending = action & kActDefend;
  const int used = Field(record, kActionId) & 0xFF;
  if (action & kActDefend) out->action = kPascalAttack_Defend;
  else if (action & kActItem) out->action = out->person ? kPascalAttack_Item : kPascalAttack_None;
  else if (action & kActMagic) out->action = record ? kPascalAttack_Skill : kPascalAttack_None;
  else if (action & kActGun) out->action = out->person ? kPascalAttack_Gun : kPascalAttack_Skill;
  else if (action & kActPlain) out->action = kPascalAttack_Plain;
  if (out->action == kPascalAttack_Item || (out->action == kPascalAttack_Skill && used < kSkillCount))
    out->action_id = used;
}

static void ReadSide(int side, PascalBattleSide *out) {
  out->attack = Step(kAttackSteps + side);
  out->defense = Step(kDefenseSteps + side);
  out->magic = Step(kMagicSteps + side);
  out->accuracy = Step(kAccuracySteps + side);
  out->attack_percent = StepPercent(out->attack, kStepTable);
  out->defense_percent = StepPercent(out->defense, kStepTable);
  out->magic_percent = StepPercent(out->magic, kMagicStepTable);
  out->reflects_magic = Word(kMagicMirror + side);
  out->reflects_blows = Word(kBlowMirror + side);
  out->stops_tricks = Word(kTrickWard + side);
  out->stops_fire = Word(kFireWard + side);
  out->stops_ice = Word(kIceWard + side);
}

static bool Waits(uint32_t what) {
  for (int i = 0; i < kTasks; i++)
    if ((g_ram[kTaskBanks + i] << 16 | Word(kTaskAddresses + 2 * i)) == (int)what) return true;
  return false;
}

/* The entry under the cursor of a list, and what it holds. */
static int ListEntry(int columns, int rows, int *index) {
  *index = g_ram[kListPage] * rows * columns + g_ram[kListRow] * columns + (columns > 1 ? g_ram[kListColumn] : 0);
  return *index < 256 ? Word(kList + 2 * *index) : kNothing;
}

/* A demon's Extra is one of its skills that are not spells: up to two in stock, or all three with BugFixes. */
static void ReadExtra(int record, PascalBattle *out) {
  int *const places[] = {&out->id, &out->other_id, &out->third_id};
  const int limit = g_pascal_config.bug_fixes ? 3 : 2;
  for (int i = 0, n = 0; i < 3 && n < limit; i++) {
    const int skill = Field(record, kSkillList + 2 * i);
    if (skill >= kFirstTrick && skill < kSkillsEnd) *places[n++] = skill;
  }
}

/* The lines of text that belong to the menus of a battle. Others have the same shape: talking asks questions too. */
enum { kAsk_Main = 0x07, kAsk_FirstCommand = 0x08, kAsk_Command = 0x09, kAsk_Comp = 0x0F, kAsk_Confirm = 0x10 };

static void ReadMenu(PascalBattle *out) {
  const int member = Word(kCommanded);
  const int actor = member < 2 * PASCAL_PARTY && !(member & 1) ? Word(kParty + member) : -1;
  const bool person = actor < kPersons;
  out->target_group = Word(kTwoGroups) && out->foes[1].active && !out->foes[0].active;
  if (Waits(kWait_Group)) {
    out->menu = kPascalMenu_Foes;
    out->row = Word(kAimedGroup) & 1;
    out->target_group = out->row;
  } else if (Waits(kWait_List)) {
    const int kind = g_ram[kListKind];
    if (kind == kListOfThings) {
      const bool items = IsRecord(actor) && Field(actor, kAction) & kActItem;
      const int entry = ListEntry(2, 6, &out->row);
      out->menu = items ? kPascalMenu_Items : kPascalMenu_Skills;
      out->attack = items ? kPascalAttack_Item : kPascalAttack_Skill;
      if (entry != kNothing) out->id = entry & 0xFF;
    } else if (kind == kListOfPeople) {
      const int entry = ListEntry(1, 6, &out->row);
      out->menu = kPascalMenu_Ally;
      if (IsPresent(entry) && entry < kEnemies) out->target = entry;
    } else {
      out->menu = kind == kListOfComp && Word(kMessage) == kAsk_Comp ? kPascalMenu_Comp : kPascalMenu_Other;
      out->row = g_ram[kListRow];
    }
  } else if (Waits(kWait_Menu)) {
    static const PascalAttack kRows[] = {kPascalAttack_Plain, kPascalAttack_Gun, kPascalAttack_Skill,
                                         kPascalAttack_Item,
                                         kPascalAttack_Defend};
    const int last = Word(kMenuLast), line = Word(kMessage);
    out->row = Word(kMenuCursor) & 0xFF;
    out->menu = last == 3 && line == kAsk_Main                                           ? kPascalMenu_Main
                : last == 4 && (line == kAsk_FirstCommand || line == kAsk_Command)       ? kPascalMenu_Command
                : last == 1 && line == kAsk_Confirm                                      ? kPascalMenu_Confirm
                                                                                         : kPascalMenu_Other;
    if (out->menu == kPascalMenu_Command && out->row <= 4) {
      out->attack = kRows[out->row];
      if (!person && out->row == 1) out->attack = kPascalAttack_Skill, ReadExtra(actor, out);
      if ((!person && out->row == 3) || (!actor && out->row == 2)) out->attack = kPascalAttack_None;
    }
  } else {
    return;
  }
  if (out->menu == kPascalMenu_Main || out->menu == kPascalMenu_Confirm || !IsPresent(actor) ||
      actor >= kEnemies) return;
  out->actor = actor;
  if (out->menu == kPascalMenu_Foes || out->menu == kPascalMenu_Ally) {
    PascalFighter who;
    ReadFighter(actor, &who);
    out->attack = who.action;
    out->id = who.action_id;
  }
}

bool PascalBattle_Read(PascalBattle *out) {
  memset(out, 0, sizeof(*out));
  out->actor = out->id = out->other_id = out->third_id = out->target = -1;
  if (!(g_ram[kBattleOn] & 0x40)) return false;
  const bool two = Word(kTwoGroups);
  bool any = false;
  for (int g = 0; g < PASCAL_FOE_GROUPS; g++) {
    PascalFoes *foes = &out->foes[g];
    const int demon = Word(kGroupDemon + 2 * g);
    for (int i = 0; i < PASCAL_FOES; i++) {
      foes->members[i].record = foes->members[i].demon = foes->members[i].action_id = -1;
      if ((g && !two) || (two && i >= kGroupPlaces)) continue;
      ReadFighter((g ? kSecondGroup : kEnemies) + i * kRecordSize, &foes->members[i]);
      foes->active |= foes->members[i].alive;
      any |= foes->members[i].record >= 0;
    }
    foes->demon = -1;
    if ((g && !two) || demon >= kDemonCount) continue;
    foes->demon = demon & 0xFF;
    foes->boss = demon >= 0x100;
    foes->started = Word(kGroupStarted + 2 * g) & 15;
    foes->left = Word(kGroupLeft + 2 * g) & 15;
  }
  if (!any) return false;
  for (int i = 0; i < PASCAL_PARTY; i++) {
    const int record = Word(kParty + 2 * i);
    ReadFighter(record < kEnemies ? record : -1, &out->party[i]);
  }
  ReadSide(0, &out->ours);
  ReadSide(2, &out->theirs);
  out->surprise = (Word(kSurprise) & 0xC000) == 0x8000;
  out->ambushed = (Word(kSurprise) & 0xC000) == 0xC000;
  out->fighting = Word(kBattleFlags) & kRoundOn;
  out->no_talk = Word(kNoTalk);
  ReadMenu(out);
  if (out->menu == kPascalMenu_None && out->fighting && IsPresent(Word(kActing))) {
    PascalFighter who;
    out->actor = Word(kActing);
    ReadFighter(out->actor, &who);
    out->attack = who.action;
    out->id = who.action_id;
  }
  return true;
}

bool PascalDemon_Known(int demon) {
  if (demon <= 0 || demon > 0xFF || !(g_ram[kProgress + kAnalyzer / 8] >> kAnalyzer % 8 & 1)) return false;
  for (int i = 0; i < kKnownSize && g_ram[kKnownDemons + i]; i++)
    if (g_ram[kKnownDemons + i] == demon) return true;
  return false;
}
