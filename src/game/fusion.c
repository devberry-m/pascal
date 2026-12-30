#include "game/fusion.h"

#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "config/runtime_config.h"

/* WRAM offsets. */
enum {
  kAlignmentFraction = 0x0726, /* 65536ths of a point, under the hero's alignment */
  kInventory = 0x0780, kInventorySlots = 30, kMostOfItem = 9, /* pairs of item and count */
  kFlags = 0x07C0,
  kRecords = 0x1000, kRecordSize = 0x60, kFirstDemon = 4, kRecordCount = 16,
  kInUse = 0x00, kCondition = 0x02, kKind = 0x04, kLevel = 0x0A, kAlignment = 0x1C, /* in a record */
  kUnfit = 0xF640,             /* conditions that keep a demon out of the house */
};

/* Tables of the house in the ROM. */
enum {
  kClassStarts = 0x03ED48,   /* the first demon of each class, as words */
  kClassEnds = 0x03E74C,     /* the first demon after each class */
  kClassGroups = 0x03E7A6,
  kClassPairs = 0x03E7CE,    /* 25 by 25 classes: a class, or a rule, or an element */
  kRelatives = 0x03EBD8,     /* the four classes of each group */
  kElementMoves = 0x03ECEC,  /* four bits for each class and element: which of the steps */
  kSteps = 0x03ECE4,
  kElementPairs = 0x03EDBD,  /* eight by eight elements */
  kMessianClasses = 0x03EE90, kGaianClasses = 0x03EF16,
  kNeverMade = 0x03F003,     /* demon, and the story flag that lifts the ban */
  kNeverUsed = 0x03F07C,
  kDarkPairs = 0x03F226,     /* what two demons of one dark class make */
  kThreeGroups = 0x03F434,   /* eight by eight groups */
  kThreeClasses = 0x03F474,  /* 22 by eight */
  kOpposites = 0x03F709,     /* the element against each element */
  kGreaterPairs = 0x03F803, kGreaterTriples = 0x03F813, kLesserPairs = 0x03F82B, kLesserTriples = 0x03F83B,
  kFamousThrees = 0x03F940, kFamousTwos = 0x03F996,
  kSwordRecipes = 0x03FE84,  /* sword, demon, new sword as shown, new sword as an item */
  kSwordItems = 0x0F9166,    /* the swords as shown, and as items */
  kDemonTable = 0x07CBFA, kDemonSize = 24,
};

enum {
  kClass_Element = 0x0A, kClass_Beast = 0x12, kClass_Messian = 0x17, kClass_Gaian = 0x18, kClass_FirstDark = 0x19,
  kClass_Undead = 0x21, kClass_Foul = 0x22, kClassCount = 0x24,
  kFirstElement = 0x3E, kGreaterElement = 0x42, kCerberus = 0x8B, kNothing = 0xFFFF,
  kFirstRandom = 0x46, kLastRandom = 0xAE,
  kLaw = 0x70, kChaos = 0x90, kFlag_FixedAlignment = 0xFB,
  kFlag_DogHere = 0x19, kFlag_DogFused = 0x1B, kFlag_DogGone = 0x1C,
};

/* What the house says of a fusion before its result is weighed. */
enum {
  kSaid_Plain = 0, kSaid_Up = 2, kSaid_Up2 = 3, kSaid_Down = 4, kSaid_Chance = 5, kSaid_Nothing = 6, kSaid_Slime = 8,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static int RomByte(uint32_t at) { return *RomPtr(at); }
static int RomWord(uint32_t at) { return RomByte(at) | RomByte(at + 1) << 8; }
static bool FlagOf(const PascalFusionState *s, int flag) { return s->flags[flag >> 3 & 31] >> (flag & 7) & 1; }

/* ---- The rules ---- */

typedef struct Slot {
  int demon, class_, group, level;
} Slot;

/* One run of the rules, laid out as the game does it: it writes results over the first slots and goes round again. */
typedef struct Mix {
  const PascalFusionState *state;
  Slot slot[3];
  int demon, class_, said;
  int chance;  /* the random byte to use */
  int draws;   /* how many were asked for */
  bool refused; /* the game would draw again */
  bool broken;  /* the game reads a wrong table and makes a demon that does not exist */
} Mix;

static int LevelOf(int demon) { return RomByte(kDemonTable + (demon & 0x1FF) * kDemonSize); }

static int ClassOf(int demon) {
  int c = 0;
  while (c < kClassCount && demon >= RomByte(kClassEnds + c)) c++;
  return c;
}

static int ClassStart(int c) { return RomWord(kClassStarts + 2 * c); }

static void Fill(Slot *slot, int demon) {
  slot->demon = demon;
  slot->class_ = ClassOf(demon);
  slot->group = RomByte(kClassGroups + slot->class_);
  slot->level = LevelOf(demon);
}

static void Nothing(Mix *m) { m->demon = m->class_ = kNothing, m->said = kSaid_Nothing; }
static void Slime(Mix *m) { m->demon = PASCAL_FUSION_SLIME, m->class_ = kClass_Foul; }

/* The weakest demon of a class with at least this level, or -1. Classes run from strong to weak. */
static int Weakest(int c, int level) {
  for (int demon = ClassStart(c + 1) - 1; demon >= ClassStart(c); demon--)
    if (LevelOf(demon) >= level) return demon;
  return -1;
}

static void MakeOfClass(Mix *m, int c, int level) {
  const int demon = Weakest(c, level);
  m->class_ = c;
  m->demon = demon < 0 ? ClassStart(c) : demon;
}

/* Of the weakest in each of these classes, the one with the lowest level. */
static void MakeOfClasses(Mix *m, uint32_t classes, int count, int level) {
  int best = kNothing;
  m->demon = m->class_ = kNothing;
  for (int i = 0; i < count; i++) {
    const int c = RomByte(classes + i), demon = c == 0xFF ? -1 : Weakest(c, level);
    if (demon >= 0 && LevelOf(demon) < best) best = LevelOf(demon), m->demon = demon, m->class_ = c;
  }
}

/* One rank stronger or weaker within the class, going round at its ends. */
static void RankUp(Mix *m) {
  if (--m->demon >= ClassStart(m->class_)) return;
  m->demon = ClassStart(m->class_ + 1) - 1;
  if (!g_pascal_config.bug_fixes) m->broken |= m->class_ == 0; /* the game forgets to look up where the first class ends */
}
static void RankDown(Mix *m) {
  if (++m->demon >= ClassStart(m->class_ + 1)) m->demon = ClassStart(m->class_);
}

/* How many ranks an element moves a class: 0, 1, 2 or -1. */
static int ElementStep(int c, int element) {
  const int two = RomByte(kElementMoves + c * 4 + (element >> 1));
  return (int16_t)RomWord(kSteps + 2 * (element & 1 ? two & 15 : two >> 4));
}

static bool IsListed(const Mix *m, uint32_t table, int demon) {
  for (; RomByte(table) != 0xFF; table += 2)
    if (RomByte(table) == demon) return !RomByte(table + 1) || !FlagOf(m->state, RomByte(table + 1));
  return false;
}

static bool Holds(const Mix *m, int count, int demon) {
  for (int i = 0; i < count; i++) if (m->slot[i].demon == demon) return true;
  return false;
}

/* A few demons come from an exact set only. */
static bool IsFamous(Mix *m, int count) {
  for (uint32_t row = count == 2 ? kFamousTwos : kFamousThrees; RomByte(row) != 0xFF; row += count + 1) {
    int found = 0;
    while (found < count && Holds(m, count, RomByte(row + found))) found++;
    if (found < count) continue;
    m->demon = RomByte(row + count);
    m->class_ = ClassOf(m->demon);
    return true;
  }
  return false;
}

static int Draw(Mix *m) {
  m->draws++;
  return m->chance & 0xFF;
}

static void MixTwoDark(Mix *m) {
  const Slot a = m->slot[0], b = m->slot[1];
  if (a.class_ != b.class_) { /* the stronger loses a rank */
    const Slot *strong = a.level < b.level ? &b : &a;
    m->demon = strong->demon, m->class_ = strong->class_;
    RankDown(m);
    return;
  }
  const int c = RomByte(kDarkPairs + a.class_ - kClass_FirstDark);
  if (c != 0xFF) {
    MakeOfClass(m, c, (a.level + b.level) / 2 + 2);
    return;
  }
  m->demon = (a.demon < b.demon ? a.demon : b.demon) + 1, m->class_ = a.class_;
  if (m->demon == ClassStart(kClass_FirstDark + 1)) m->demon = ClassStart(kClass_FirstDark);
}

static void MixWithDark(Mix *m) {
  if (Holds(m, 2, PASCAL_FUSION_SLIME)) { /* a slime changes nothing */
    const Slot *other = &m->slot[m->slot[0].demon == PASCAL_FUSION_SLIME];
    m->demon = other->demon, m->class_ = other->class_, m->said = kSaid_Slime;
    return;
  }
  const bool first = m->slot[0].class_ >= kClass_FirstDark;
  if (first && m->slot[1].class_ >= kClass_FirstDark) {
    MixTwoDark(m);
    return;
  }
  /* Only when the levels add up to a multiple of 3 or 7 is the stronger raised a rank. */
  const Slot *dark = &m->slot[!first], *other = &m->slot[first];
  const bool stronger = dark->level >= other->level;
  if ((dark->level + other->level) % (stronger ? 3 : 7)) {
    Slime(m);
    return;
  }
  m->demon = (stronger ? dark : other)->demon, m->class_ = (stronger ? dark : other)->class_;
  RankUp(m);
}

/* A demon with a Messian or a Gaian. */
static void MixByChance(Mix *m, int human, uint32_t classes) {
  int count = 0;
  while (RomByte(classes + count) != 0xFF) count++;
  const int level = m->slot[m->slot[0].class_ == human].level / 2;
  MakeOfClasses(m, classes, count, level + (Draw(m) & 31));
  if (g_pascal_config.bug_fixes) m->refused = m->demon == kNothing || IsListed(m, kNeverMade, m->demon);
  m->said = kSaid_Chance;
}

/* A random church fusion can ask for a level above every class in its pool, or land on a banned
 * demon. Use the other bytes of the random state to choose among valid draws, including repeated results.
 * This is bounded even if every demon is banned. The game still checks for a match with a parent. */
int PascalFusion_Redraw(int a, int b, uint16_t roll, int *race, int *level) {
  PascalFusionState state;
  PascalFusion_ReadState(&state);
  Mix m = {.state = &state};
  Fill(&m.slot[0], a);
  Fill(&m.slot[1], b);
  const bool messian = m.slot[0].class_ == kClass_Messian || m.slot[1].class_ == kClass_Messian;
  int choices[32], count = 0;
  for (m.chance = 0; m.chance < 32; m.chance++) {
    if (messian) MixByChance(&m, kClass_Messian, kMessianClasses);
    else MixByChance(&m, kClass_Gaian, kGaianClasses);
    if (!m.refused) choices[count++] = m.demon;
  }
  const int demon = count ? choices[(roll * count) >> 16] : PASCAL_FUSION_SLIME;
  *race = ClassOf(demon);
  *level = LevelOf(demon);
  return demon;
}

static void MixTwo(Mix *m) {
  const int a = m->slot[0].demon, b = m->slot[1].demon;
  m->said = kSaid_Plain;
  if (a == PASCAL_FUSION_DOG || b == PASCAL_FUSION_DOG) {
    m->demon = kCerberus, m->class_ = kClass_Beast;
    if (a == kCerberus || b == kCerberus) Slime(m);
    return;
  }
  if (IsListed(m, kNeverUsed, a) || IsListed(m, kNeverUsed, b)) {
    Nothing(m);
    return;
  }
  const int class_a = m->slot[0].class_, class_b = m->slot[1].class_, sum = m->slot[0].level + m->slot[1].level;
  if (IsFamous(m, 2)) {
    /* it has filled in the result */
  } else if (a == b) {
    Slime(m);
  } else if (class_a >= kClass_FirstDark || class_b >= kClass_FirstDark) {
    MixWithDark(m);
  } else {
    const int rule = RomByte(kClassPairs + class_a * 25 + class_b);
    if (rule == 0xFF) {
      Nothing(m);
    } else if (rule == 0x40) { /* relatives */
      MakeOfClasses(m, kRelatives + m->slot[0].group * 4, 4, sum / 2 + 3);
    } else if (rule == 0x41) { /* an element and a demon */
      const bool first = class_a == kClass_Element;
      const int step = ElementStep(first ? class_b : class_a, (first ? a : b) - kFirstElement);
      m->demon = first ? b : a, m->class_ = first ? class_b : class_a;
      if (!step) {
        m->demon = m->class_ = kNothing;
      } else if (step < 0) {
        RankDown(m), m->said = kSaid_Down;
      } else {
        for (int i = 0; i < step; i++) RankUp(m);
        m->said = step == 1 ? kSaid_Up : kSaid_Up2;
      }
    } else if (rule == 0x42) { /* two elements */
      m->demon = RomByte(kElementPairs + (b - kFirstElement) * 8 + a - kFirstElement);
      /* As the game counts, the first demon of a class falls into the class before. */
      m->class_ = 0;
      while (m->class_ + 1 < kClassCount && ClassStart(m->class_ + 1) < m->demon + !!g_pascal_config.bug_fixes)
        m->class_++;
    } else if (rule == 0x43) {
      MixByChance(m, kClass_Messian, kMessianClasses);
    } else if (rule == 0x44) {
      MixByChance(m, kClass_Gaian, kGaianClasses);
    } else if (rule & 0x80) {
      m->demon = (rule & 15) + kFirstElement, m->class_ = kClass_Element;
    } else {
      MakeOfClass(m, rule, sum / 2 + 2);
    }
  }
  if (IsListed(m, kNeverMade, m->demon)) Nothing(m);
  if (m->said == kSaid_Slime) m->said = kSaid_Plain;
  else if (m->demon == a || m->demon == b) Slime(m);
}

/* Fuses the first two slots, then what they make (raised a rank, if asked) with the third. */
static bool MixInTurn(Mix *m, bool raise) {
  MixTwo(m);
  if (m->demon == kNothing) return false;
  if (raise) RankUp(m);
  Fill(&m->slot[0], m->demon);
  m->slot[1] = m->slot[2];
  MixTwo(m);
  return m->demon != kNothing;
}

static void Swap(Mix *m, int a, int b) {
  const Slot kept = m->slot[a];
  m->slot[a] = m->slot[b], m->slot[b] = kept;
}

/* Of two alike in level, the one of the later class goes first; two of one class trade places. */
static bool OutOfOrder(const Slot *a, const Slot *b) {
  return a->level != b->level ? a->level > b->level : b->class_ >= a->class_;
}

static void SortByLevel(Mix *m) {
  if (OutOfOrder(&m->slot[0], &m->slot[1])) Swap(m, 0, 1);
  if (OutOfOrder(&m->slot[0], &m->slot[2])) Swap(m, 0, 2);
  if (OutOfOrder(&m->slot[1], &m->slot[2])) Swap(m, 1, 2);
}

static void MixThreeDemons(Mix *m) {
  int bonus = 8, sum = 0; /* ranks above the average level, less for every dark demon */
  for (int i = 0; i < 3; i++) bonus -= m->slot[i].class_ >= kClass_FirstDark ? 4 : 0, sum += m->slot[i].level;
  SortByLevel(m);
  const Slot *s = m->slot;
  if (s[0].group >= 8 || s[1].group >= 8) {
    Slime(m);
    return;
  }
  const int pair = RomByte(kThreeGroups + s[0].group * 8 + s[1].group);
  if (pair == 0xFF) { /* the two weakest are of one group */
    if (MixInTurn(m, false)) RankUp(m);
    else Nothing(m);
    return;
  }
  if (s[2].group >= 8) {
    Slime(m);
    return;
  }
  const int c = RomByte(kThreeClasses + s[2].group * 22 + pair);
  if (c != 0xFF) {
    MakeOfClass(m, c, sum / 3 + bonus);
    return;
  }
  m->demon = Draw(m); /* any of the demons in the middle of the table */
  m->class_ = ClassOf(m->demon);
  m->said = kSaid_Chance;
  m->refused = m->demon < kFirstRandom || m->demon > kLastRandom || IsListed(m, kNeverMade, m->demon);
}

static void MixTwoElements(Mix *m) {
  if (m->slot[2].class_ == kClass_Element) Swap(m, m->slot[1].class_ == kClass_Element ? 0 : 1, 2);
  const int a = m->slot[0].demon - kFirstElement, b = m->slot[1].demon - kFirstElement;
  const Slot other = m->slot[2];
  if (RomByte(kOpposites + a) != m->slot[1].demon) {
    MixTwo(m);
    m->demon--;
    Fill(&m->slot[0], m->demon);
    m->slot[1] = other;
    MixTwo(m);
    return;
  }
  /* Opposites move the third demon by their steps together, and then one up. */
  if (other.class_ >= kClass_FirstDark) {
    Nothing(m);
    return;
  }
  const int step = ElementStep(other.class_, a) + ElementStep(other.class_, b);
  if (!step) {
    Slime(m);
    return;
  }
  m->demon = other.demon, m->class_ = other.class_;
  for (int i = 0; i < step; i++) RankUp(m);
  for (int i = 0; i > step; i--) RankDown(m);
  RankUp(m);
}

static void MixThreeElements(Mix *m) {
  SortByLevel(m);
  const bool greater = m->slot[0].demon >= kGreaterElement;
  if (greater && m->slot[2].demon < kGreaterElement) {
    if (m->slot[1].demon < kGreaterElement) Swap(m, 0, 2);
    if (MixInTurn(m, false)) RankUp(m);
    else Nothing(m);
    return;
  }
  const int first = greater ? kGreaterElement : kFirstElement;
  const uint32_t pairs = greater ? kGreaterPairs : kLesserPairs, triples = greater ? kGreaterTriples : kLesserTriples;
  const int pair = RomByte(pairs + (m->slot[0].demon - first) * 4 + m->slot[1].demon - first);
  m->demon = RomByte(triples + pair * 4 + m->slot[2].demon - first);
  m->class_ = ClassOf(m->demon);
}

static void MixThree(Mix *m) {
  const int ids[3] = {m->slot[0].demon, m->slot[1].demon, m->slot[2].demon};
  int elements = 0, undead = 0;
  bool strange = false, human = false, banned = false;
  m->said = kSaid_Plain;
  if (Holds(m, 3, PASCAL_FUSION_DOG)) {
    m->demon = kCerberus, m->class_ = kClass_Beast;
    if (Holds(m, 3, kCerberus)) Slime(m);
    return;
  }
  for (int i = 0; i < 3; i++) {
    const Slot *s = &m->slot[i];
    elements += s->class_ == kClass_Element;
    undead += s->demon > ClassStart(kClass_Undead) && s->demon < ClassStart(kClass_Undead + 1);
    strange |= s->group > 8;
    human |= s->class_ == kClass_Messian || s->class_ == kClass_Gaian;
    banned |= IsListed(m, kNeverUsed, s->demon);
  }
  if (banned) {
    Nothing(m);
    return;
  }
  if (undead == 3) m->demon = ClassStart(kClass_Undead), m->class_ = kClass_Undead;
  else if (IsFamous(m, 3)) {}
  else if (strange) Slime(m);
  else if (human) Nothing(m);
  else if (elements == 0) MixThreeDemons(m);
  else if (elements == 2) MixTwoElements(m);
  else if (elements == 3) MixThreeElements(m);
  else {
    if (m->slot[2].class_ != kClass_Element) Swap(m, m->slot[1].class_ == kClass_Element ? 1 : 0, 2);
    if (!MixInTurn(m, true)) Nothing(m);
  }
  if (IsListed(m, kNeverMade, m->demon)) Nothing(m);
  if (m->demon == ids[0] || m->demon == ids[1] || m->demon == ids[2]) Slime(m);
}

/* ---- Results ---- */

void PascalFusion_ReadState(PascalFusionState *state) {
  memcpy(state->flags, g_ram + kFlags, sizeof(state->flags));
  state->hero_level = Word(kRecords + kLevel);
  state->hero_alignment = Word(kRecords + kAlignment);
  state->alignment_fraction = Word(kAlignmentFraction);
  memset(state->twins, 0, sizeof(state->twins));
  for (int i = kFirstDemon; i < kRecordCount; i++) {
    const int at = kRecords + i * kRecordSize;
    if (Word(at + kInUse) & 0x8000 && Word(at + kKind) < 256) state->twins[Word(at + kKind)] = true;
  }
}

static const PascalFusionState *Now(const PascalFusionState *state, PascalFusionState *now) {
  if (state) return state;
  PascalFusion_ReadState(now);
  return now;
}

static bool CanStand(int demon) { return (demon >= 0 && demon < 0xFF) || demon == PASCAL_FUSION_DOG; }

/* Runs the rules for two or three demons; c is -1 for two. */
static void Run(const PascalFusionState *state, int a, int b, int c, int chance, Mix *m) {
  memset(m, 0, sizeof(*m));
  m->state = state, m->chance = chance;
  Fill(&m->slot[0], a), Fill(&m->slot[1], b);
  if (c >= 0) Fill(&m->slot[2], c), MixThree(m);
  else MixTwo(m);
  if (m->broken || m->demon > 0xFF) Nothing(m);
}

static int AlignmentMove(const PascalFusionState *state, int alignment) {
  if (FlagOf(state, kFlag_FixedAlignment)) return 0;
  const int limit = (g_pascal_config.bug_fixes ? state->hero_alignment : state->alignment_fraction) & 0xFF;
  if (alignment < kLaw) return limit == 0 ? 0 : -1;
  if (alignment >= kChaos) return limit == 0xFF ? 0 : 1;
  return 0;
}

static void Clear(PascalFusionResult *out) {
  *out = (PascalFusionResult){.demon = -1, .demon_class = -1, .item = -1};
}

/* What the house and the hero think of this demon, made of these. */
static void Weigh(const PascalFusionState *state, const int *from, int demon, int class_, int said,
                  PascalFusionResult *out) {
  PascalFusionFigures figures;
  PascalFusion_Figures(demon, &figures);
  bool given = false, dog = false, slime = false;
  for (int i = 0; i < 3; i++) {
    given |= from[i] == demon; /* a slime gives back the other demon */
    dog |= from[i] == PASCAL_FUSION_DOG;
    slime |= from[2] < 0 && from[i] == PASCAL_FUSION_SLIME;
  }
  if (class_ > kClassCount) class_ = ClassOf(demon); /* the game forgets the class of two Vile Gods' child */
  out->demon = demon, out->demon_class = class_, out->level = figures.level;
  const bool two = from[2] < 0;
  out->kind = demon == PASCAL_FUSION_SLIME                     ? kPascalFusion_Slime
              : two && (said == kSaid_Up || said == kSaid_Up2) ? kPascalFusion_RankUp
              : two && said == kSaid_Down                      ? kPascalFusion_RankDown
              : class_ >= kClass_FirstDark                     ? kPascalFusion_Dark
              : class_ == kClass_Element                       ? kPascalFusion_Element
                                                               : kPascalFusion_Normal;
  /* The dog becomes Cerberus whatever the hero's level is. */
  out->too_strong = state->hero_level < figures.level && !(dog && demon == kCerberus);
  out->twin = state->twins[demon] && !given && !slime;
  out->opposed = (state->hero_alignment < kLaw && figures.alignment >= kChaos) ||
                 (state->hero_alignment >= kChaos && figures.alignment < kLaw);
  out->allowed = !out->too_strong && !out->twin;
  out->alignment = AlignmentMove(state, figures.alignment);
}

/* from: two demons and -1, or three. */
static bool Judge(const PascalFusionState *state, const int *from, PascalFusionResult *out) {
  Clear(out);
  if (!CanStand(from[0]) || !CanStand(from[1]) || (from[2] != -1 && !CanStand(from[2]))) return false;
  Mix m;
  Run(state, from[0], from[1], from[2], 0, &m);
  if (m.broken) out->kind = kPascalFusion_Broken;
  else if (m.draws) out->kind = kPascalFusion_Unknown, out->allowed = true;
  else if (m.demon != kNothing) Weigh(state, from, m.demon, m.class_, m.said, out);
  return out->kind != kPascalFusion_Impossible;
}

bool PascalFusion_Two(const PascalFusionState *state, int a, int b, PascalFusionResult *out) {
  PascalFusionState now;
  return Judge(Now(state, &now), (int[]){a, b, -1}, out);
}

bool PascalFusion_Three(const PascalFusionState *state, int a, int b, int c, PascalFusionResult *out) {
  PascalFusionState now;
  return Judge(Now(state, &now), (int[]){a, b, c < 0 ? kNothing : c}, out);
}

int PascalFusion_Outcomes(const PascalFusionState *state, int a, int b, int c, PascalFusionOutcome *out, int max) {
  PascalFusionState now;
  uint16_t times[256] = {0};
  int total = 0, count = 0;
  state = Now(state, &now);
  if (!CanStand(a) || !CanStand(b) || (c != -1 && !CanStand(c))) return 0;
  for (int chance = 0; chance < 256; chance++) {
    Mix m;
    Run(state, a, b, c, chance, &m);
    if (!m.refused) {
      total++;
      if (m.demon != kNothing) times[m.demon]++;
    }
    if (!m.draws) break;
  }
  while (count < max) {
    int best = 0;
    for (int i = 1; i < 256; i++) if (times[i] > times[best]) best = i;
    if (!times[best]) break;
    const int permille = (times[best] * 1000 + total / 2) / total;
    out[count++] = (PascalFusionOutcome){best, permille ? permille : 1};
    times[best] = 0;
  }
  return count;
}

bool PascalFusion_Figures(int demon, PascalFusionFigures *out) {
  memset(out, 0, sizeof(*out));
  if (demon < 0 || demon >= 0x136) return false;
  /* Level, then health and magic points as words, six stats, the alignment; the skills are the 17th to 19th byte. */
  const uint8_t *d = RomPtr(kDemonTable + demon * kDemonSize);
  out->level = d[0], out->hp = d[1] | d[2] << 8, out->mp = d[3] | d[4] << 8, out->alignment = d[11];
  for (int i = 0; i < 6; i++) out->stats[i] = d[5 + i];
  for (int i = 0; i < 3; i++) out->skills[i] = d[16 + i];
  /* The game divides by shifting and then adds the last bit shifted out. */
  const int strength = d[5], intelligence = d[6], magic = d[7], vitality = d[8], speed = d[9];
  const int quarter = (strength >> 2) + (strength >> 1 & 1), eighth = (intelligence >> 3) + (intelligence >> 2 & 1);
  out->power = 3 * strength + (vitality >> 2) + (vitality >> 1 & 1) + (d[0] >= 20 ? d[0] - 19 : 0);
  out->accuracy = quarter + speed;
  out->defense = 2 * vitality + quarter + (d[0] >= 20 ? d[0] / 2 - 9 : 0);
  out->evasion = eighth + speed;
  out->magic_power = eighth + magic;
  out->magic_effect = (magic >> 3) + (magic >> 2 & 1) + intelligence;
  return true;
}

/* ---- Swords ---- */

/* Whether the bag has room for the new sword once the old one is given away. */
static bool HasRoom(int old, int item) {
  bool gone = false;
  for (int i = 0; i < kInventorySlots; i++) {
    const uint8_t *slot = g_ram + kInventory + 2 * i;
    if (slot[0] == item && slot[1] != kMostOfItem) return true;
    if (!slot[1]) return true;
    if (!gone && slot[0] == old) gone = true;
    else continue;
    if (slot[1] == 1) return true;
  }
  return false;
}

/* The house shows swords as if they were demons of a class of their own; -1 for any it does not take. */
static int SwordOfItem(int item) {
  for (uint32_t at = kSwordItems; RomByte(at) != 0xFF; at += 2)
    if (RomByte(at + 1) == item) return 0x100 | RomByte(at);
  return -1;
}
static int ItemOfSword(int sword) {
  for (uint32_t at = kSwordItems; RomByte(at) != 0xFF; at += 2)
    if ((0x100 | RomByte(at)) == sword) return RomByte(at + 1);
  return -1;
}

bool PascalFusion_Sword(int demon, int item, PascalFusionResult *out) {
  Clear(out);
  const int sword = SwordOfItem(item);
  for (uint32_t at = kSwordRecipes; sword >= 0 && RomWord(at) != kNothing; at += 8)
    if (RomWord(at) == sword && RomWord(at + 2) == demon) {
      out->kind = kPascalFusion_Item, out->item = RomWord(at + 6);
      out->allowed = HasRoom(item, out->item);
      return true;
    }
  return false;
}

int PascalFusion_Swords(PascalFusionSword *out, int max) {
  int count = 0;
  for (uint32_t at = kSwordRecipes; RomWord(at) != kNothing && count < max; at += 8) {
    const PascalFusionSword sword = {ItemOfSword(RomWord(at)), RomWord(at + 2), RomWord(at + 6)};
    if (sword.item >= 0) out[count++] = sword; /* the others start from swords the house does not know */
  }
  return count;
}

/* ---- The screens ---- */

enum {
  kTextPointer = 0x00C0,  /* where the script stands, 24 bits */
  kTaskBank = 0x1901, kTaskAddress = 0x190E, kWaitForList = 0x02C90C,
  kListRow = 0x09F3, kListKind = 0x09F4,
  kRowDemons = 0x098C, kRowRecords = 0x0C13, kRowCount = 0x0B5F,
  kPlaces = 0x0A3B,       /* how many demons are to be chosen */
  kPickedCount = 0x0B3C,
  kRowSaid = 0x0B61,      /* two bytes a row, once a row would complete the fusion */
  kPickedRecords = 0x0C05, kPickedDemons = 0x0C2B,
  kSword = 0x0BED, kSwordDemon = 0x0BEF,
  kMade = 0x0C0B, kMadeClass = 0x0C0D, kSaid = 0x0C11,
};

/* The parts of the house's script. */
enum {
  kScript_Two = 0x09EF1D, kScript_Three = 0x09EF27, kScript_Sword = 0x09F02F, /* choosing */
  kScript_Result = 0x09EF49, kScript_Confirm = 0x09EF63, kScript_ConfirmEnd = 0x09EF76,
  kScript_Opposed = 0x09EFDE, kScript_OpposedEnd = 0x09F007,
  kScript_ConfirmSword = 0x09F030, kScript_ConfirmSwordEnd = 0x09F043,
};

static int RecordAt(int at) {
  const int record = Word(at) / kRecordSize;
  return Word(at) % kRecordSize == 0 && record >= kFirstDemon && record < kRecordCount ? record : -1;
}

/* The demons taken so far; for a sword, the sword and then the demon. */
static void ReadPicked(PascalFusionScreen *s) {
  for (int i = 0; i < s->picked_count; i++) {
    PascalFusionRow *p = &s->picked[i];
    p->demon = Word(kPickedDemons + 2 * i), p->record = RecordAt(kPickedRecords + 2 * i);
    if (s->demons == 1) p->demon = i ? Word(kSwordDemon) : ItemOfSword(Word(kSword)), p->record = -1;
    if (p->demon >= PASCAL_FUSION_VASE) p->record = -1;
    else if (s->demons == 1 && i)
      for (int j = 0; j < s->row_count; j++) if (s->rows[j].demon == p->demon) p->record = s->rows[j].record;
  }
}

bool PascalFusion_ScreenRow(const PascalFusionScreen *s, int row, PascalFusionResult *out) {
  Clear(out);
  if (row < 0 || row >= s->row_count || s->stage > kPascalFusionStage_Third) return false;
  const int demon = s->rows[row].demon;
  if (s->demons == 1) return s->picked_count == 1 && PascalFusion_Sword(demon, s->picked[0].demon, out);
  if (s->picked_count + 1 != s->demons) return false;
  PascalFusionState now;
  PascalFusion_ReadState(&now);
  if (!Judge(&now, (int[]){s->picked[0].demon, s->demons == 3 ? s->picked[1].demon : demon,
                           s->demons == 3 ? demon : -1}, out)) return false;
  /* With chance the house draws once to fill its list, and refuses a pair that drew a banned demon. */
  if (out->kind == kPascalFusion_Unknown) out->allowed = g_ram[kRowSaid + 2 * row] != kSaid_Nothing;
  return true;
}

static int Script(void) { return Word(kTextPointer) | g_ram[kTextPointer + 2] << 16; }
static bool Choosing(int script) { return script == kScript_Two || script == kScript_Three || script == kScript_Sword; }

bool PascalFusion_Opens(bool *choosing) {
  *choosing = Choosing(Script());
  return Script() >= kScript_Two && Script() < kScript_ConfirmSwordEnd;
}

static bool CanFuse(int record) {
  const int at = kRecords + record * kRecordSize;
  return Word(at + kInUse) & 0x8000 && !(Word(at + kCondition) & kUnfit) && Word(at + kKind) < 0xFF;
}

/* While the game still writes a list its rows are known already. Before that the rows of an earlier list are still
 * there: this one has every demon that has not been picked. */
static bool RowsReady(int count) {
  int listed = g_ram[kPickedCount], all = 0;
  for (int i = 0; i < count; i++) {
    const int demon = Word(kRowDemons + 2 * i), record = RecordAt(kRowRecords + 2 * i);
    if (demon >= PASCAL_FUSION_VASE) continue;
    if (record < 0 || !CanFuse(record) || Word(kRecords + record * kRecordSize + kKind) != demon) return false;
    listed++;
  }
  for (int i = kFirstDemon; i < kRecordCount; i++) all += CanFuse(i);
  return count > 0 && listed == all;
}

bool PascalFusion_Screen(PascalFusionScreen *s) {
  memset(s, 0, sizeof(*s));
  Clear(&s->result);
  s->cursor = -1;
  const int script = Script();
  bool choosing;
  if (!PascalFusion_Opens(&choosing)) return false;
  const bool sword = script >= kScript_Sword;
  const int count = g_ram[kRowCount];
  if (count > PASCAL_FUSION_STOCK) return false;
  s->demons = sword ? 1 : g_ram[kPlaces];
  if (s->demons < 1 || s->demons > 3) return false;
  s->row_count = count;
  if (choosing) {
    const bool waits = (Word(kTaskAddress) | g_ram[kTaskBank] << 16) == kWaitForList;
    if (!waits && (sword || !RowsReady(count))) return false;
    const int kind = g_ram[kListKind], row = waits ? g_ram[kListRow] : 0;
    s->picked_count = !waits ? g_ram[kPickedCount] : kind == 2 ? 0 : kind == 8 ? 1 : kind == 9 ? 2 : 3;
    s->stage = (PascalFusionStage)s->picked_count;
    if (s->picked_count >= (sword ? 2 : s->demons) || row >= count) return false;
    s->cursor = row, s->waits = waits;
  } else {
    s->stage = sword || script >= kScript_Opposed                                ? kPascalFusionStage_Confirm
               : script >= kScript_Confirm && script < kScript_ConfirmEnd ? kPascalFusionStage_Confirm
               : script >= kScript_Result && script < kScript_Confirm     ? kPascalFusionStage_Result
                                                                          : kPascalFusionStage_First;
    if (s->stage == kPascalFusionStage_First || (script >= kScript_OpposedEnd && !sword)) return false;
    if (!sword && g_ram[kPickedCount] != s->demons) return false;
    s->picked_count = sword ? 2 : s->demons;
  }
  for (int i = 0; i < count; i++) {
    PascalFusionRow *r = &s->rows[i];
    r->demon = Word(kRowDemons + 2 * i), r->record = RecordAt(kRowRecords + 2 * i);
    if (sword && s->stage == kPascalFusionStage_First) r->demon = ItemOfSword(r->demon), r->record = -1;
    else if (r->demon >= PASCAL_FUSION_VASE) r->record = -1;
  }
  ReadPicked(s);
  if (choosing) {
    s->complete = s->picked_count + 1 == (sword ? 2 : s->demons);
    if (s->complete) PascalFusion_ScreenRow(s, s->cursor, &s->result);
    return true;
  }
  s->complete = true;
  if (sword) {
    PascalFusion_Sword(s->picked[1].demon, s->picked[0].demon, &s->result);
  } else if (Word(kMade) > 0xFF) {
    s->result.kind = kPascalFusion_Broken;
  } else { /* the house has decided, also where chance had a part */
    PascalFusionState now;
    PascalFusion_ReadState(&now);
    Weigh(&now, (int[]){s->picked[0].demon, s->picked[1].demon, s->demons == 3 ? s->picked[2].demon : -1}, Word(kMade),
          Word(kMadeClass), Word(kSaid), &s->result);
  }
  return true;
}

/* ---- Plans ---- */

typedef struct Stock {
  PascalFusionRow rows[PASCAL_FUSION_STOCK];
  int count;
} Stock;

/* The demons the house would offer: alive and well, and the dog while it is with the hero. */
static void ReadStock(const PascalFusionState *state, Stock *stock) {
  stock->count = 0;
  for (int i = kFirstDemon; i < kRecordCount; i++) {
    if (CanFuse(i)) stock->rows[stock->count++] = (PascalFusionRow){Word(kRecords + i * kRecordSize + kKind), i};
  }
  if (FlagOf(state, kFlag_DogHere) && !FlagOf(state, kFlag_DogFused) && !FlagOf(state, kFlag_DogGone))
    stock->rows[stock->count++] = (PascalFusionRow){PASCAL_FUSION_DOG, -1};
}

static int CostOf(const PascalFusionPlan *plan) {
  int cost = plan->demons[2] < 0 ? 0 : 1000;
  for (int i = 0; i < 3; i++) if (plan->demons[i] >= 0) cost += LevelOf(plan->demons[i]);
  return plan->result.allowed ? cost : cost + 10000;
}

typedef struct Planner {
  PascalFusionPlan *plans;
  int count, max, only; /* the one demon wanted, or -1 for one plan for each */
} Planner;

static void Offer(Planner *p, const PascalFusionPlan *plan) {
  const int made = plan->result.demon, cost = CostOf(plan);
  int at = 0, ways = 1;
  if (p->only < 0)
    for (int i = 0; i < p->count; i++) {
      if (p->plans[i].result.demon != made) continue;
      p->plans[i].ways++;
      if (CostOf(&p->plans[i]) <= cost) return;
      ways = p->plans[i].ways;
      memmove(&p->plans[i], &p->plans[i + 1], (size_t)(--p->count - i) * sizeof(*plan));
      break;
    }
  for (; at < p->count; at++) {
    const PascalFusionPlan *other = &p->plans[at];
    if (p->only >= 0 ? CostOf(other) > cost
                     : other->result.level != plan->result.level ? other->result.level > plan->result.level
                                                                 : other->result.demon > made) break;
  }
  if (at >= p->max) return;
  if (p->count == p->max) p->count--;
  memmove(&p->plans[at + 1], &p->plans[at], (size_t)(p->count++ - at) * sizeof(*plan));
  p->plans[at] = *plan;
  p->plans[at].ways = ways;
}

static int MakePlans(PascalFusionPlan *plans, int max, int only) {
  static const uint8_t kOrders[6][3] = {{0, 1, 2}, {1, 0, 2}, {0, 2, 1}, {2, 0, 1}, {1, 2, 0}, {2, 1, 0}};
  PascalFusionState state;
  Stock stock;
  Planner planner = {plans, 0, max, only};
  PascalFusion_ReadState(&state);
  ReadStock(&state, &stock);
  for (int a = 0; a < stock.count; a++)
    for (int b = a + 1; b < stock.count; b++)
      for (int c = b; c < stock.count; c++) {
        const bool two = c == b; /* first the pair alone, then with each third */
        const PascalFusionRow *set[3] = {&stock.rows[a], &stock.rows[b], &stock.rows[c]};
        int made[6];
        for (int order = 0; order < (two ? 2 : 6); order++) {
          PascalFusionPlan plan = {.records = {-1, -1, -1}, .demons = {-1, -1, -1}};
          for (int i = 0; i < (two ? 2 : 3); i++) {
            const PascalFusionRow *row = set[kOrders[order][i]];
            plan.records[i] = row->record, plan.demons[i] = row->demon;
          }
          Judge(&state, plan.demons, &plan.result);
          made[order] = plan.result.demon;
          bool known = made[order] < 0 || (only >= 0 && made[order] != only);
          for (int i = 0; i < 3; i++) known |= plan.demons[i] == made[order]; /* a slime gives back the other */
          for (int i = 0; i < order; i++) known |= made[i] == made[order];
          if (!known) Offer(&planner, &plan);
        }
      }
  return planner.count;
}

int PascalFusion_Plan(PascalFusionPlan *plans, int max) { return max > 0 ? MakePlans(plans, max, -1) : 0; }

int PascalFusion_Ways(int demon, PascalFusionPlan *plans, int max) {
  return max > 0 && demon >= 0 ? MakePlans(plans, max, demon) : 0;
}

/* What every pair makes, worked out again only when the story lifts a ban. */
static const uint8_t (*AllPairs(void))[256] {
  static uint8_t made[256][256];
  static uint32_t made_for;
  static bool ready;
  PascalFusionState state;
  PascalFusion_ReadState(&state);
  uint32_t bans = 0;
  for (uint32_t at = kNeverMade; RomByte(at) != 0xFF; at += 2)
    if (RomByte(at + 1)) bans = bans << 1 | FlagOf(&state, RomByte(at + 1));
  for (uint32_t at = kNeverUsed; RomByte(at) != 0xFF; at += 2)
    if (RomByte(at + 1)) bans = bans << 1 | FlagOf(&state, RomByte(at + 1));
  bans = bans << 1 | (g_pascal_config.bug_fixes != 0);
  if (ready && bans == made_for) return made;
  for (int a = 0; a < 256; a++)
    for (int b = 0; b < 256; b++) {
      made[a][b] = 0xFF;
      if (a == b || !CanStand(a) || !CanStand(b)) continue;
      Mix m;
      Run(&state, a, b, -1, 0, &m);
      if (!m.draws && m.demon != kNothing && m.demon != a && m.demon != b) made[a][b] = (uint8_t)m.demon;
    }
  ready = true, made_for = bans;
  return made;
}

int PascalFusion_Recipes(int demon, PascalFusionPair *pairs, int max) {
  if (demon < 0 || demon >= 0xFF) return 0;
  const uint8_t (*made)[256] = AllPairs();
  int count = 0;
  for (int a = 0; a < 0xFF; a++)
    for (int b = 0; b < 0xFF; b++) {
      if (made[a][b] != demon) continue;
      const bool either = made[b][a] == demon;
      if (either && (LevelOf(a) > LevelOf(b) || (LevelOf(a) == LevelOf(b) && a > b))) continue; /* listed as b, a */
      const PascalFusionPair pair = {a, b, !either, LevelOf(a) + LevelOf(b)};
      int at = count;
      while (at > 0 && pairs[at - 1].levels > pair.levels) at--;
      if (at >= max) continue;
      if (count == max) count--;
      memmove(&pairs[at + 1], &pairs[at], (size_t)(count++ - at) * sizeof(pair));
      pairs[at] = pair;
    }
  return count;
}
