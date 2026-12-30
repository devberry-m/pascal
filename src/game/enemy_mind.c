#include "game/enemy_mind.h"

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/battle.h"

enum {
  kAttackSteps = 0x058A, kDefenseSteps = 0x058E, kAccuracySteps = 0x0592, kMagicSteps = 0x0596, /* ours, theirs */
  kTrickWard = 0x059A, kMagicMirror = 0x059E, kBlowMirror = 0x05A2, kFireWard = 0x05AC, kIceWard = 0x05B0,
  kParty = 0x0700, kRecords = 0x1000, kEnemies = 0x600, kEnemiesEnd = 0x900, kRecordSize = 0x60, kTheirs = 2,
};
/* Fields of a record. */
enum {
  kState = 0x00, kAilments = 0x02, kIntelligence = 0x12, kMagic = 0x14, kLuck = 0x1A, kHp = 0x2E, kMaxHp = 0x30,
  kMp = 0x32, kSkillList = 0x3E,
};
enum { kFallen = 0xC000, kCannotAct = 0xF078 };
enum { kActPlain = 1, kActTrick = 2, kActMagic = 4 };

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static int Step(int at) { return (int16_t)Word(at); }
static int Field(int record, int field) { return Word(kRecords + record + field); }
static bool IsAlive(int record) { return Field(record, kState) & 0x8000 && !(Field(record, kAilments) & kFallen); }

/* The game's own list of what an enemy may do with a skill. */
static bool CanUse(int skill) {
  return (skill >= 0 && skill < 0x3E) || (skill >= 0x40 && skill < 0x6A) || (skill >= 0x73 && skill < 0x76);
}

/* ---- Attacks ---- */

/* How much of a member's usefulness an ailment takes away. */
static double AilmentWorth(PascalAilment ailment, int target) {
  static const double kWorth[kPascalAilment_Count] = {
    [kPascalAilment_Happy] = .25, [kPascalAilment_Panic] = .2, [kPascalAilment_Seal] = .3, [kPascalAilment_Shock] = .2,
    [kPascalAilment_Freeze] = .4, [kPascalAilment_Bind] = .5, [kPascalAilment_Sleep] = .4, [kPascalAilment_Charm] = .7,
    [kPascalAilment_Curse] = .1, [kPascalAilment_Frog] = .5, [kPascalAilment_Fly] = .5, [kPascalAilment_Poison] = .1,
    [kPascalAilment_Paralysis] = .7, [kPascalAilment_Stone] = .9, /* down and dead count as the health they take */
  };
  if (ailment < 0 || ailment >= kPascalAilment_Count) return 0;
  if (ailment == kPascalAilment_Seal && !Field(target, kMp)) return 0;
  return Field(target, kAilments) & kCannotAct ? kWorth[ailment] / 4 : kWorth[ailment];
}

static PascalAttack AttackOf(int action) {
  return action == kActPlain ? kPascalAttack_Plain : kPascalAttack_Skill;
}

double PascalMind_Worth(int enemy, int action, int skill, int target) {
  PascalForecast f;
  if (!IsAlive(target) || !PascalBattle_PredictOn(enemy, AttackOf(action), skill, target, &f)) return 0;
  switch (f.fate) {
    case kPascalFate_Returns: return f.most ? -.4 : 0;
    case kPascalFate_Heals: return -.4;
    case kPascalFate_NoEffect: return 0;
    default: break;
  }
  const int hp = Field(target, kHp), most = Field(target, kMaxHp);
  if (hp <= 0 || most <= 0) return 0;
  const double hit = f.hit_chance / 100.0;
  double worth = .5 * f.total / hp + .5 * f.total / most + .5 * f.kills_percent / 100.0;
  worth += hit * f.ailment_chance / 100.0 * AilmentWorth(f.ailment, target);
  if (f.dims) worth += .1;
  return worth;
}

typedef struct Members { int records[PASCAL_PARTY]; int count; } Members;

static Members Living(void) {
  Members m = {.count = 0};
  for (int i = 0; i < PASCAL_PARTY; i++) {
    const int record = Word(kParty + 2 * i);
    if (record & 0x8000) break;
    if (record < kEnemies && record % kRecordSize == 0 && IsAlive(record)) m.records[m.count++] = record;
  }
  return m;
}

/* The whole attack. Where it reaches some only, those are the ones it is best against. */
static double AttackWorth(int enemy, int action, int skill) {
  PascalForecast f;
  const Members m = Living();
  if (!m.count || !PascalBattle_Predict(enemy, AttackOf(action), skill, 0, &f)) return 0;
  double worth[PASCAL_PARTY], total = 0;
  for (int i = 0; i < m.count; i++) {
    double w = PascalMind_Worth(enemy, action, skill, m.records[i]);
    int at = i;
    for (; at > 0 && worth[at - 1] < w; at--) worth[at] = worth[at - 1];
    worth[at] = w;
  }
  const double blows = (f.blows_least + f.blows_most) / 2.0;
  for (int i = 0; i < m.count && i < blows; i++) total += worth[i] * (blows - i < 1 ? blows - i : 1);
  return total;
}

/* ---- Spells that help ---- */

/* The one with the least of its health left that this helps, and what that is worth. */
static double HealWorth(int enemy, int skill, bool all, int *ally) {
  enum { kDia = 0x2A, kDiarahan = 0x2C, kMedia = 0x2D }; /* the others heal eight times the power, these two twice */
  double best = 0, total = 0;
  for (int record = kEnemies; record < kEnemiesEnd; record += kRecordSize) {
    if (!IsAlive(record)) continue;
    const int hp = Field(record, kHp), most = Field(record, kMaxHp);
    if (hp >= most) continue;
    const int power = Field(record, kLuck) / 4 + Field(enemy, kMagic) / 2 + Field(enemy, kIntelligence) / 4 + 1;
    double heals = skill == kDiarahan ? most : power * (skill == kDia || skill == kMedia ? 2 : 8);
    if (heals > most - hp) heals = most - hp;
    const double worth = 1.5 * heals / most + (hp * 3 < most ? .2 : 0);
    if (worth > best) best = worth, *ally = record;
    total += worth;
  }
  return all ? total : best;
}

static double CureWorth(int skill, bool all, int *ally) {
  enum { kSkillTable = 0x07B645, kSkillSize = 6 };
  if (skill < 0 || skill >= PASCAL_SKILLS) return 0;
  const uint8_t *row = RomPtr(kSkillTable + (uint32_t)(skill * kSkillSize));
  const int cures = row[4] | row[5] << 8;
  if (!cures) return 0;
  double best = 0, total = 0;
  for (int record = kEnemies; record < kEnemiesEnd; record += kRecordSize) {
    if (!IsAlive(record)) continue;
    const int cured = Field(record, kAilments) & cures;
    if (!cured) continue;
    const double worth = cured & kCannotAct ? .5 : .15;
    if (worth > best) best = worth, *ally = record;
    total += worth;
  }
  return all ? total : best;
}

static bool CanStep(int current, int delta, int most) {
  const int next = current + delta;
  if (g_pascal_config.spell_fixes) return delta > 0 ? next <= most : next >= -4;
  return delta > 0 ? (uint16_t)next <= (uint16_t)most : (uint16_t)next >= 0xFFFCu;
}

/* Every further step is worth less, and all of it less to somebody about to fall. */
static double StepWorth(int enemy, int step) {
  const double worth = .45 - .15 * step;
  return worth <= 0 ? 0 : Field(enemy, kHp) * 3 < Field(enemy, kMaxHp) ? worth / 2 : worth;
}

static double HelpWorth(int enemy, int skill, const PascalSkill *s, int *ally) {
  enum { kCallAlly = 0x75, kMostAttackStep = 8, kMostStep = 4 };
  switch (s->effect) {
    case kPascalEffect_Heal: return HealWorth(enemy, skill, s->target == kPascalTarget_Party, ally);
    case kPascalEffect_Cure: return CureWorth(skill, s->target == kPascalTarget_Party, ally);
    case kPascalEffect_Attack: {
      const int at = s->step > 0 ? Step(kAttackSteps + kTheirs) : Step(kAttackSteps);
      if (!CanStep(at, s->step, kMostAttackStep)) return 0;
      return StepWorth(enemy, s->step > 0 ? at : -at);
    }
    case kPascalEffect_Defense: {
      const int at = s->step > 0 ? Step(kDefenseSteps + kTheirs) : Step(kDefenseSteps);
      if (!CanStep(at, s->step, kMostStep)) return 0;
      return StepWorth(enemy, s->step > 0 ? at : -at);
    }
    case kPascalEffect_MagicPower: {
      const int at = Step(kMagicSteps + kTheirs);
      return CanStep(at, 1, kMostAttackStep) ? StepWorth(enemy, at) : 0;
    }
    case kPascalEffect_Accuracy: { /* only with the option for broken spells */
      if (!g_pascal_config.spell_fixes) return 0;
      const int at = s->step > 0 ? Step(kAccuracySteps + kTheirs) : Step(kAccuracySteps);
      if (!CanStep(at, s->step, kMostStep)) return 0;
      return StepWorth(enemy, s->step > 0 ? at + 1 : 1 - at);
    }
    case kPascalEffect_Ward: {
      enum { kTetraja = 0x27, kWaterWall = 0x55 };
      const int ward = skill == kTetraja ? kTrickWard : skill == kWaterWall ? kFireWard : kIceWard;
      return Word(ward + kTheirs) ? 0 : .15;
    }
    case kPascalEffect_Reflect: {
      enum { kMakarakarn = 0x28 };
      return Word((skill == kMakarakarn ? kMagicMirror : kBlowMirror) + kTheirs) ? 0 : .3;
    }
    case kPascalEffect_DrainMp: return Living().count ? .15 : 0;
    case kPascalEffect_Summon: return skill == kCallAlly ? .25 : 0;
    default: return 0;
  }
}

/* ---- The choice ---- */

static double ActionWorth(int enemy, int action, int skill, int *ally) {
  PascalSkill s;
  *ally = -1;
  if (action == kActPlain) return AttackWorth(enemy, action, skill);
  if (!PascalSkill_Read(skill, &s)) return 0;
  PascalForecast f;
  return PascalBattle_Predict(enemy, kPascalAttack_Skill, skill, 0, &f) ? AttackWorth(enemy, action, skill)
                                                                        : HelpWorth(enemy, skill, &s, ally);
}

/* Something half as good is chosen an eighth as often. */
static double Weight(double worth) { return worth <= 0 ? 0 : worth * worth * worth; }

bool PascalMind_Decide(int enemy, int extra, int last, int luck, PascalDecision *out) {
  const double kAgain = .6;
  enum { kSkills = 3, kChoices = kSkills + 2 };
  PascalDecision choices[kChoices];
  double weights[kChoices], sum = 0;
  int count = 0;
  if (enemy < kEnemies || enemy >= kEnemiesEnd || !IsAlive(enemy)) return false;
  for (int i = -1; i <= kSkills; i++) {
    const int skill = i < 0 ? -1 : i < kSkills ? Field(enemy, kSkillList + 2 * i) : extra;
    if (i >= 0 && !CanUse(skill)) continue;
    PascalDecision *d = &choices[count];
    *d = (PascalDecision){i < 0 ? kActPlain : skill < 0x40 ? kActMagic : kActTrick, skill, -1};
    const double worth = ActionWorth(enemy, d->action, skill, &d->ally);
    weights[count] = Weight(skill == last ? worth * kAgain : worth);
    sum += weights[count++];
  }
  *out = choices[0];
  if (sum <= 0) return true;
  double left = sum * luck / 65536.0;
  for (int i = 0; i < count; i++) {
    if (weights[i] <= 0) continue;
    *out = choices[i];
    if ((left -= weights[i]) < 0) break;
  }
  return true;
}

void PascalMind_Aim(int enemy, int action, int skill, int luck, int *targets, int count) {
  double weights[PASCAL_FOES], sum = 0;
  if (count > PASCAL_FOES) count = PASCAL_FOES;
  for (int i = 0; i < count; i++) {
    /* Nobody is quite safe. */
    const double worth = PascalMind_Worth(enemy, action, skill, targets[i]);
    weights[i] = worth <= 0 ? 1e-6 : .001 + worth * worth;
    sum += weights[i];
  }
  for (int n = 0; n < count - 1; n++) {
    double left = sum * luck / 65536.0;
    int pick = n;
    for (int i = n; i < count; i++) {
      pick = i;
      if ((left -= weights[i]) < 0) break;
    }
    const int target = targets[pick];
    const double weight = weights[pick];
    /* The others keep their order. */
    for (int i = pick; i > n; i--) targets[i] = targets[i - 1], weights[i] = weights[i - 1];
    targets[n] = target, weights[n] = weight;
    sum -= weight;
    luck = (luck * 40503 + 12345) & 0xFFFF;
  }
}
