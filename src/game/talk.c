#include "game/talk.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "patches/run.h"

/* ROM tables. */
enum {
  kDemonTable = 0x07CBFA, kDemonSize = 24, kDemons = 255,
  kRaceEnds = 0x03E74C, kRaces = 36,
  kScriptBank = 0x0A0000, kGroups = 0x0A8000,      /* the talk script: groups of messages */
  kJumpTables = 0x0396FF,                          /* long jumps of the script go through these */
  kOpenings = 0x03D249, kOpeningTempers = 13,      /* first message by temperament, twice: friendly, threatening */
  kVoiceGroups = 0x03CFB3, kVoiceSizes = 0x03CFC0, /* lines each temperament says in its own words */
  kLuckTable = 0x03C6C0, kLuckMasks = 0x03C7CE, kContestMasks = 0x03C810,
  kDemandRows = 0x03D014, kDemandOdds = 0x03CC60, kDemandKinds = 5,
  kGemWorth = 0x03CDF1, kGemKinds = 12,
  kZealots = 0x03C74F,                             /* followers of a creed, up to FFFF */
};
/* WRAM. */
enum {
  kFlags = 0x07C0, kMoney = 0x0405, kMagnetite = 0x0409, kMoon = 0x040F, kBag = 0x0780, kBagSlots = 30,
  kRecords = 0x1000, kRecordSize = 0x60, kFirstOwn = 4, kOwnEnd = 16, kHeroine = 1, kFoes = 0x0600, kFoesEnd = 0x0900,
  kStatus = 0x02, kKind = 0x04, kLevel = 0x0A, kStats = 0x10, kAlignment = 0x1C, kStrengthBonus = 0x36,
  kBattleOn = 0x0400, kFixedFight = 0x052B, kTwoKinds = 0x0524, kFoesLeft = 0x0512, kNoTalk = 0x057A,
  kTalking = 0x0A3C, kSpeaker = 0x0526, kScriptSet = 0x0A26, kScriptGroup = 0x0A24, kPointer = 0x00C0,
  kGoodwill = 0x0A40, kFear = 0x0A42, kThreatened = 0x0A48, kDemand = 0x0A44, kDemandAmount = 0x0A46,
  kLastRow = 0x0B5F, kBattleMenuRows = 0x0EA8,
  kTaskBanks = 0x1900, kTaskAddresses = 0x190C, kTasks = 3,
  kWait_Menu = 0x00902F, kWait_List = 0x02C90C,
};
enum {
  kFirstTalker = 11, kLastWinner = 4, /* races that talk, and temperaments that can be won */
  kLaw = 0x70, kChaos = 0x90,         /* below this is law, from this on is chaos */
  kFullMoon = 8,
  kUnwell = 0xF070, kGone = 0xC000, kHeroineOut = 0xF640,
  kStone = 0xB2, kOrb = 0xB4, kFirstGem = 0xE4,
  kWorth_Money = 2, kWorth_Stone = 3, kWorth_Orb = 5, /* what payment does for its mood; magnetite counts as money */
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static int Rom(uint32_t at) { return *RomPtr(at); }
static int RomWord(uint32_t at) { return Rom(at) | Rom((at & 0xFF8000) | ((at + 1) & 0x7FFF)) << 8; }
static bool Flag(int id) { return g_ram[kFlags + id / 8] >> id % 8 & 1; }
static const uint8_t *DemonRow(int demon) { return RomPtr(kDemonTable + (uint32_t)(demon * kDemonSize)); }

static int RaceOf(int demon) {
  int race = 0;
  while (race < kRaces && demon >= Rom(kRaceEnds + (uint32_t)race)) race++;
  return race;
}

/* ---- Whether it can join ---- */

static bool InBattle(void) { return g_ram[kBattleOn] & 0x40; }

/* The enemy that answers: the first one standing. -1 for none. */
static int Speaker(void) {
  if (!InBattle()) return -1;
  for (int at = kFoes; at < kFoesEnd; at += kRecordSize)
    if (g_ram[kRecords + at + 1] & 0x80 && !(Word(kRecords + at + kStatus) & kGone)) return at;
  return -1;
}

static int PlacesInStock(int demon, bool *owned) {
  int used = 0;
  *owned = false;
  for (int i = kFirstOwn; i < kOwnEnd; i++) {
    const int at = kRecords + i * kRecordSize;
    if (!(g_ram[at + 1] & 0x80)) continue;
    used++;
    *owned |= Word(at + kKind) == demon;
  }
  return 6 + 2 * (Flag(0xED) + Flag(0xEE) + Flag(0xEF)) - used;
}

static void Write(PascalTalk *t) {
  static const char *const kText[] = {
    [kPascalTalk_Unknown] = "",
    [kPascalTalk_CanJoin] = "Can join",
    [kPascalTalk_NeverJoins] = "Never joins",
    [kPascalTalk_AlreadyHere] = "You already have one",
    [kPascalTalk_NoRoom] = "No room for another demon",
    [kPascalTalk_AreaUsed] = "Nuzlocke: already recruited one here",
    [kPascalTalk_FullMoon] = "Will not talk during a full moon",
    [kPascalTalk_HeroUnwell] = "You cannot talk in this condition",
    [kPascalTalk_NotInThisFight] = "Will not talk in this battle",
    [kPascalTalk_Angered] = "Angry: will not talk again in this battle",
  };
  if (t->answer == kPascalTalk_LevelTooLow) snprintf(t->text, sizeof(t->text), "Joins at level %d or higher", t->needed_level);
  else if (t->answer == kPascalTalk_WrongSide)
    snprintf(t->text, sizeof(t->text), "Joins only if you lean less toward %s", t->most_alignment < 255 ? "Chaos" : "Law");
  else snprintf(t->text, sizeof(t->text), "%s", kText[t->answer]);
}

static PascalTalk Judge(int demon, bool enemy) {
  PascalTalk t = {.answer = kPascalTalk_Unknown, .most_alignment = 255};
  if (demon < 0 || demon >= kDemons) return t;
  const uint8_t *d = DemonRow(demon);
  const int alignment = Word(kRecords + kAlignment);
  bool owned;
  t.needed_level = d[0];
  if (d[11] < kLaw) t.most_alignment = kChaos - 1;
  if (d[11] >= kChaos) t.least_alignment = kLaw;
  t.room = PlacesInStock(demon, &owned);
  if (t.room < 0) t.room = 0;
  const bool obstacles[] = {
    [kPascalTalk_NeverJoins] = RaceOf(demon) < kFirstTalker || d[23] >> 4 > kLastWinner,
    [kPascalTalk_WrongSide] = alignment < t.least_alignment || alignment > t.most_alignment,
    [kPascalTalk_LevelTooLow] = Word(kRecords + kLevel) < d[0],
    [kPascalTalk_AlreadyHere] = owned,
    [kPascalTalk_NoRoom] = !t.room,
    [kPascalTalk_AreaUsed] = enemy && PascalRun_IsNuzlocke() && PascalRun_AreaUsed(PascalRun_Area()),
    [kPascalTalk_FullMoon] = g_ram[kMoon] >> 4 == kFullMoon,
    [kPascalTalk_HeroUnwell] = Word(kRecords + kStatus) & kUnwell,
    [kPascalTalk_NotInThisFight] = enemy && (g_ram[kFixedFight] & 1 || (Word(kTwoKinds) & 0xC000) == 0xC000),
    [kPascalTalk_Angered] = enemy && Word(kNoTalk),
  };
  t.answer = kPascalTalk_CanJoin;
  for (int i = kPascalTalk_Angered; i >= kPascalTalk_NeverJoins; i--)
    if (obstacles[i]) t.answer = (PascalTalkAnswer)i, t.obstacles |= 1u << i;
  Write(&t);
  return t;
}

PascalTalk PascalTalk_Judge(int demon) {
  const int foe = Speaker();
  return Judge(demon, foe >= 0 && Word(kRecords + foe + kKind) == demon);
}

PascalTalk PascalTalk_JudgeEnemy(void) {
  const int foe = Speaker(), demon = foe < 0 ? -1 : Word(kRecords + foe + kKind);
  PascalTalk t = Judge(demon, true);
  if (demon >= 0x100 && demon < 0x136) {
    t.answer = kPascalTalk_NeverJoins, t.obstacles = 1u << kPascalTalk_NeverJoins;
    Write(&t);
  }
  return t;
}

/* ---- The odds ----
 *
 * A talk is a walk through the script of the game. Between two questions only luck decides, and the script says how:
 * so every question, together with what the demon thinks of the hero, is a state, and every reply leads to other
 * states with known odds. There are a few thousand. Going over them until the numbers settle gives the chance of
 * the best play. That is too much for one frame, so it is done in slices. */

enum { kSolverStates = 4096, kSolverOptions = 8192, kSolverOutcomes = 40000, kHashSize = 16384 }; /* a third to spare */
enum { kSlice = 60000 }; /* steps for one call; about a millisecond */

/* The flags of the story that talks use for themselves. EA doubles the next money or magnetite demand. */
static const uint8_t kTalkFlags[] = {0xE3, 0xE4, 0xE7, 0xE8, 0xE9, 0xEA};
enum { kTalkFlagCount = sizeof(kTalkFlags), kFlag_E3 = 1, kFlag_E4 = 2, kFlag_E9 = 16, kFlag_EA = 32 };

typedef struct State {
  uint16_t at;     /* the question in the script */
  uint8_t group;
  uint8_t mood;    /* what the demon thinks of the hero: goodwill, or fear once it is threatened */
  uint8_t other;   /* the one of the two that does not count. Only the opening needs it. */
  uint8_t flags;
  uint8_t threatened;
  uint8_t demand;  /* what paying is worth to it, or 0 if the hero cannot pay or nothing is asked */
} State;

/* What decides a talk and does not change while it lasts. */
typedef struct Case {
  int level;
  int stats[6];
  int demon, race, temper, voice, demon_level, demon_stats[6];
  int enemies;
  uint8_t money[2], magnetite[2]; /* how many of the 4..7x rolls (normal, 0xEA-doubled) the party can pay */
  bool two_kinds, heroine, full, stone, orb;
  bool gems[kGemKinds];
} Case;

typedef struct Outcome { int16_t to; float odds; } Outcome; /* to: a state, or -1 - the way the talk ended */
typedef struct Option { int32_t first; int16_t count; } Option;
typedef struct Node { State state; int32_t first; int16_t count; float value; } Node;

/* The ways a talk ends, by the numbers of the script. */
enum { kEnd_Angered = 1, kEnd_Ambush = 2, kEnd_Calls = 8, kEnd_Joins = 9, kEnds = 16 };

static struct Solver {
  Case facts;
  State start;
  bool started, failed, settled;
  int states, options, outcomes;
  int expanded;       /* states whose options are known */
  int next;           /* state to look at next while settling, counting down */
  float change;       /* the largest in this round */
  Node nodes[kSolverStates];
  Option option[kSolverOptions];
  Outcome outcome[kSolverOutcomes];
  uint16_t hash[kHashSize]; /* state + 1 */
} s;
static int s_steps; /* left for this call */

static int Script(int at) { return Rom((uint32_t)(kScriptBank | 0x8000 | (at & 0x7FFF))); }

static uint16_t Message(int group, int id) {
  const int table = RomWord(kGroups + (uint32_t)(2 * group));
  return (uint16_t)RomWord((uint32_t)(kScriptBank | 0x8000 | ((table + 2 * id) & 0x7FFF)));
}

static void Jump(State *state, int word) {
  const int table = RomWord(kJumpTables + (uint32_t)(2 * (word >> 14)));
  const int target = RomWord((uint32_t)(0x038000 | ((table + 2 * (word & 0x3FFF)) & 0x7FFF)));
  state->group = target & 0xFF;
  state->at = Message(state->group, target >> 8);
}

/* Drops what makes no difference any more, so that there are fewer states. In the last part of a talk, the bargaining,
 * only two of the flags still do anything but choose between two ways of losing. */
static void Simplify(State *state) {
  enum { kBargain = 0x10, kThreat = 0x11 };
  if (state->group == kBargain || state->group == kThreat) state->flags &= kFlag_E3 | kFlag_E4 | kFlag_EA;
  if (state->group != 1) state->other = 0; /* past the opening */
}

static bool SameState(const State *a, const State *b) { return !memcmp(a, b, sizeof(*a)); }

static int FindState(const State *state) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < sizeof(*state); i++) h = (h ^ ((const uint8_t *)state)[i]) * 16777619u;
  for (h = (h ^ h >> 15) % kHashSize; s.hash[h]; h = (h + 1) % kHashSize)
    if (SameState(&s.nodes[s.hash[h] - 1].state, state)) return s.hash[h] - 1;
  if (s.states == kSolverStates) return s.failed = true, 0;
  s.nodes[s.states] = (Node){.state = *state};
  s.hash[h] = (uint16_t)++s.states;
  return s.states - 1;
}

static void AddOutcome(int first, int to, double odds) {
  s_steps -= s.outcomes - first;
  for (int i = first; i < s.outcomes; i++)
    if (s.outcome[i].to == to) { s.outcome[i].odds += (float)odds; return; }
  if (s.outcomes == kSolverOutcomes) { s.failed = true; return; }
  s.outcome[s.outcomes++] = (Outcome){(int16_t)to, (float)odds};
}

typedef struct Walk {
  State state;
  double odds;
  int first;            /* outcome of the reply that is being followed */
  int end;              /* how the talk will end when the message does */
  uint16_t resume;      /* where to go on after a line in the demon's own words */
  uint8_t resume_group;
} Walk;

static void Follow(Walk w, int depth);

static void Branch(const Walk *w, double odds, int message, int depth) {
  if (odds <= 0) return;
  Walk branch = *w;
  branch.odds *= odds;
  branch.state.at = Message(w->state.group, message);
  Follow(branch, depth + 1);
}

/* The odds that a random number up to `mask` is more than the hero can spare. */
static double Beaten(int mask, int spare) {
  return spare < 0 ? 1 : spare >= mask ? 0 : (double)(mask - spare) / (mask + 1);
}

/* The odds that the demon's mood fails a test of the script. */
static double Unmoved(const State *state, bool fear, int test) {
  static const uint8_t kHurdle[2][3] = {{6, 10, 14}, {8, 14, 17}}, kSpread[3] = {4, 4, 8};
  const int t = test > 2 ? 2 : test, mood = fear == !!state->threatened ? state->mood : state->other;
  int fails = 0;
  for (int i = 0; i < kSpread[t]; i++) fails += mood < kHurdle[fear][t] + i;
  return (double)fails / kSpread[t];
}

static void Shift(State *state, bool fear, int amount) {
  uint8_t *mood = fear == !!state->threatened ? &state->mood : &state->other;
  const int sum = *mood + amount;
  *mood = (uint8_t)(sum < 0 ? 0 : sum > 31 ? 31 : sum);
}

/* A demon asks for one of five things, by its race. */
static void Demand(const Walk *w, int depth) {
  const int row = Rom(kDemandRows + (uint32_t)s.facts.race) - 1;
  if (row < 0) return;
  int low = 0;
  for (int i = 0; i < kDemandKinds; i++) {
    const int top = Rom(kDemandOdds + (uint32_t)(row * kDemandKinds + i));
    if (top < low) continue;
    Walk next = *w;
    next.odds *= (top + 1 - low) / 256.0;
    next.state.at++;
    low = top + 1;
    if (i == 3) {
      next.odds /= kGemKinds;
      for (int gem = 0; gem < kGemKinds; gem++) {
        next.state.demand = s.facts.gems[gem] ? (uint8_t)Rom(kGemWorth + (uint32_t)gem) : 0;
        Follow(next, depth + 1);
      }
      continue;
    }
    if (i < 2) {
      const bool doubled = (next.state.flags & kFlag_EA) != 0;
      const int rolls = (i == 0 ? s.facts.money : s.facts.magnetite)[doubled];
      next.state.flags &= (uint8_t)~kFlag_EA;
      if (rolls > 0) {
        Walk paid = next;
        paid.odds *= rolls / 4.0;
        paid.state.demand = kWorth_Money;
        Follow(paid, depth + 1);
      }
      if (rolls < 4) {
        Walk short_of = next;
        short_of.odds *= (4 - rolls) / 4.0;
        short_of.state.demand = 0;
        Follow(short_of, depth + 1);
      }
      continue;
    }
    const bool able = i == 2 ? s.facts.stone : s.facts.orb;
    next.state.demand = !able ? 0 : i == 2 ? kWorth_Stone : kWorth_Orb;
    Follow(next, depth + 1);
  }
}

/* A line in the demon's own words. A few of them hold commands: only those are followed. */
static bool SpeaksCommands(int at) {
  for (int n = 0; n < 400; n++) {
    const int c = Script(at);
    if (c == 0xFF) return false;
    if (c == 0xFE || c == 0xE5 || c == 0xE6 || c == 0xFB || c == 0xF7) return true;
    at += c == 0xEB || c == 0xE8 || c == 0xEA ? 2 : 1;
  }
  return false;
}

static bool IsZealot(int demon) {
  for (uint32_t at = kZealots; at < kZealots + 32 && RomWord(at) != 0xFFFF; at++)
    if (Rom(at) == demon) return true;
  return false;
}

static int TalkFlag(int id) {
  for (int i = 0; i < kTalkFlagCount; i++)
    if (kTalkFlags[i] == id) return 1 << i;
  return 0;
}

/* Reads on from one place until the next question or the end. The script can ask luck the same thing for ever, so
 * what is all but impossible is dropped, and the rest scaled up afterwards. */
static void Follow(Walk w, int depth) {
  const Case *c = &s.facts;
  State *q = &w.state;
  for (int n = 0; n < 3000 && w.odds > 1e-4 && depth < 64 && !s.failed; n++, s_steps--) {
    const int code = Script(q->at), a = Script(q->at + 1), b = Script(q->at + 2);
    double fails;
    switch (code) {
      case 0xD0: /* level and side: PascalTalk_Judge has seen to them */
        q->flags &= (uint8_t)~kFlag_E3, q->at += 2;
        break;
      case 0xD1: q->at += 3; break;
      case 0xD2:
        if (c->full) q->at = Message(q->group, a); else q->at += 2;
        break;
      case 0xD3: /* the opening is chosen: friendly or threatening */
        Jump(q, RomWord(kOpenings + (uint32_t)(2 * (c->temper + (a ? kOpeningTempers : 0)))));
        if (a) q->mood = q->other;
        q->threatened = a != 0, q->other = 0; /* from here on only one of the moods counts */
        break;
      case 0xD4: case 0xD6: case 0xD7: case 0xD8: case 0xF9: /* luck, or a contest of one figure */
        if (code == 0xD4) fails = Rom(kLuckTable + (uint32_t)a) / 256.0;
        else if (code == 0xD7) fails = Beaten(Rom(kLuckMasks + (uint32_t)a), c->stats[5]);
        else {
          const int stat = code == 0xD6 ? 1 : code == 0xD8 ? 2 : 4;
          fails = Beaten(Rom(kContestMasks + (uint32_t)a), c->stats[stat] - c->demon_stats[stat]);
        }
        Branch(&w, fails, b, depth);
        w.odds *= 1 - fails, q->at += 3;
        break;
      case 0xD9:
        fails = Beaten(31, c->stats[0] - 10);
        Branch(&w, fails, a, depth);
        w.odds *= 1 - fails, q->at += 2;
        break;
      case 0xDB: case 0xDC:
        fails = Unmoved(q, code == 0xDC, a);
        Branch(&w, fails, b, depth);
        w.odds *= 1 - fails, q->at += 3;
        break;
      case 0xD5: case 0xDA: {
        bool yes;
        if (code == 0xDA) yes = a == 0 ? !c->heroine : a == 1 ? c->enemies >= (c->two_kinds ? 4 : 8) : c->enemies == 1;
        else if (a < 2) yes = c->demon_level > c->level;
        else if (a == 2) yes = 2 * c->demon_level + 4 > c->level;
        else if (a == 3) yes = c->race == 0x15;
        else yes = IsZealot(c->demon);
        if (yes) q->at = Message(q->group, b); else q->at += 3;
        break;
      }
      case 0xE0: Demand(&w, depth); return;
      case 0xFD:
        if (q->demand) Shift(q, q->threatened, q->demand), q->at += 2;
        else q->at = Message(q->group, a);
        q->demand = 0;
        break;
      case 0xE5: case 0xE6: Shift(q, code == 0xE6, (int8_t)a); q->at += 2; break;
      case 0xE7:
        for (int i = 1; i <= 4; i++) Branch(&w, 0.25, Script(q->at + i), depth);
        return;
      case 0xE8: {
        const int group = Rom(kVoiceGroups + (uint32_t)c->temper), size = Rom(kVoiceSizes + (uint32_t)c->temper);
        const uint16_t line = Message(group, (a - 1) * size + c->voice);
        q->at += 2;
        if (w.resume || !SpeaksCommands(line)) break;
        w.resume = q->at, w.resume_group = q->group;
        q->at = line, q->group = (uint8_t)group;
        break;
      }
      case 0xE9: q->at = Message(q->group, a); break;
      case 0xF7: Jump(q, a | b << 8); break;
      case 0xFB:
        if (a) q->flags |= (uint8_t)TalkFlag(b); else q->flags &= (uint8_t)~TalkFlag(b);
        q->at += 3;
        break;
      case 0xFC:
        if (q->flags & TalkFlag(a)) q->at = Message(q->group, b); else q->at += 3;
        break;
      case 0xEF: case 0xF2: /* a question: yes or no, or a list */
        if (w.resume) return; /* never inside a line of its own words */
        if (code == 0xF2) q->demand = 0;
        Simplify(q);
        AddOutcome(w.first, FindState(q), w.odds);
        return;
      case 0xFE:
        w.end = a;
        if ((a == kEnd_Angered || a == kEnd_Ambush) && q->flags & kFlag_E9)
          w.end = kEnd_Ambush, q->flags &= (uint8_t)~kFlag_E9;
        q->flags &= (uint8_t)~kFlag_E4;
        /* fall through */
      case 0xFF:
        if (!w.resume) { AddOutcome(w.first, -1 - (w.end & (kEnds - 1)), w.odds); return; }
        q->at = w.resume, q->group = w.resume_group, w.resume = 0;
        break;
      case 0xDF: case 0xE1: case 0xEA: case 0xEB: case 0xFA: q->at += 2; break;
      case 0xF5: q->at += 3; break;
      default: q->at++; break; /* text, and what only shows */
    }
  }
}

/* ---- Working out the best play ---- */

static void AddOption(int node, State state, int message) {
  if (s.options == kSolverOptions) { s.failed = true; return; }
  const int first = s.outcomes;
  if (message >= 0) state.at = Message(state.group, message);
  Follow((Walk){.state = state, .odds = 1, .first = first}, 0);
  double sum = 0;
  for (int i = first; i < s.outcomes; i++) sum += s.outcome[i].odds;
  for (int i = first; i < s.outcomes; i++) s.outcome[i].odds /= (float)sum;
  s.option[s.options++] = (Option){first, (int16_t)(s.outcomes - first)};
  s.nodes[node].count++;
}

static void Expand(int node) {
  State state = s.nodes[node].state;
  s.nodes[node].first = s.options;
  if (Script(state.at) == 0xEF) {
    AddOption(node, state, Script(state.at + 1));
    state.at += 2; /* no: the script goes on */
    AddOption(node, state, -1);
    return;
  }
  /* A list: the number of the last row, then the name and the message of each. */
  const int rows = Script(state.at + 1) + 1;
  for (int row = 0; row < rows && row < PASCAL_REPLIES; row++) AddOption(node, state, Script(state.at + 3 + 2 * row));
}

static float OptionValue(const Option *option) {
  float sum = 0;
  for (int i = option->first; i < option->first + option->count; i++) {
    const int to = s.outcome[i].to;
    sum += s.outcome[i].odds * (to >= 0 ? s.nodes[to].value : to == -1 - kEnd_Joins ? 1 : 0);
  }
  s_steps -= option->count;
  return sum;
}

static void SettleNext(void) {
  if (s.next < 0) {
    if (s.change < 1e-4f) { s.settled = true; return; }
    s.next = s.states - 1, s.change = 0;
  }
  Node *node = &s.nodes[s.next--];
  float best = 0;
  for (int i = node->first; i < node->first + node->count; i++) {
    const float value = OptionValue(&s.option[i]);
    if (value > best) best = value;
  }
  if (best - node->value > s.change) s.change = best - node->value;
  node->value = best;
}

/* Starts again if anything has changed, then goes on for one slice. */
static void Work(const Case *facts, const State *start) {
  if (!s.started || memcmp(&s.facts, facts, sizeof(*facts)) || !SameState(&s.start, start)) {
    memcpy(&s.facts, facts, sizeof(*facts));
    s.start = *start;
    s.started = true, s.failed = s.settled = false;
    s.states = s.options = s.outcomes = s.expanded = 0;
    s.next = -1, s.change = 1;
    memset(s.hash, 0, sizeof(s.hash));
    State first = *start;
    const int code = Script(first.at);
    if (code == 0xEF || code == 0xF2) FindState(&first);
    else s_steps = kSlice, Follow((Walk){.state = first, .odds = 1, .first = 0}, 0), s.outcomes = 0;
    if (!s.states) s.failed = true; /* no question at all */
  }
  for (s_steps = kSlice; s_steps > 0 && !s.failed && !s.settled; s_steps--)
    if (s.expanded < s.states) Expand(s.expanded++);
    else SettleNext();
}

/* ---- The talk as it stands ---- */

static bool WaitsAt(int address) {
  for (int i = 0; i < kTasks; i++)
    if ((g_ram[kTaskBanks + i] << 16 | Word(kTaskAddresses + 2 * i)) == address) return true;
  return false;
}

static bool InBag(int item) {
  for (int i = 0; i < kBagSlots; i++)
    if (g_ram[kBag + 2 * i] == item && g_ram[kBag + 2 * i + 1]) return true;
  return false;
}

static int Clamp(int value, int most) { return value > most ? most : value; }
static bool Has(int purse, int amount) { return Word(purse + 2) || Word(purse) >= amount; }

static uint8_t AffordableRolls(int purse, int base, bool doubled) {
  uint8_t rolls = 0;
  for (int m = 4; m <= 7; m++) {
    int amount = base * m + 1;
    if (doubled) amount = (amount * 2) & 0xFFFF;
    rolls += Has(purse, amount);
  }
  return rolls;
}

static void ReadCase(int foe, int room, Case *c) {
  memset(c, 0, sizeof(*c)); /* compared as a whole */
  c->demon = Word(kRecords + foe + kKind);
  const uint8_t *d = DemonRow(c->demon);
  c->race = RaceOf(c->demon), c->temper = d[23] >> 4, c->voice = d[23] & 15, c->demon_level = d[0];
  c->level = Clamp(Word(kRecords + kLevel), 999);
  for (int i = 0; i < 6; i++) {
    c->stats[i] = Clamp(Word(kRecords + kStats + 2 * i), 999);
    c->demon_stats[i] = d[5 + i];
  }
  c->stats[0] += Clamp(Word(kRecords + kStrengthBonus), 999);
  c->enemies = Clamp(Word(kFoesLeft) + Word(kFoesLeft + 2), 16);
  c->two_kinds = Word(kTwoKinds);
  c->heroine = Word(kRecords + kRecordSize) && !(Word(kRecords + kRecordSize + kStatus) & kHeroineOut);
  c->full = room <= 0;
  /* It asks for 4 to 7 times this, plus one, doubled if flag 0xEA is set. */
  const int money_base = d[0] ? d[0] * 8 : 1, mag_base = d[0] * 4;
  for (int doubled = 0; doubled < 2; doubled++) {
    c->money[doubled] = AffordableRolls(kMoney, money_base, doubled != 0);
    c->magnetite[doubled] = AffordableRolls(kMagnetite, mag_base, doubled != 0);
  }
  c->stone = InBag(kStone), c->orb = InBag(kOrb);
  for (int i = 0; i < kGemKinds; i++) c->gems[i] = InBag(kFirstGem + i);
}

static uint8_t ReadDemand(void) {
  const int kind = g_ram[kDemand], amount = Word(kDemandAmount);
  switch (kind) {
    case 0: return Has(kMoney, amount) ? kWorth_Money : 0;
    case 1: return Has(kMagnetite, amount) ? kWorth_Money : 0;
    case 2: return InBag(kStone) ? kWorth_Stone : 0;
    case 3: return amount < kGemKinds && InBag(kFirstGem + amount) ? (uint8_t)Rom(kGemWorth + (uint32_t)amount) : 0;
    default: return InBag(kOrb) ? kWorth_Orb : 0;
  }
}

/* Where the talk is: at a question, or about to begin. False if the player is asked something else. */
static bool ReadState(State *state, int *rows) {
  memset(state, 0, sizeof(*state));
  for (int i = 0; i < kTalkFlagCount; i++) state->flags |= (uint8_t)(Flag(kTalkFlags[i]) << i);
  const int goodwill = Clamp(Word(kGoodwill), 31), fear = Clamp(Word(kFear), 31);
  *rows = 0;
  if (WaitsAt(kWait_Menu) && g_ram[kBattleMenuRows] == 3) {
    state->at = Message(1, 0), state->group = 1, state->mood = (uint8_t)goodwill, state->other = (uint8_t)fear;
    return true;
  }
  if (!WaitsAt(kWait_List) || !g_ram[kTalking] || g_ram[kScriptSet] != 2 || g_ram[kPointer + 2] != kScriptBank >> 16)
    return false;
  const int pointer = Word(kPointer), last = g_ram[kLastRow];
  state->group = g_ram[kScriptGroup];
  /* The game has read the row names of a list already, but only the first byte of a yes or no. */
  const int list = pointer - 2 * last - 4;
  if (last < PASCAL_REPLIES && Script(list) == 0xF2 && Script(list + 1) == last) {
    state->at = (uint16_t)list, *rows = last + 1;
  } else if (Script(pointer - 1) == 0xEF) {
    state->at = (uint16_t)(pointer - 1), *rows = 2, state->demand = ReadDemand();
  } else {
    return false;
  }
  if (state->group == 1) state->mood = (uint8_t)goodwill, state->other = (uint8_t)fear;
  else state->threatened = g_ram[kThreatened] != 0, state->mood = (uint8_t)(state->threatened ? fear : goodwill);
  Simplify(state);
  return true;
}

static const char *Hint(const PascalReply *r, int goes_on, bool threatened) {
  if (r->joins >= 99) return "It joins";
  if (r->joins > 0) return "May join";
  if (r->attacks >= 99) return "It attacks";
  if (r->ends >= 99) return "Ends the conversation";
  if (!goes_on) return "Ends badly";
  if (r->attacks > 0) return "Risky";
  if (r->mood >= 5) return threatened ? "Scares it" : "Pleases it";
  if (r->mood <= -5) return threatened ? "Calms it" : "Annoys it";
  return r->ends > 0 ? "It may leave" : "Little effect";
}

static int Percent(double part) { return (int)(part * 100 + 0.5); }

static void Describe(const Option *option, const State *from, PascalReply *r) {
  double joins = 0, attacks = 0, ends = 0, mood = 0, goes_on = 0;
  bool threatened = false;
  for (int i = option->first; i < option->first + option->count; i++) {
    const Outcome *o = &s.outcome[i];
    const int end = -1 - o->to;
    if (o->to >= 0) {
      const State *next = &s.nodes[o->to].state;
      goes_on += o->odds, threatened |= next->threatened;
      if (from->group != 1) mood += o->odds * (next->mood - from->mood);
    } else if (end == kEnd_Joins) joins += o->odds;
    else if (end == kEnd_Angered || end == kEnd_Ambush || end == kEnd_Calls) attacks += o->odds;
    else ends += o->odds;
  }
  r->joins = Percent(joins), r->attacks = Percent(attacks), r->ends = Percent(ends);
  r->mood = goes_on > 0 ? (int)(mood / goes_on * 10 + (mood < 0 ? -0.5 : 0.5)) : 0;
  r->hint = Hint(r, Percent(goes_on), threatened);
}

bool PascalTalk_Odds(PascalTalkOdds *out) {
  memset(out, 0, sizeof(*out));
  for (int i = 0; i < PASCAL_REPLIES; i++) out->replies[i].hint = "", out->replies[i].chance = -1;
  State state;
  Case facts;
  int rows;
  const int foe = Speaker();
  if (foe < 0 || !ReadState(&state, &rows)) return false;
  const PascalTalk judged = PascalTalk_JudgeEnemy();
  if (judged.answer != kPascalTalk_CanJoin) return false;
  ReadCase(foe, judged.room, &facts);
  Work(&facts, &state);
  if (s.failed || !s.expanded) return false;
  const Node *now = &s.nodes[0];
  if (rows > now->count) return false;
  out->ready = s.settled;
  out->chance = s.settled ? Percent(now->value) : -1;
  out->count = rows;
  for (int i = 0; i < rows; i++) {
    PascalReply *r = &out->replies[i];
    const Option *option = &s.option[now->first + i];
    Describe(option, &now->state, r);
    if (!s.settled) continue;
    const float value = OptionValue(option);
    r->chance = Percent(value);
    r->best = value > 0.005f && value > now->value - 0.005f;
  }
  return true;
}
