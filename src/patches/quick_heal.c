#include "patches/quick_heal.h"

#include <stdint.h>
#include <string.h>

#include "common_rtl.h"

enum {
  kParty = 0x0700, kPlaces = 6,         /* offsets of the members' records; negative after the last */
  kRecords = 0x1000, kRecordSize = 0x60, kOwnRecords = 0x0600, kFirstDemon = 0x0180,
  kStatus = 0x02, kId = 0x04, kLevel = 0x0A, kWisdom = 0x12, kMagic = 0x14, kLuck = 0x1A,
  kHp = 0x2E, kMaxHp = 0x30, kMp = 0x32, kMaxMp = 0x34, kSkills = 0x3E,
  kRandom = 0x0ED5, kRandomSize = 5,
  kInParty = 0x4000,
  kFallen = 0xC000, kCannotCast = 0xF160 | 0x0604,
};
enum { kSkillTable = 0x07B645, kSkillSize = 6, kUse = 0, kCost = 3, kCures = 4, kInField = 0x80, kLearned = 0x01AEDB };
enum {
  kDia = 0x2A, kDiarama = 0x2B, kDiarahan = 0x2C, kMedia = 0x2D, kMediarahan = 0x2E,
  kPenpatra = 0x30, kPenpatraCures = 0x0067, kFirstCure = 0x2F, kLastCure = 0x33, kSpells = 0x3E,
};

/* The part of the game's memory that healing changes. */
typedef struct State {
  uint8_t records[kOwnRecords];
  uint8_t random[kRandomSize];
} State;

static int Word(const uint8_t *at) { return at[0] | at[1] << 8; }
static void SetWord(uint8_t *at, int value) { at[0] = (uint8_t)value, at[1] = (uint8_t)(value >> 8); }
static int Get(const State *s, int record, int field) { return Word(&s->records[record + field]); }
static void Set(State *s, int record, int field, int value) { SetWord(&s->records[record + field], value); }

static int Members(int *out) {
  int n = 0;
  for (int i = 0; i < kPlaces; i++) {
    const int record = Word(&g_ram[kParty + 2 * i]);
    if (record >= kOwnRecords) break;
    if (record % kRecordSize == 0) out[n++] = record;
  }
  return n;
}

/* The game's random numbers, $00:9643. */
static int Random(uint8_t *r) {
  enum { kMixed = 0, kHigh = 2, kSum = 3, kLow = 4 };
  int carry = (r[kHigh] & 3) == 0 || (r[kHigh] & 3) == 3;
  const int low = r[kLow] << 1 | carry;
  const int high = r[kHigh] << 1 | (low >> 8 & 1);
  r[kLow] = (uint8_t)low, r[kHigh] = (uint8_t)high;
  int a = r[kHigh] + 0x22 + (high >> 8 & 1);
  a = (a & 0xFF) + r[kLow] + (a >> 8);
  carry = a >> 8;
  a = ((a & 0xFF) ^ 0x5A) + r[kSum] + carry;
  r[kSum] = (uint8_t)a;
  return r[kMixed] = (uint8_t)(a ^ r[kMixed]);
}

/* What a spell gives before the game adds 0 to 7 to it, $01:EFD9. Halves are rounded up where the original has a carry
 * left. */
static int Strength(const State *s, int caster, int target, int spell) {
  if (spell == kDiarahan) return Get(s, target, kMaxHp);
  const int magic = Get(s, caster, kMagic), wisdom = Get(s, caster, kWisdom);
  const int sum = (Get(s, target, kLuck) >> 2) + (magic >> 1) + (magic & 1) + (wisdom >> 2) + (wisdom >> 1 & 1);
  return spell == kDia || spell == kMedia ? sum * 2 : sum * 8;
}

static int Cures(int spell) {
  if (spell == kPenpatra) return kPenpatraCures;
  return spell >= kFirstCure && spell <= kLastCure ? Word(RomPtr(kSkillTable + spell * kSkillSize + kCures)) : 0;
}
static bool Heals(int spell) { return spell >= kDia && spell <= kMediarahan; }
static bool ForAll(int spell) { return spell == kMedia || spell == kMediarahan || spell == kPenpatra; }

/* The spells a member can cast while walking, in the order of the game's list, $01:AB0B. */
static int Known(const State *s, int record, int *out) {
  int n = 0;
  if (!(Word(&s->records[record]) & kInParty) || Get(s, record, kStatus) & kCannotCast ||
      !Get(s, record, kMaxMp)) return 0;
  if (record < kFirstDemon) {
    const int person = Get(s, record, kId) & 0x7FFF, wisdom = Get(s, record, kWisdom);
    const int list = person >= 1 && person <= 3 ? Word(RomPtr(kLearned + 2 * person)) : 0;
    const int learned = ((wisdom >> 1) + (wisdom & 1) + 2 * Get(s, record, kLevel) + Get(s, record, kMagic)) >> 3;
    for (int i = 0; list && (i == 0 || i < learned); i++) {
      const int spell = *RomPtr((kLearned & 0xFF0000) | (list + i));
      if (spell == 0xFF) break;
      if (Heals(spell) || Cures(spell)) out[n++] = spell;
    }
  } else {
    for (int i = 0; i < 3; i++) {
      const int spell = Get(s, record, kSkills + 2 * i);
      if (spell < kSpells && (Heals(spell) || Cures(spell))) out[n++] = spell;
    }
  }
  int kept = 0;
  for (int i = 0; i < n; i++)
    if (*RomPtr(kSkillTable + out[i] * kSkillSize + kUse) & kInField) out[kept++] = out[i];
  return kept;
}

/* What a spell is worth for one target: points of HP, or ailments lifted. */
static int Worth(const State *s, int caster, int target, int spell) {
  const int status = Get(s, target, kStatus);
  if (status & kFallen) return 0;
  if (!Heals(spell)) return status & Cures(spell) ? 1 : 0;
  const int missing = Get(s, target, kMaxHp) - Get(s, target, kHp), strength = Strength(s, caster, target, spell);
  if (missing <= 0) return 0;
  return missing < strength ? missing : strength;
}

static void Cast(State *s, const PascalCast *cast, const int *members, int count, PascalHealing *out) {
  Set(s, cast->caster, kMp, Get(s, cast->caster, kMp) - cast->cost);
  for (int i = 0; i < count; i++) {
    const int target = members[i];
    if ((cast->target >= 0 && target != cast->target) || !Worth(s, cast->caster, target, cast->spell)) continue;
    if (!Heals(cast->spell)) {
      Set(s, target, kStatus, Get(s, target, kStatus) & ~Cures(cast->spell));
      out->cured++;
      continue;
    }
    const int before = Get(s, target, kHp), most = Get(s, target, kMaxHp);
    int hp = before + Strength(s, cast->caster, target, cast->spell);
    if (cast->spell != kDiarahan) hp += Random(s->random) & 7;
    if (hp > most) hp = most;
    Set(s, target, kHp, hp);
    out->healed += hp - before;
  }
}

/* The next spell: ailments first, since some keep a healer from casting, then whatever heals most for its MP. A spell
 * that would mostly go to waste is only spent on somebody below three quarters, unless `waste` allows it. */
static bool Choose(const State *s, const int *members, int count, bool free, bool waste, PascalCast *best) {
  float most = 0;
  for (int c = 0; c < count; c++) {
    int spells[32];
    const int known = Known(s, members[c], spells);
    for (int k = 0; k < known; k++) {
      const int spell = spells[k], cost = *RomPtr(kSkillTable + spell * kSkillSize + kCost);
      if (cost > Get(s, members[c], kMp) && !free) continue;
      int total = 0, possible = 0;
      bool needed = waste;
      for (int t = 0; t < count; t++) {
        const int target = members[t], worth = Worth(s, members[c], target, spell);
        if (!worth) continue;
        const int full = Heals(spell) ? Strength(s, members[c], target, spell) : 1;
        const bool low = waste || Get(s, target, kHp) * 4 < Get(s, target, kMaxHp) * 3;
        if (ForAll(spell)) {
          total += worth, possible += full, needed |= low;
          continue;
        }
        const float value = (float)worth / (float)(cost ? cost : 1) + (Heals(spell) ? 0 : 1e6f);
        if ((low || worth * 2 >= full) && value > most) most = value,
            *best = (PascalCast){members[c], target, spell, cost};
      }
      const float value = (float)total / (float)(cost ? cost : 1) + (Heals(spell) ? 0 : 1e6f);
      if (total && (needed || total * 2 >= possible) && value > most) most = value,
          *best = (PascalCast){members[c], -1, spell, cost};
    }
  }
  return most > 0;
}

bool PascalQuickHeal(PascalHealing *out, bool cast) {
  static State s;
  int members[kPlaces];
  const int count = Members(members);
  memset(out, 0, sizeof(*out));
  memcpy(s.records, &g_ram[kRecords], sizeof(s.records));
  memcpy(s.random, &g_ram[kRandom], sizeof(s.random));
  while (out->count < PASCAL_MOST_CASTS && Choose(&s, members, count, false, false, &out->casts[out->count])) {
    const PascalCast *next = &out->casts[out->count++];
    Cast(&s, next, members, count, out);
    out->cost += next->cost;
  }
  PascalCast wished;
  out->more = out->count == PASCAL_MOST_CASTS && Choose(&s, members, count, false, false, &wished);
  out->short_of_mp = !out->more && Choose(&s, members, count, true, false, &wished);
  out->held_back = !out->more && !out->short_of_mp && Choose(&s, members, count, false, true, &wished);
  for (int i = 0; i < count; i++) {
    const int status = Get(&s, members[i], kStatus);
    out->fallen += (status & kFallen) != 0;
    if (status & kFallen) continue;
    out->hurt += Get(&s, members[i], kHp) < Get(&s, members[i], kMaxHp);
    out->ailing += status != 0;
  }
  if (!out->count) return false;
  if (cast) {
    memcpy(&g_ram[kRecords], s.records, sizeof(s.records));
    memcpy(&g_ram[kRandom], s.random, sizeof(s.random));
  }
  return true;
}
