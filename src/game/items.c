#include "game/items.h"

#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"

/* ROM tables. */
enum {
  kGearTable = 0x07ACC5, kGearSize = 12, /* everything worn or loaded */
  kUseTable = 0x07B505, kUseSize = 4,    /* everything used up */
  kSkillTable = 0x07B645, kSkillSize = 6,
  kCountTable = 0x07CB0F, kCountSize = 9, kCountRows = 15,
  kSkillKinds = 0x01DAFE,                /* the skill table has kinds too, but the game only reads these */
  kGuardTable = 0x01DB7E, kGuardSize = 8, kFirstArmorGuard = 0x24,
  kPriceTable = 0x03A368, kPriceSize = 4,
  kTradeTable = 0x03C523,
};
/* WRAM. */
enum {
  kFlags = 0x07C0, kNewWorldFlag = 0xEC, /* the great destruction is over, and money is Macca */
  kRecords = 0x1000, kRecordSize = 0x60, kAlignment = 0x1C, kHeroine = 1,
};
/* Item numbers, by what they are. */
enum {
  kGuns = 0x40, kBullets = 0x50, kHeads = 0x60, kBodies = 0x78, kArms = 0x90, kLegs = 0xA0,
  kUsed = 0xB0, kGems = 0xE4, kKeys = 0xF0, kItemEnd = 0xFF,
};
/* Skill numbers. */
enum { kSpellEnd = 0x3F, kStrikes = 0x57 };

static const uint8_t *Row(uint32_t table, int index, int size) { return RomPtr(table + (uint32_t)(index * size)); }

/* The ailment of a status word: its highest bit. */
static PascalAilment Ailment(int status) {
  int bit = 0;
  while (status >> bit) bit++;
  return (PascalAilment)bit;
}

/* A row of the table is a line of hurdles for a random byte: every one it clears is another target. */
static void Counts(int row, int *least, int *most, int *fails) {
  *least = *most = *fails = 0;
  if (row >= kCountRows) return;
  const uint8_t *hurdles = Row(kCountTable, row, kCountSize);
  *fails = (hurdles[0] + 1) * 100 / 256; /* a hurdle of 0 always lets through, and this makes 0 of it */
  while (*least < kCountSize && !hurdles[*least]) ++*least;
  for (*most = *least; *most < kCountSize && hurdles[*most] < 0xFF;) ++*most;
  if (!*least) *least = 1;
}

static PascalTarget Target(int code) {
  switch (code) {
    case 0x80: case 0x81: return kPascalTarget_Ally;
    case 0x82: return kPascalTarget_Ailing;
    case 0x83: return kPascalTarget_Person;
    case 0xFF: return kPascalTarget_Party;
    case 0x00: return kPascalTarget_Enemy;
    default: return (code & 15) == 15 ? kPascalTarget_Group : kPascalTarget_Enemies;
  }
}

/* What a spell does is written in the game's code, not in a table. */
static void Describe(int skill, PascalSkill *out) {
  const bool fixed = g_pascal_config.spell_fixes;
  out->step = 0;
  switch (skill) {
    case 0x1F: out->effect = kPascalEffect_DrainMp; return;
    case 0x20: case 0x21:
      out->effect = skill == 0x20 ? kPascalEffect_Attack : kPascalEffect_Defense;
      out->target = kPascalTarget_AllEnemies, out->step = -1;
      return;
    case 0x22: case 0x51:
      out->effect = fixed ? kPascalEffect_Accuracy : kPascalEffect_None, out->step = fixed ? -1 : 0;
      out->target = kPascalTarget_AllEnemies;
      return;
    case 0x23: out->effect = kPascalEffect_Attack, out->step = 1; return;
    case 0x24: out->effect = kPascalEffect_Defense, out->step = 1; return;
    case 0x25: out->effect = fixed ? kPascalEffect_Accuracy : kPascalEffect_None, out->step = fixed; return;
    case 0x3E:
      out->effect = fixed ? kPascalEffect_Summon : kPascalEffect_None;
      if (fixed) out->target = kPascalTarget_None;
      return;
    case 0x26: out->effect = kPascalEffect_MagicPower, out->step = 1; return;
    case 0x27: case 0x55: case 0x56: out->effect = kPascalEffect_Ward; return;
    case 0x28: case 0x29: out->effect = kPascalEffect_Reflect; return;
    case 0x2A: case 0x2B: case 0x2C: case 0x2D: case 0x2E: out->effect = kPascalEffect_Heal; return;
    case 0x2F: case 0x30: case 0x31: case 0x32: case 0x33: out->effect = kPascalEffect_Cure; return;
    case 0x34: case 0x35: out->effect = kPascalEffect_Revive; return;
    case 0x36: out->effect = kPascalEffect_Sacrifice; return;
    case 0x37: out->effect = kPascalEffect_HealMp; return;
    case 0x38: case 0x39: case 0x3A: out->effect = kPascalEffect_Travel, out->target = kPascalTarget_None; return;
    case 0x3B: case 0x74: out->effect = kPascalEffect_Escape; return;
    case 0x3C: out->effect = kPascalEffect_Peace, out->target = kPascalTarget_None; return;
    case 0x3D: case 0x75: out->effect = kPascalEffect_Summon, out->target = kPascalTarget_None; return;
    case 0x4B: case 0x4C: case 0x4D: out->effect = kPascalEffect_Kiss, out->ailment = kPascalAilment_Paralysis; return;
    case 0x54: out->effect = kPascalEffect_DrainHp; return;
    case 0x73: out->effect = kPascalEffect_Guard; return;
    default: break;
  }
  /* The voices of panic and binding hurt as well; the other songs and stares do not. */
  const bool gentle = (skill >= 0x15 && skill <= 0x1E) || (skill >= 0x40 && skill <= 0x48);
  out->effect = skill >= kStrikes ? kPascalEffect_Strike : gentle ? kPascalEffect_Ailment : kPascalEffect_Damage;
}

static bool SkillExists(int skill) {
  return skill >= 0 && (skill < kSpellEnd || (skill >= 0x40 && skill < 0x6A) || (skill >= 0x73 && skill < 0x76));
}

bool PascalSkill_Read(int skill, PascalSkill *out) {
  memset(out, 0, sizeof(*out));
  if (!SkillExists(skill)) return false;
  const uint8_t *row = Row(kSkillTable, skill, kSkillSize);
  const int kind = *RomPtr(kSkillKinds + skill), power = row[1], status = row[4] | row[5] << 8;
  out->demons_only = skill >= kSpellEnd;
  out->kind = kind < kPascalKind_Count ? (PascalKind)kind : kPascalKind_Support;
  out->target = Target(row[2]);
  if (out->target == kPascalTarget_Enemies) Counts(row[2] & 15, &out->hits_min, &out->hits_max, &out->fails);
  if (out->target == kPascalTarget_Enemy) out->hits_min = out->hits_max = 1;
  out->ailment = Ailment(status);
  out->battle = row[0] & 0x40, out->field = row[0] & 0x80;
  out->cost = PascalSkill_Cost(skill);
  Describe(skill, out);
  if (out->target >= kPascalTarget_AllEnemies || out->target == kPascalTarget_None) out->hits_min = out->hits_max = 0;
  switch (out->effect) {
    case kPascalEffect_Damage: case kPascalEffect_DrainHp:
      out->power = power, out->chance = out->ailment ? 100 : 0;
      break;
    case kPascalEffect_Strike:
      out->power = power * 50, out->chance = out->ailment ? 25 : 0;
      break;
    case kPascalEffect_Ailment: case kPascalEffect_Kiss:
      out->chance = power >= 32 ? 100 : power * 100 / 32, out->by_wisdom = true;
      break;
    default: out->ailment = kPascalAilment_None; break; /* here the word says what is cured */
  }
  return true;
}

int PascalSkill_Cost(int skill) {
  return skill >= 0 && skill < kSpellEnd ? Row(kSkillTable, skill, kSkillSize)[3] : 0;
}

static int Taken(int nibble) {
  static const int kSpecial[] = {150, 200, 250, 300, PASCAL_REFLECTS_HALF, PASCAL_REFLECTS, PASCAL_ABSORBS};
  return nibble <= 8 ? nibble * 100 / 8 : kSpecial[nibble - 9];
}

static void ReadGear(int item, PascalItem *out) {
  const uint8_t *row = Row(kGearTable, item, kGearSize);
  const int status = row[8] | row[9] << 8;
  out->men = row[0] & 0x80, out->heroine = row[0] & 0x40;
  out->law = row[0] & 1, out->neutral = row[0] & 2, out->chaos = row[0] & 4;
  for (int i = 0; i < PASCAL_STATS; i++) out->bonuses[i] = row[4 + i / 2] >> (i % 2 ? 0 : 4) & 15;
  if (item < kHeads) {
    out->power = row[1], out->hit = row[2];
    out->kind = item < kGuns ? kPascalKind_Sword : row[11] < kPascalKind_Count ? (PascalKind)row[11] : kPascalKind_Gun;
    if (item < kGuns) out->type = kPascalItem_Sword;
    else out->type = item < kBullets ? kPascalItem_Gun : kPascalItem_Bullets;
    if (item >= kBullets) out->ailment = Ailment(status), out->chance = status ? 25 : 0;
    else Counts(row[3], &out->hits_min, &out->hits_max, &out->fails);
    if (item >= kGuns && item < kBullets) out->kind = kPascalKind_Gun; /* until bullets say otherwise */
  } else {
    out->type = item < kBodies ? kPascalItem_Head : item < kArms ? kPascalItem_Body
              : item < kLegs ? kPascalItem_Arms : kPascalItem_Legs;
    out->defense = row[1], out->evasion = row[2];
    const uint8_t *guard = Row(kGuardTable, kFirstArmorGuard + (row[3] & 15), kGuardSize);
    for (int i = 0; i < kPascalKind_Count; i++) out->taken[i] = Taken(guard[i / 2] >> (i % 2 ? 0 : 4) & 15);
  }
  /* Only bullets pass their ailment on. On all else it falls on the one who puts it on. */
  if (item < kBullets || item >= kHeads) out->cursed = status != 0;
}

static void ReadUsed(int item, PascalItem *out) {
  const uint8_t *row = Row(kUseTable, item - kUsed, kUseSize);
  out->type = kPascalItem_Use;
  out->battle = row[0] & 0x40, out->field = row[0] & 0x80;
  out->target = Target(row[3]), out->kind = kPascalKind_Support;
  PascalSkill skill;
  if (PascalSkill_Read(row[2], &skill)) {
    out->skill = row[2];
    out->effect = skill.effect, out->kind = skill.kind;
    out->ailment = skill.ailment, out->chance = skill.chance, out->by_wisdom = skill.by_wisdom;
    out->target = skill.target, out->hits_min = skill.hits_min, out->hits_max = skill.hits_max;
    /* Bottled spells spread as the spell does, but a demon's breath out of a bottle reaches only one. */
    if (row[2] >= kSpellEnd) out->target = kPascalTarget_Enemy, out->hits_min = out->hits_max = 1;
    return;
  }
  switch (item) {
    case 0xB9: out->effect = kPascalEffect_Cure; break;
    case 0xBA: case 0xBB: out->effect = kPascalEffect_Revive; break;
    case 0xBC: out->effect = kPascalEffect_HealMp; break;
    case 0xBD: case 0xBE: case 0xBF: case 0xC0: case 0xC1: case 0xC2: out->effect = kPascalEffect_Stat; break;
    case 0xD4: case 0xD5: out->effect = kPascalEffect_Heal, out->target = kPascalTarget_Party; break;
    case 0xD6: out->effect = kPascalEffect_Reflect, out->target = kPascalTarget_Party; break;
    case 0xDA: case 0xDB: case 0xDC: case 0xDE: out->effect = kPascalEffect_Ward; break;
    case 0xDD: case 0xE0: out->effect = kPascalEffect_Peace; break;
    case 0xE1: out->effect = kPascalEffect_Kill, out->hits_min = out->hits_max = 1; break;
    case 0xE2: out->effect = kPascalEffect_Random; break;
    case 0xE3: out->effect = kPascalEffect_Escape, out->target = kPascalTarget_AllEnemies; break;
    default: out->effect = kPascalEffect_Heal; break;
  }
}

bool PascalItem_MaccaNow(void) { return g_ram[kFlags + (kNewWorldFlag >> 3)] >> (kNewWorldFlag & 7) & 1; }

bool PascalItem_Read(int item, PascalItem *out) {
  memset(out, 0, sizeof(*out));
  out->skill = out->trade = -1;
  if (item < 0 || item >= kItemEnd) return false;
  if (item < kUsed) {
    ReadGear(item, out);
  } else if (item < kGems) {
    ReadUsed(item, out);
  } else {
    out->type = item < kKeys ? kPascalItem_Gem : kPascalItem_Key;
    if (item < kKeys) out->trade = *RomPtr(kTradeTable + item - kGems);
  }
  /* The table is in tens of Macca. Yen are worth a tenth. */
  const uint8_t *price = Row(kPriceTable, item, kPriceSize);
  const int unit = PascalItem_MaccaNow() ? 10 : 100;
  out->buy = (price[0] | price[1] << 8) * unit;
  out->sell = (price[2] | price[3] << 8) * unit;
  return true;
}

bool PascalItem_CanWear(int item, int record) {
  if (item < 0 || item >= kUsed || record < 0 || record > 3) return false;
  const uint8_t who = *Row(kGearTable, item, kGearSize);
  const int at = kRecords + record * kRecordSize + kAlignment;
  const int alignment = g_ram[at] | g_ram[at + 1] << 8;
  const int side = alignment < 0x70 ? 1 : alignment < 0x91 ? 2 : 4;
  return (who & (record == kHeroine ? 0x40 : 0x80)) && (who & side);
}
