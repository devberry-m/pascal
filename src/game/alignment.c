#include "game/alignment.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"

/* WRAM offsets from $7E0000. */
enum {
  kTextPointer = 0x00C0,   /* 16-bit; the script goes on here after the answer */
  kMoney = 0x0405,         /* 32-bit */
  kMagnetite = 0x0409,     /* 32-bit */
  kMoon = 0x040F,          /* phase in the high nibble */
  kFoeKinds = 0x050A,      /* two words, also the demons a scene talks about */
  kFoeCounts = 0x0512,     /* two words, those still standing */
  kTwoKinds = 0x0524,      /* high two bits set when an ambush forbids talk */
  kFixedFight = 0x052B,    /* bit 0 forbids talk in story fights */
  kNoTalk = 0x057A,        /* non-zero once demons are angered in this fight */
  kFullBag = 0x0A58,       /* FF after a thing or an ally found no room, or a list was left */
  kParty = 0x0700,         /* six words, record offsets */
  kFraction = 0x0726,      /* of the hero's alignment, in 65536ths */
  kBag = 0x0780,           /* 30 pairs of item and count */
  kFlags = 0x07C0,
  kGifts = 0x07E0,         /* donations of 1000 to the church */
  kPlace = 0x07E1,         /* which terminal, or whose healer */
  kLeftDemons = 0x07E2,    /* demons waiting elsewhere, by number */
  kChests = 0x07F2,        /* one bit for each place */
  kListColumn = 0x09F2, kListRow = 0x09F3,
  kSet = 0x0A26, kGroup = 0x0A24, /* of the message being read */
  kTalking = 0x0A3C,       /* the script is a talk with a demon */
  kNesting = 0x0A3D,       /* messages read from within another */
  kPrice = 0x0A14,         /* 32-bit; what a shop asks or offers */
  kParents = 0x0A3B,       /* how many demons are being fused, less one bit */
  kItem = 0x0A50,          /* the thing the script speaks of */
  kPage = 0x0B3C, kLastRow = 0x0B5F, kRowMessages = 0x0B61,
  kHealerMode = 0x0BA3, kHealerMembers = 0x0BA4,
  kShop = 0x0C41,          /* which shop or bar */
  kFused = 0x0BED,         /* the demons that go into a fusion */
  kResult = 0x0C0B,        /* what comes out */
  kLists = 0x06A0,         /* record offsets behind the rows of the summoning lists */
  kListPage = 0x0688, kChosen = 0x0680,
  kRecords = 0x1000, kRecordSize = 0x60, kRecordCount = 16, kPeople = 4,
  kFoes = 0x1600, kFoeGroupSize = 0x180, kFoesInGroup = 8, kFirstBoss = 0x100,
  kTaskBank = 0x1900, kTaskAddress = 0x190C, kTaskStack = 0x1914, kTasks = 3,
};
/* Fields of a character's record. */
enum {
  kHead = 0x00, kCondition = 0x02, kKind = 0x04, kClass = 0x06, kLevel = 0x0A, kWisdom = 0x12, kAlignment = 0x1C,
  kHp = 0x2E, kMaxHp = 0x30, kMp = 0x32, kMaxMp = 0x34,
};
enum { kHere = 0x8000, kActive = 0x4000, kGone = 0xC000, kUnwell = 0xF070, kUnfit = 0xF640 };

/* Where the game waits in a list, and who called it: return addresses on the task's stack. */
enum {
  kWait_List = 0x02C90C,
  kFrom_YesNo = 0x03937F, kFrom_Options = 0x038D1A, kOptionsLoop = 0x87F0,
  kFrom_Healer = 0x03DCD9, kHealerLoop = 0xD987, kFrom_Summon = 0x0192BE, kFrom_DemonList = 0x01912B,
  kDismiss_List = 0x019618, kDismiss_Question = 0x019653, /* further up the stack */
  kFrom_Command = 0x8401, /* the end of every script command */
};
/* Calls that read one message from within another; what they saved lies above. */
static const uint32_t kNested[] = {0x0390AB, 0x0391F7, 0x03B378, 0x03C0D5, 0x03C384, 0x03CF96};

/* ROM */
enum {
  kMessages = 0x8000,         /* groups of a set, in the bank of that set */
  kFirstBank = 0x08, kSets = 4,
  kLongJumps = 0x0396FF,      /* a list for each set */
  kPeopleMasks = 0x03905A, kPeopleMaskCount = 15,
  kDemonStats = 0x07CBFA, kDemonStatSize = 24, kDemonKinds = 0x136, kStatAlignment = 11, kStatLast = 23,
};

/* Story marks with a meaning of their own. */
enum {
  kFlag_Locked = 0xFB, kFlag_NoQuestions = 0xFE,
  kFlag_StockFirst = 0xED, kFlag_StockLast = 0xEF, /* each makes room for two more demons */
  kFlag_BigParty = 0xF0,
};

enum {
  kLawEnd = 0x70,             /* below it is law */
  kChaosStart = 0x91,         /* the status screen, equipment and summoning */
  kScriptChaosStart = 0x90,   /* scenes and fusion are one point stricter */
  kTop = 0xFF,
  kTenth = 0x199A,            /* of a point, in 65536ths */
  kMostMoney = 999999,
  kUnknownItem = 0xFFFF,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static uint32_t Long(int at) { return (uint32_t)Word(at) | (uint32_t)Word(at + 2) << 16; }
static int Address(int at) { return Word(at) | g_ram[at + 2] << 16; }
static int Record(int i) { return kRecords + i * kRecordSize; }
static int RomWord(uint32_t at) { return *RomPtr(at) | *RomPtr(at + 1) << 8; }
static bool LiveFlag(int n) { return g_ram[kFlags + (n >> 3)] >> (n & 7) & 1; }

/* ---- The value ---- */

int PascalAlignment_Value(void) {
  const int value = Word(kRecords + kAlignment);
  return value > kTop ? kTop : value;
}

int PascalAlignment_Tenths(void) {
  const int t = PascalAlignment_Value() * 10 + ((Word(kFraction) * 10 + 0x8000) >> 16);
  return t > kTop * 10 ? kTop * 10 : t;
}

PascalLeaning PascalAlignment_Leaning(int value) {
  return value < kLawEnd ? kPascalLeaning_Law : value < kChaosStart ? kPascalLeaning_Neutral : kPascalLeaning_Chaos;
}

void PascalAlignment_ToNextSide(int *toward_law, int *toward_chaos) {
  const int value = PascalAlignment_Value();
  const PascalLeaning side = PascalAlignment_Leaning(value);
  *toward_law = side == kPascalLeaning_Law ? 0 : value - (side == kPascalLeaning_Neutral ? kLawEnd : kChaosStart) + 1;
  *toward_chaos = side == kPascalLeaning_Chaos ? 0 : (side == kPascalLeaning_Law ? kLawEnd : kChaosStart) - value;
}

bool PascalAlignment_Locked(void) { return LiveFlag(kFlag_Locked); }

void PascalAlignment_Format(int tenths, char *out, int size) {
  if (!out || size <= 0) return;
  const int size_of = tenths < 0 ? -tenths : tenths;
  const char *const sign = tenths < 0 ? "-" : "+";
  if (size_of % 10) snprintf(out, (size_t)size, "%s%d.%d", sign, size_of / 10, size_of % 10);
  else snprintf(out, (size_t)size, "%s%d", sign, size_of / 10);
}

/* ---- What the walk below carries along ---- */

typedef struct Place {
  uint16_t at;
  uint8_t set, group;
} Place;

/* The part of the game's state that scripts ask about. */
typedef struct World {
  uint8_t flags[32], bag[60];
  uint16_t head[kRecordCount], condition[kRecordCount], kind[kRecordCount], party[6];
  uint16_t demon[2], item;
  int32_t money, price;
  uint16_t value, fraction;
  int16_t tenths;             /* moved so far */
  uint8_t place, gifts, chests;
  int8_t full;                /* the game's mark for "no room": 0, 1, or -1 when not known */
} World;

typedef struct Deeds {
  uint8_t flags[32];          /* newly set */
  bool battle, locks;
  int money, gains, loses, joins, leaves;
} Deeds;

enum { kDepth = 6, kBranches = 40, kSteps = 40000, kSeen = 1024, kAsked = 16 };

typedef struct Path {
  World w;
  Place here, back[kDepth];
  int depth, branches, asked;
  uint32_t questions[kAsked]; /* where this way has asked before, the open question included */
  bool later;                 /* past the first question or fight */
  bool loose;                 /* a fight or a shop came before: money, bag and health are anybody's guess */
  Deeds deeds;
} Path;

typedef struct Answer {
  int steps, ends;
  bool cut;                   /* gave up before the next question */
  int low, high, least, most;
  Deeds deeds;
  uint8_t flags[32];          /* set on any way */
  uint32_t seen[kSeen];
  int seen_count;
} Answer;

static bool Flag(const World *w, int n) { return w->flags[n >> 3 & 31] >> (n & 7) & 1; }

static int32_t Purse(int at) {
  const uint32_t amount = Long(at);
  return amount > kMostMoney ? kMostMoney : (int32_t)amount;
}

static void ReadWorld(World *w) {
  memcpy(w->flags, &g_ram[kFlags], sizeof(w->flags));
  memcpy(w->bag, &g_ram[kBag], sizeof(w->bag));
  for (int i = 0; i < kRecordCount; i++) {
    w->head[i] = (uint16_t)Word(Record(i) + kHead);
    w->condition[i] = (uint16_t)Word(Record(i) + kCondition);
    w->kind[i] = (uint16_t)Word(Record(i) + kKind);
  }
  for (int i = 0; i < 6; i++) w->party[i] = (uint16_t)Word(kParty + 2 * i);
  for (int i = 0; i < 2; i++) w->demon[i] = (uint16_t)Word(kFoeKinds + 2 * i);
  w->item = (uint16_t)Word(kItem);
  w->money = Purse(kMoney), w->price = Purse(kPrice);
  w->value = (uint16_t)Word(kRecords + kAlignment);
  w->fraction = (uint16_t)Word(kFraction);
  w->tenths = 0;
  w->place = g_ram[kPlace], w->gifts = g_ram[kGifts], w->chests = g_ram[kChests];
  w->full = g_ram[kFullBag] ? 1 : 0;
}

/* ---- The rules that move the alignment ---- */

/* Scenes: whole points, up to the ends of the scale. */
static void Shift(World *w, int points) {
  const int before = w->value;
  if (Flag(w, kFlag_Locked)) return;
  const uint16_t sum = (uint16_t)(before + points);
  w->value = !(sum & 0xFF00) ? sum : sum & 0x8000 ? 0 : kTop;
  w->tenths = (int16_t)(w->tenths + (w->value - before) * 10);
}

/* Scenes: a number of points towards the middle; none means exactly the middle, even when the path is fixed. */
static void Center(World *w, int points) {
  const int before = w->value;
  if (!points) w->value = (uint16_t)((w->value & 0xFF00) | 0x80);
  else if (Flag(w, kFlag_Locked)) return;
  else w->value = (uint16_t)((w->value & 0xFF00) | ((w->value & 0x80 ? w->value - points : w->value + points) & 0xFF));
  w->tenths = (int16_t)(w->tenths + (w->value - before) * 10);
}

static void Nudge(World *w, int direction) {
  const uint32_t sum = ((uint32_t)w->value << 16 | w->fraction) + (uint32_t)(direction * kTenth);
  w->value = (uint16_t)(sum >> 16), w->fraction = (uint16_t)sum;
  w->tenths = (int16_t)(w->tenths + direction);
}

/* Talks and fusion. The game means to stop at the ends of the scale, but looks at the wrong byte. */
static int GentleNudge(const World *w, int direction) {
  const int limit = g_pascal_config.bug_fixes ? w->value : w->fraction;
  return Flag(w, kFlag_Locked) || (limit & 0xFF) == (direction > 0 ? 0xFF : 0) ? 0 : direction;
}

/* Messian healers pull to law, Gaian ones to chaos, the others to the middle. */
static int HealerPoints(const World *w) {
  const int value = w->value & 0xFF, whose = w->place & 3;
  if (Flag(w, kFlag_Locked)) return 0;
  if (whose == 0 || (whose > 1 && value >= 0x80)) return value ? -1 : 0;
  return value < kTop ? 1 : 0;
}

static int KindAlignment(int kind) {
  return kind < kDemonKinds ? *RomPtr(kDemonStats + (uint32_t)kind * kDemonStatSize + kStatAlignment) : 0x80;
}

/* ---- Reading the script ---- */

static bool Lookup(Place *p, int set, int group, int message) {
  if (set >= kSets) return false;
  const uint32_t bank = (uint32_t)(kFirstBank + set) << 16;
  const int table = RomWord(bank | (uint32_t)(kMessages + 2 * group));
  if (table < 0x8000 || table + 2 * message > 0xFFFE) return false;
  const int at = RomWord(bank | (uint32_t)(table + 2 * message));
  if (at < 0x8000) return false;
  *p = (Place){(uint16_t)at, (uint8_t)set, (uint8_t)group};
  return true;
}

/* The next byte; at the end of the bank, the code that ends a message. */
static int Take(Place *p) {
  if (p->at < 0x8000) return 0xFF;
  const int byte = *RomPtr((uint32_t)(kFirstBank + p->set) << 16 | p->at);
  p->at = (uint16_t)(p->at + 1);
  return byte;
}

enum { kOperands = 6, kExtended = 0x100, kExtendedCodes = 0x76, kCommands = 0xD0, kEnd = 0xFF };

/* Reads one whole command. Returns its code, or that of the second byte plus kExtended; operands go to o.
 * For a list of answers, o[0] is the last row and o[1] the address of the first. */
static int Next(Place *p, int o[kOperands]) {
  /* Bytes that follow each code. */
  static const uint8_t kPlain[0x30] = {
    1, 1, 2, 1, 1, 1, 2, 1, 1, 4, 3, 4, 3, 2, 4, 0, 1, 1, 0, 1, 1, 2, 0, 1,
    0, 2, 1, 4, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 1, 0, 0, 0, 0, 1, 0, 0,
  };
  static const uint8_t kLong[kExtendedCodes] = {
    2, 1, 1, 1, 2, 3, 2, 1, 2, 1, 2, 2, 1, 2, 0, 0, 0, 0, 0, 1, 1, 2, 1, 1, 1, 0, 6, 6, 1, 2, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 3, 2, 1, 1, 0, 2, 1, 1, 0, 0, 0, 0, 2, 0, 1, 1, 2, 0,
    1, 2, 0, 0, 1, 2, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 0, 2, 0, 0, 1, 2, 0, 0, 1,
    0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0,
  };
  int code = Take(p), count = 0;
  if (code < kCommands) return code;
  if (code != 0xFE) {
    count = kPlain[code - kCommands];
  } else {
    code = kExtended | Take(p);
    if (code < kExtended + kExtendedCodes) count = kLong[code & 0xFF];
  }
  for (int i = 0; i < kOperands; i++) o[i] = i < count ? Take(p) : 0;
  if (code == 0xD6 && o[1]) Take(p), Take(p);
  if (code == 0xD7 && o[0] >= 0x80 && o[0] < 0xFF) Take(p);
  if (code == 0xD8) o[1] = p->at, p->at = (uint16_t)(p->at + 2 * (o[0] + 1));
  if (code == (kExtended | 0x30) && o[0]) /* a list */
    for (int i = 0; i < 256 && Take(p) != 0xFF; i++) {}
  return code;
}

static uint32_t Mix(uint32_t hash, const void *data, size_t size) {
  const uint8_t *b = data;
  while (size--) hash = (hash ^ *b++) * 16777619u;
  return hash;
}

/* What lies past the next question may stay unknown: only the range suffers. */
static void GiveUp(Answer *a, const Path *p) { a->cut |= !p->later; }

/* True when this answer has been here before with the same things done: a loop, or two ways that met. */
static bool BeenHere(Answer *a, const Path *p) {
  uint32_t hash = Mix(2166136261u, &p->here, sizeof(p->here));
  hash = Mix(hash, p->back, sizeof(p->back[0]) * (size_t)p->depth);
  hash = Mix(hash, p->w.flags, sizeof(p->w.flags));
  hash = Mix(hash, &p->w.tenths, sizeof(p->w.tenths));
  const uint8_t phase = (uint8_t)(p->later | p->loose << 1 | (p->w.full & 3) << 2);
  hash = Mix(hash, &phase, 1);
  if (!p->loose) {
    hash = Mix(hash, p->w.bag, sizeof(p->w.bag));
    hash = Mix(hash, &p->w.money, sizeof(p->w.money));
    hash = Mix(hash, p->w.head, sizeof(p->w.head));
    hash = Mix(hash, p->w.condition, sizeof(p->w.condition));
  }
  if (!hash) hash = 1;
  int i = (int)(hash % kSeen);
  for (; a->seen[i]; i = (i + 1) % kSeen)
    if (a->seen[i] == hash) return true;
  if (a->seen_count >= kSeen * 3 / 4) {
    GiveUp(a, p);
    return true;
  }
  a->seen[i] = hash, a->seen_count++;
  return false;
}

/* The game asks, fights or gives control back: what was done until here is certain to follow from the answer. */
static void Settle(Answer *a, Path *p, bool battle) {
  const int tenths = p->w.tenths;
  if (tenths < a->least) a->least = tenths;
  if (tenths > a->most) a->most = tenths;
  if (p->later) return;
  p->later = true;
  Deeds *all = &a->deeds, *d = &p->deeds;
  d->battle = battle;
  for (int i = 0; i < 32; i++) a->flags[i] |= d->flags[i];
  if (!a->ends++) {
    a->low = a->high = tenths;
    *all = *d;
    return;
  }
  if (tenths < a->low) a->low = tenths;
  if (tenths > a->high) a->high = tenths;
  /* Keep only what happens on every way. */
  for (int i = 0; i < 32; i++) all->flags[i] &= d->flags[i];
  all->battle &= d->battle, all->locks &= d->locks;
  if (all->money != d->money) all->money = 0;
  if (all->gains != d->gains) all->gains = kPascalNoItem;
  if (all->loses != d->loses) all->loses = kPascalNoItem;
  if (all->joins != d->joins) all->joins = kPascalNobody;
  if (all->leaves != d->leaves) all->leaves = kPascalNobody;
}

/* Asks the player something. False when this way has been here before: going round again leads nowhere new. */
static bool Ask(Answer *a, Path *p) {
  const uint32_t here = (uint32_t)p->here.set << 16 | p->here.at;
  Settle(a, p, false);
  for (int i = 0; i < p->asked; i++)
    if (p->questions[i] == here) return false;
  if (p->asked == kAsked) return false;
  p->questions[p->asked++] = here;
  return true;
}

/* ---- Conditions ---- */

typedef enum Verdict { kNo, kYes, kMaybe } Verdict;
static Verdict Sure(bool yes) { return yes ? kYes : kNo; }

static bool HasItem(const World *w, int item) {
  for (int i = 0; i < 60; i += 2)
    if (w->bag[i + 1] && w->bag[i] == item) return true;
  return false;
}

static int BagSlot(const World *w) { /* where one more of the current thing would go */
  for (int i = 0; i < 60; i += 2)
    if (w->bag[i] == (w->item & 0xFF) && w->bag[i + 1] && w->bag[i + 1] < 9) return i;
  for (int i = 0; i < 60; i += 2)
    if (!w->bag[i + 1]) return i;
  return -1;
}

static int CountDemons(const World *w) {
  int count = 0;
  for (int i = kPeople; i < kRecordCount; i++) count += w->head[i] >> 15;
  return count;
}

static int StockRoom(const World *w) {
  int room = 6;
  for (int n = kFlag_StockFirst; n <= kFlag_StockLast; n++) room += 2 * Flag(w, n);
  return room;
}

static Verdict HasKind(const World *w, int kind, int unfit) {
  for (int i = kPeople; i < kRecordCount; i++)
    if (w->head[i] & kHere && w->kind[i] == kind && !(w->condition[i] & unfit)) return kYes;
  return kNo;
}

/* Somebody of the people in the mask is not here, or not well enough to speak. */
static Verdict Missing(const World *w, int which) {
  if (which >= kPeopleMaskCount) return kMaybe;
  const int mask = *RomPtr(kPeopleMasks + (uint32_t)which);
  for (int i = 0; i < kPeople; i++)
    if (mask >> i & 1 && (!w->head[i] || w->condition[i] & kUnfit)) return kYes;
  return kNo;
}

static Verdict Afflicted(const World *w, int which) {
  static const uint16_t kMasks[] = {0x38FF, 0x0700, 0xC000};
  if ((which & 15) > 2) return kMaybe;
  const int who = which & 0xF0 ? kHere : kHere | kActive;
  for (int i = 0; i < kRecordCount; i++)
    if ((w->head[i] & who) == who && w->condition[i] & kMasks[which & 15]) return kYes;
  return kNo;
}

/* The hero's side and the fused demon's are opposites. */
static bool Opposed(const World *w, int kind) {
  const int demon = KindAlignment(kind);
  return w->value < kLawEnd ? demon >= kScriptChaosStart : w->value >= kScriptChaosStart && demon < kLawEnd;
}

static Verdict TooWeakFor(int kind) {
  enum { kCerberus = 0x8B, kPascal = 0x134 }; /* the hero's own dog needs no level */
  if (kind >= kDemonKinds) return kMaybe;
  if (kind == kCerberus)
    for (int i = 0; i < 2 + (g_ram[kParents] & 1); i++)
      if (Word(kFused + 2 * i) == kPascal) return kNo;
  return Sure(Word(kRecords + kLevel) < *RomPtr(kDemonStats + (uint32_t)kind * kDemonStatSize));
}

/* ---- Deeds ---- */

static void SetFlag(Path *p, int n) {
  if (!Flag(&p->w, n)) p->deeds.flags[n >> 3] |= (uint8_t)(1 << (n & 7));
  if (n == kFlag_Locked && !Flag(&p->w, n)) p->deeds.locks = true;
  p->w.flags[n >> 3] |= (uint8_t)(1 << (n & 7));
}

static void ClearFlag(Path *p, int n) {
  p->w.flags[n >> 3] &= (uint8_t)~(1 << (n & 7));
  p->deeds.flags[n >> 3] &= (uint8_t)~(1 << (n & 7));
}

static void AddMoney(Path *p, int32_t amount) {
  const int32_t before = p->w.money, after = before + amount;
  p->w.money = after < 0 ? 0 : after > kMostMoney ? kMostMoney : after;
  p->deeds.money += p->w.money - before;
}

static void AddItem(Path *p) {
  const int slot = BagSlot(&p->w);
  p->w.full = p->loose ? -1 : slot < 0;
  if (slot < 0) return;
  p->w.bag[slot] = (uint8_t)p->w.item, p->w.bag[slot + 1]++;
  if (p->w.item != kUnknownItem) p->deeds.gains = p->w.item & 0xFF;
}

static void TakeItem(Path *p) {
  p->w.full = p->loose ? -1 : 1;
  if (p->w.item >> 8) { /* from a place in the bag or from somebody's hands: only shops do that */
    p->loose = true;
    return;
  }
  for (int i = 0; i < 60; i += 2)
    if (p->w.bag[i] == p->w.item && p->w.bag[i + 1]) {
      if (!--p->w.bag[i + 1]) p->w.bag[i] = 0;
      p->w.full = 0;
      p->deeds.loses = p->w.item;
      return;
    }
}

static void Join(Path *p, int who) {
  World *w = &p->w;
  if (who < kPeople) {
    if (!w->head[who]) p->deeds.joins = who;
    w->head[who] = kHere | kActive;
    for (int i = 0; i < 6; i++)
      if (w->party[i] == 0xFFFF) {
        w->party[i] = (uint16_t)(who * kRecordSize);
        break;
      }
    return;
  }
  for (int i = kPeople; i < kRecordCount; i++)
    if (!w->head[i]) {
      w->head[i] = kHere, w->condition[i] = 0, w->kind[i] = w->demon[who & 1];
      p->deeds.joins = kPascalDemon + w->kind[i];
      return;
    }
  w->full = 1;
}

static void Remove(World *w, int record) {
  int from = 0;
  w->head[record] = 0;
  while (from < 6 && w->party[from] != record * kRecordSize) from++;
  w->full = from == 6;
  for (; from < 6; from++) w->party[from] = from < 5 ? w->party[from + 1] : 0xFFFF;
}

static void Leave(Path *p, int who) {
  World *w = &p->w;
  if (who < kPeople) {
    if (w->head[who]) p->deeds.leaves = who;
    Remove(w, who);
    return;
  }
  const int kind = w->demon[who & 1];
  for (int i = kPeople; i < kRecordCount; i++)
    if (w->head[i] & kHere && w->kind[i] == kind) {
      Remove(w, i);
      p->deeds.leaves = kPascalDemon + kind;
    }
}

static void Fuse(Path *p) {
  const int kind = Word(kResult), alignment = KindAlignment(kind);
  if (alignment < kLawEnd) Nudge(&p->w, GentleNudge(&p->w, -1));
  else if (alignment >= kScriptChaosStart) Nudge(&p->w, GentleNudge(&p->w, 1));
  p->deeds.joins = kPascalDemon + kind;
}

/* ---- The walk ---- */

static void Follow(Answer *a, Path *p);

/* Goes on at another message of the group. False when that has been done before. */
static bool Jump(Answer *a, Path *p, int message) {
  if (!Lookup(&p->here, p->here.set, p->here.group, message)) {
    GiveUp(a, p);
    return false;
  }
  return !BeenHere(a, p);
}

/* Follows a copy of the path into a message, and leaves the path where it was. */
static void Explore(Answer *a, const Path *p, int message) {
  Path other = *p;
  if (++other.branches > kBranches) GiveUp(a, p);
  else if (Jump(a, &other, message)) Follow(a, &other);
}

/* A conditional jump. False when the path ends here. */
static bool Branch(Answer *a, Path *p, Verdict jump, int message) {
  if (jump == kMaybe) Explore(a, p, message);
  return jump != kYes || Jump(a, p, message);
}

/* Reads a message within a message. */
static bool Enter(Answer *a, Path *p, int set, int group, int message) {
  const Place back = p->here;
  if (p->depth == kDepth || !Lookup(&p->here, set, group, message)) {
    GiveUp(a, p);
    return false;
  }
  p->back[p->depth++] = back;
  return true;
}

/* Something the player does on a screen of its own. */
static bool Menu(Answer *a, Path *p) {
  p->loose = true, p->w.full = -1;
  return Ask(a, p);
}

static bool Extended(Answer *a, Path *p, int code, const int o[kOperands]) {
  World *w = &p->w;
  const Verdict guess = kMaybe;
  switch (code & 0xFF) {
    case 0x00: return Branch(a, p, p->loose ? guess : Sure(o[0] >= g_ram[kRecords + kWisdom]), o[1]);
    case 0x01: return Branch(a, p, Sure(!g_ram[kRecords + kWisdom]), o[0]);
    case 0x02: Shift(w, (int8_t)o[0]); return true;
    case 0x03: Center(w, o[0]); return true;
    case 0x04: {
      const int value = w->value & 0xFF;
      return value < kLawEnd ? Jump(a, p, o[0]) : value < kScriptChaosStart || Jump(a, p, o[1]);
    }
    case 0x05: return Branch(a, p, Sure(o[1] < (w->value & 0xFF) || o[0] > (w->value & 0xFF)), o[2]);
    case 0x06: return Branch(a, p, p->loose ? guess : Sure(o[0] - 1 >= g_ram[kRecords + kLevel]), o[1]);
    case 0x08:
      if (o[0] < kPeople) return true;
      return Branch(a, p, p->loose ? guess : Sure(!HasKind(w, w->demon[o[0] & 1], 0)), o[1]);
    case 0x09: return Branch(a, p, p->loose ? guess : Sure(CountDemons(w) >= StockRoom(w)), o[0]);
    case 0x0A: return Branch(a, p, p->later ? guess : Sure(g_ram[kMoon] >> 4 != o[0]), o[1]);
    case 0x0D: /* hurts */
      for (int i = 0; i < kRecordCount; i++)
        if (o[0] == 0xFF ? w->head[i] & kActive : i == o[0]) w->condition[i] |= (uint16_t)(0x8000 >> (o[1] & 15));
      return true;
    case 0x0F: case 0x10: case 0x11: case 0x12: { /* a healer's list */
      const int points = HealerPoints(w);
      if (!Menu(a, p)) return false;
      if (points) {
        Path paid = *p;
        Shift(&paid.w, points);
        if (++paid.branches > kBranches) GiveUp(a, p);
        else Follow(a, &paid);
      }
      return true;
    }
    case 0x13: {
      bool out = false;
      for (int i = kPeople; i < kRecordCount; i++) out |= (w->head[i] & kActive) != 0;
      return Branch(a, p, p->loose ? guess : Sure(out), o[0]);
    }
    case 0x15: return Branch(a, p, p->loose ? guess : Afflicted(w, o[0]), o[1]);
    case 0x16: return Branch(a, p, guess, o[0]); /* somebody's health is not full */
    case 0x17: w->place = (uint8_t)o[0]; return true;
    case 0x1D: { /* another message anywhere */
      const int set = o[1] >> 6, index = (o[0] | o[1] << 8) & 0x3FFF;
      const int entry = RomWord(0x030000u | (uint32_t)((RomWord(kLongJumps + 2 * (uint32_t)set) + 2 * index) & 0xFFFF));
      if (!Lookup(&p->here, set, entry & 0xFF, entry >> 8)) {
        GiveUp(a, p);
        return false;
      }
      return !BeenHere(a, p);
    }
    case 0x1F: return Branch(a, p, p->loose ? guess : TooWeakFor(Word(kResult)), o[0]);
    case 0x20: return Branch(a, p, p->loose ? guess : Sure(Opposed(w, Word(kResult))), o[0]);
    case 0x21: return Branch(a, p, w->full < 0 ? guess : Sure(!w->full), o[0]);
    case 0x22: return Branch(a, p, w->full < 0 ? guess : Sure(w->full), o[0]);
    case 0x25: /* cures */
      for (int i = 0; i < kRecordCount; i++)
        if (o[0] == 0xFF ? w->head[i] & kActive : o[0] == 0xFE ? w->head[i] & kHere : i == o[0]) w->condition[i] = 0;
      return true;
    case 0x26: Join(p, o[0]); return true;
    case 0x27: Leave(p, o[0]); return true;
    case 0x28: AddItem(p); return true;
    case 0x29: TakeItem(p); return true;
    case 0x2E:
      if (p->loose || o[0] >= kRecordCount) return Branch(a, p, guess, o[2]);
      return Branch(a, p, Sure(w->condition[o[0]] & 0x8000 >> (o[1] & 15)), o[2]);
    case 0x3B: SetFlag(p, 0xE6), SetFlag(p, 0xFF); return true;
    case 0x3C: return Branch(a, p, p->loose ? guess : Sure(BagSlot(w) < 0), o[0]);
    case 0x3D: {
      bool room = false;
      for (int i = 0; i < 5 + Flag(w, kFlag_BigParty); i++) room |= w->party[i] == 0xFFFF;
      return Branch(a, p, p->loose ? guess : Sure(!room), o[0]);
    }
    case 0x40: return Branch(a, p, p->loose ? guess : Sure(!HasKind(w, 0x8B, kUnfit)), o[0]);
    case 0x41: {
      const int kind = g_ram[kLeftDemons + (o[0] & 15)];
      if (kind != 0xFF) w->demon[0] = (uint16_t)kind;
      return Branch(a, p, Sure(kind == 0xFF), o[1]);
    }
    case 0x44: {
      if (w->demon[0] >= kDemonKinds) return Branch(a, p, guess, o[0]);
      const int manner = *RomPtr(kDemonStats + (uint32_t)w->demon[0] * kDemonStatSize + kStatLast) & 0xF0;
      return Branch(a, p, Sure(manner == 0x20 || manner == 0x70), o[0]);
    }
    case 0x48: /* a donation */
      if (p->loose) Explore(a, p, o[0]);
      else if (w->money < 1000) return Jump(a, p, o[0]);
      AddMoney(p, -1000);
      w->gifts++;
      return true;
    case 0x49: return Branch(a, p, Sure(w->gifts >= 10), o[0]);
    case 0x50: Fuse(p); return true;
    case 0x58: { /* so many kinds of gems */
      int kinds = 0;
      for (int i = 0; i < 60; i += 2) kinds += w->bag[i] >= 0xE4 && w->bag[i] < 0xF0;
      return Branch(a, p, p->loose ? guess : Sure(kinds < o[0]), o[1]);
    }
    case 0x6B: {
      bool fit = false;
      for (int i = kPeople; i < kRecordCount; i++) fit |= w->head[i] & kHere && !(w->condition[i] & kUnfit);
      return Branch(a, p, p->loose ? guess : Sure(!fit), o[0]);
    }
    case 0x6C: Settle(a, p, false); return false; /* an ending of the game */
    case 0x6E: w->item = kUnknownItem; return true; /* out of a gift box, by luck */
    case 0x6F: w->chests |= (uint8_t)(1 << (w->place & 7)); return true;
    case 0x70: return Branch(a, p, Sure(w->chests >> (w->place & 7) & 1), o[0]);
    /* Screens with choices of their own, then a jump when they are left. */
    case 0x18: case 0x1E: case 0x34: case 0x4B: case 0x68: return Menu(a, p) && Branch(a, p, guess, o[0]);
    case 0x5C: return Menu(a, p) && Branch(a, p, guess, o[1]);
    case 0x32: return Menu(a, p);
    case 0x4A: return Enter(a, p, 0, 5, 8 * g_ram[kShop] + o[0]); /* what this bar tells */
    case 0x4F: return Enter(a, p, 0, 4, o[0]);
    /* Jumps this does not try to foresee. */
    case 0x33: return Branch(a, p, guess, o[1]);
    case 0x35: return Branch(a, p, p->loose ? guess : Sure(w->money < w->price), o[0]);
    case 0x54: case 0x55: /* paying, and being paid */
      if (!p->loose) AddMoney(p, (code & 0xFF) == 0x54 ? -w->price : w->price);
      return true;
    case 0x4C: case 0x4E: case 0x51: case 0x56: case 0x5B: case 0x5F:
    case 0x67: case 0x69: case 0x6A: return Branch(a, p, guess, o[0]);
    case 0x2B: case 0x43: case 0x47: case 0x52: GiveUp(a, p); return false; /* not used by any scene */
    default: /* pictures, sounds, healing, text */
      if (code < kExtended + kExtendedCodes) return true;
      GiveUp(a, p);
      return false;
  }
}

/* Reads on from the path's place to every end it can come to. */
static void Follow(Answer *a, Path *p) {
  World *w = &p->w;
  for (;;) {
    if (++a->steps > kSteps) {
      GiveUp(a, p);
      return;
    }
    int o[kOperands];
    const int code = Next(&p->here, o);
    if (code < kCommands) continue;
    const int32_t amount = (int32_t)((uint32_t)(o[0] | o[1] << 8 | o[2] << 16) << 8) >> 8;
    bool on = true;
    switch (code) {
      case 0xD0: SetFlag(p, o[0]); break;
      case 0xD1: ClearFlag(p, o[0]); break;
      case 0xD2: on = Branch(a, p, Sure(Flag(w, o[0])), o[1]); break;
      case 0xD3: on = Jump(a, p, o[0]); break;
      case 0xD8: { /* a list of answers */
        Place rows = p->here;
        rows.at = (uint16_t)o[1];
        if (!Ask(a, p)) return;
        for (int i = 0; i <= o[0]; i++) {
          Take(&rows); /* its label */
          Explore(a, p, Take(&rows));
        }
        break;
      }
      case 0xD9: on = Branch(a, p, p->loose ? kMaybe : Sure(w->money < amount), o[3]); break;
      case 0xDA: AddMoney(p, amount); break;
      case 0xDB: on = Branch(a, p, p->loose ? kMaybe : Sure((int32_t)Long(kMagnetite) < amount), o[3]); break;
      case 0xDD: on = Branch(a, p, p->loose ? kMaybe : Sure(!HasItem(w, o[0])), o[1]); break;
      case 0xDE: w->demon[0] = (uint16_t)(o[0] << 8 | o[2]); break;
      case 0xEB: w->demon[1] = (uint16_t)(o[0] << 8 | o[2]); break;
      case 0xE1: w->item = (uint16_t)o[0]; break;
      case 0xE5: /* a fight; the jump is taken when it is won, and otherwise the next round follows */
        Settle(a, p, true);
        p->loose = true;
        on = Jump(a, p, o[1]);
        break;
      case 0xE9: on = Branch(a, p, p->loose ? kMaybe : Missing(w, o[0]), o[1]); break;
      case 0xEA: on = Menu(a, p); break; /* a shop */
      case 0xF2: on = Enter(a, p, 0, 0, o[0]); break;
      case 0xF7: on = Branch(a, p, o[0] == 0xFF ? kYes : kMaybe, o[1]); break;
      case 0xF8: /* yes or no; one flag has the game take the yes itself */
        if (Flag(w, kFlag_NoQuestions) && p->here.set == 3 && p->here.group == 0) {
          on = Jump(a, p, o[0]);
          break;
        }
        if (!Ask(a, p)) return;
        Explore(a, p, o[0]);
        break;
      case 0xE3: on = Menu(a, p) && Branch(a, p, kMaybe, o[0]); break; /* selling */
      case kEnd:
        if (p->depth) {
          p->here = p->back[--p->depth];
          break;
        }
        Settle(a, p, false);
        return;
      default:
        if (code & kExtended) on = Extended(a, p, code, o);
        break; /* the rest is text, pictures and sounds */
    }
    if (!on) return;
  }
}

/* ---- The open question ---- */

typedef struct Question {
  bool list, talking, torn; /* torn: the messages around this one were not found */
  bool dismissal;           /* "send it away for good?" */
  int rows;
  Path start;
} Question;

/* The stack of the task that waits in a list, or -1. */
static int WaitingStack(void) {
  for (int task = 0; task < kTasks; task++) {
    const int at = kTaskAddress + 2 * task, stack = Word(kTaskStack + 2 * task);
    const bool waits = (Word(at) | g_ram[kTaskBank + task] << 16) == kWait_List;
    if (waits && stack >= 0x100 && stack < 0x2000 - 0x80) return stack;
  }
  return -1;
}

/* Somebody further up has called this, by the return address left on the stack. */
static bool CalledFrom(int stack, int address) {
  for (int at = stack + 5; at < stack + 0x40 && at < 0x1FF0; at++)
    if (Address(at) == address) return true;
  return false;
}

static bool SameBankPlace(int at, int set) { return at >= 0x8000 && set < kSets; }

/* Finds the messages that wait for this one to end, from what their readers left on the stack. */
static bool FindOuter(Path *p, int at) {
  Place found[kDepth];
  int count = 0;
  for (const int wanted = g_ram[kNesting]; count < wanted;) {
    int words = 0;
    for (; Word(at) != kFrom_Command; at += 2)
      if (++words > 3 || at > 0x1FE0) return false;
    at += 4; /* and the reader's own bank and processor flags */
    bool nested = false;
    for (size_t i = 0; i < sizeof(kNested) / sizeof(kNested[0]); i++) nested |= (uint32_t)Address(at) == kNested[i];
    if (!nested || count == kDepth || at > 0x1FE0) return false;
    at += 3;
    const int set = Word(at + 4) & 0xFF;
    if (!SameBankPlace(Word(at), set)) return false;
    found[count++] = (Place){(uint16_t)Word(at), (uint8_t)set, g_ram[at + 6]};
    at += 10;
  }
  for (int i = 0; i < count; i++) p->back[i] = found[count - 1 - i];
  p->depth = count;
  return true;
}

static bool FindQuestion(Question *q) {
  const int stack = WaitingStack();
  if (stack < 0) return false;
  int above = stack + 5;
  const int from = Address(stack + 2);
  if (from == kFrom_Options && Word(above) == kOptionsLoop) q->list = true, above += 2;
  else if (from == kFrom_YesNo) q->list = false;
  else return false;
  if (Word(above) != kFrom_Command) return false;
  q->talking = g_ram[kTalking] != 0;
  q->dismissal = !q->list && CalledFrom(stack, kDismiss_Question);
  q->rows = q->list ? g_ram[kLastRow] + 1 : 2;
  if (q->rows > 30 || !SameBankPlace(Word(kTextPointer), g_ram[kSet])) return false;
  Path *p = &q->start;
  memset(p, 0, sizeof(*p));
  ReadWorld(&p->w);
  p->here = (Place){(uint16_t)Word(kTextPointer), g_ram[kSet], g_ram[kGroup]};
  p->deeds.gains = p->deeds.loses = kPascalNoItem;
  p->deeds.joins = p->deeds.leaves = kPascalNobody;
  p->questions[p->asked++] = (uint32_t)p->here.set << 16 | (uint32_t)(p->here.at + !q->list);
  q->torn = !FindOuter(p, above);
  return true;
}

/* Marks that some scene takes back, found by reading every scene once. */
static const uint8_t *ClearedFlags(void) {
  static const uint8_t kGroups[kSets] = {13, 11, 32, 11}, kFirstScene[kSets] = {0, 0, 0x1D, 0}; /* talks come before */
  static const uint16_t kTablesEnd[kSets] = {0xFF89, 0xFBEA, 0x9278, 0xF02C};
  static uint8_t cleared[32];
  static bool ready;
  for (int set = 0; set < kSets && !ready; set++) {
    const uint32_t bank = (uint32_t)(kFirstBank + set) << 16;
    for (int group = kFirstScene[set]; group < kGroups[set]; group++) {
      const int table = RomWord(bank | (uint32_t)(kMessages + 2 * group));
      int end = kTablesEnd[set]; /* a table lasts until the next one */
      for (int other = 0; other < kGroups[set]; other++) {
        const int start = RomWord(bank | (uint32_t)(kMessages + 2 * other));
        if (start > table && start < end) end = start;
      }
      for (int message = 0; table + 2 * message < end; message++) {
        Place p;
        int o[kOperands], code = 0;
        if (!Lookup(&p, set, group, message)) continue;
        for (int steps = 0; code != kEnd && code != 0xD3 && steps < 4000; steps++) {
          code = Next(&p, o);
          if (code == 0xD1) cleared[o[0] >> 3] |= (uint8_t)(1 << (o[0] & 7));
        }
      }
    }
  }
  ready = true;
  return cleared;
}

/* Sending the demon of this record away for good, which some never accept. */
static int DismissTenths(int record) {
  if (g_pascal_config.bug_fixes && PascalAlignment_Locked()) return 0;
  enum { kFirstBound = 0x20, kLastBound = 0x22, kCerberus = 0x8B, kFlag_CerberusFree = 0x1C };
  const int kind = Word(kRecords + record + kKind);
  if (Word(kRecords + kAlignment) >= kTop || (kind >= kFirstBound && kind <= kLastBound)) return 0;
  if (kind == kCerberus && !LiveFlag(kFlag_CerberusFree)) return 0;
  return Word(kRecords + record + kCondition) ? 4 : 1; /* worse when it is unwell */
}

static bool IsDemon(int record) {
  return record >= kPeople * kRecordSize && record < kRecordCount * kRecordSize && record % kRecordSize == 0;
}

int PascalAlignment_Preview(PascalChoiceEffect *effects, int max) {
  static Question q;
  static Answer answers[31];
  if (!effects || max <= 0 || !FindQuestion(&q)) return 0;
  /* A list can be left with B, except in talks; no is the same as leaving. */
  int count = q.rows + (q.list && !q.talking);
  if (count > max) count = max;
  for (int i = 0; i < count; i++) {
    Answer *a = &answers[i];
    memset(a, 0, sizeof(*a));
    if (q.talking) continue; /* no answer in a talk moves the alignment, and luck decides the rest */
    a->cut = q.torn;
    a->least = 32767, a->most = -32768;
    Path p = q.start;
    if (i < q.rows && (q.list || i == 0)) {
      const int message = q.list ? g_ram[kRowMessages + i] : Take(&p.here);
      if (!Jump(a, &p, message)) continue;
    } else if (!q.list) {
      Take(&p.here);
    }
    Follow(a, &p);
  }
  const uint8_t *cleared = ClearedFlags();
  for (int i = 0; i < count; i++) {
    const Answer *a = &answers[i];
    PascalChoiceEffect *e = &effects[i];
    memset(e, 0, sizeof(*e));
    e->cancel = i >= q.rows;
    e->gains = e->loses = kPascalNoItem, e->joins = e->leaves = kPascalNobody;
    /* Without an end the game stays where it is, as when it asks to be switched off: nothing changes. */
    e->certain = q.talking || (!a->cut && a->low == a->high);
    if (!a->ends) continue;
    e->tenths = (a->low < 0 ? -a->low : a->low) > (a->high < 0 ? -a->high : a->high) ? a->low : a->high;
    e->least = a->least, e->most = a->most;
    e->battle = a->deeds.battle, e->locks = a->deeds.locks, e->money = a->deeds.money;
    e->gains = a->deeds.gains, e->loses = a->deeds.loses;
    e->joins = a->deeds.joins, e->leaves = a->deeds.leaves;
    for (int byte = 0; byte < 32; byte++) {
      int marks = a->deeds.flags[byte] & ~cleared[byte];
      for (int j = 0; j < count; j++)
        if (j != i) marks &= ~answers[j].flags[byte];
      e->final |= marks != 0;
    }
  }
  if (q.dismissal && IsDemon(Word(kChosen))) {
    effects[0].tenths = effects[0].least = effects[0].most = DismissTenths(Word(kChosen));
    effects[0].leaves = kPascalDemon + Word(kRecords + Word(kChosen) + kKind);
  }
  return count;
}

int PascalAlignment_Cursor(void) {
  static Question q;
  if (!FindQuestion(&q) || g_ram[kListRow] & 0x80) return -1;
  const int row = g_ram[kListRow] + (q.list ? g_ram[kPage] * 6 : 0);
  return row < q.rows ? row : -1;
}

/* ---- Fights ---- */

static bool OwnsKind(int kind) {
  for (int i = kPeople; i < kRecordCount; i++)
    if (Word(Record(i) + kHead) & kHere && Word(Record(i) + kKind) == kind) return true;
  return false;
}

int PascalAlignment_BattlePreview(int groups[2]) {
  int sum = 0;
  const bool locked = g_pascal_config.bug_fixes && PascalAlignment_Locked();
  const int value = Word(kRecords + kAlignment);
  for (int i = 0; i < 2; i++) {
    const int first = kFoes + i * kFoeGroupSize, left = Word(kFoeCounts + 2 * i);
    groups[i] = 0;
    /* The first of a group may be gone already; its kind stays in the record. */
    if (locked || left < 1 || left > kFoesInGroup || value >= kTop) continue;
    groups[i] = OwnsKind(Word(first + kKind));
    sum += groups[i];
  }
  return sum;
}

void PascalAlignment_TalkPreview(int groups[2]) {
  enum { kFullMoon = 8, kFirstTalker = 0x0B, kSlotsInGroup = 4 }; /* the lowest classes cannot talk */
  static World w;
  groups[0] = groups[1] = 0;
  if (g_ram[kMoon] >> 4 == kFullMoon || g_ram[kFixedFight] & 1 || (Word(kTwoKinds) & 0xC000) == 0xC000 ||
      Word(kNoTalk) || Word(kRecords + kCondition) & kUnwell)
    return;
  const bool two = Word(kTwoKinds) != 0;
  const int slots = two ? kSlotsInGroup : 2 * kSlotsInGroup;
  ReadWorld(&w);
  for (int i = 0; i < (two ? 2 : 1); i++) {
    const int base = kFoes + i * kFoeGroupSize, left = Word(kFoeCounts + 2 * i);
    if (left < 1 || left > kFoesInGroup) continue;
    int speaker = -1;
    for (int s = 0; s < slots; s++) {
      const int at = base + s * kRecordSize;
      if ((Word(at + kHead) & kHere) && !(Word(at + kCondition) & kGone)) {
        speaker = at;
        break;
      }
    }
    if (speaker < 0) continue;
    const int kind = Word(speaker + kKind);
    if (kind < kFirstBoss && g_ram[speaker + kClass] >= kFirstTalker && OwnsKind(kind))
      groups[i] = GentleNudge(&w, -1);
    return; /* TALK always addresses the first standing enemy ($01:BC4D-BC81) */
  }
}

/* ---- Other screens ---- */

static uint32_t HealerFee(void) {
  enum { kHpRates = 0x03D60E, kMpRates = 0x03D614, kAilmentWeights = 0x03D69C };
  const int slot = (((g_ram[kPage] & 1) << 4) + g_ram[kListRow]) & 0x1F;
  const int member = g_ram[kHealerMembers + slot];
  if (member >= kRecordCount) return 0;
  const int at = Record(member);
  const uint32_t place = g_ram[kPlace];
  const uint32_t hp_rate = (uint32_t)RomWord(kHpRates + 2 * place);
  uint32_t fee = 0;
  if (!(g_ram[kHealerMode] & 0x0F)) {
    const int hp_missing = Word(at + kMaxHp) - Word(at + kHp);
    if (hp_missing > 0) fee += ((uint32_t)hp_missing * hp_rate + 5) >> 8;
    const int mp_missing = Word(at + kMaxMp) - Word(at + kMp);
    if (mp_missing > 0) {
      const uint32_t mp_rate = (uint32_t)RomWord(kMpRates + 2 * place);
      fee += ((uint32_t)mp_missing * mp_rate + 5) >> 8;
    }
    return fee;
  }
  const uint32_t level = g_ram[at + kLevel];
  const uint16_t cond = (uint16_t)Word(at + kCondition);
  for (uint32_t i = 0; i < 16; i++) {
    if (!(cond & (0x8000u >> i))) continue;
    const uint32_t weighted = (level * (uint32_t)RomWord(kAilmentWeights + 2 * i)) & 0xFFFFu;
    fee += (weighted * hp_rate + 5) >> 8;
  }
  return fee;
}

PascalDeed PascalAlignment_DeedPreview(int *tenths) {
  static World w;
  const int stack = WaitingStack();
  *tenths = 0;
  if (stack < 0 || g_ram[kListRow] & 0x80) return kPascalDeed_None;
  const int from = Address(stack + 2);
  const bool dismissing = from == kFrom_DemonList && CalledFrom(stack, kDismiss_List);
  if (from != kFrom_Healer && from != kFrom_Summon && !dismissing) return kPascalDeed_None;
  ReadWorld(&w);
  if (from == kFrom_Healer) {
    if (stack + 10 < 0x2000 && Word(stack + 5) == kHealerLoop) {
      const uint32_t initial_money = (uint32_t)Word(stack + 9) | (uint32_t)Word(stack + 7) << 16;
      if (Long(kMoney) != initial_money) return kPascalDeed_Healer;
    }
    const uint32_t fee = HealerFee();
    if (fee > 0 && Long(kMoney) >= fee) *tenths = HealerPoints(&w) * 10;
    return kPascalDeed_Healer;
  }
  /* Six rows a page; the lists hold the offsets of the demons' records. */
  const int row = g_ram[kListRow] + Word(kListPage) * 6;
  const int record = row < 32 ? Word(kLists + 2 * row) : 0xFFFF;
  if (!IsDemon(record)) return kPascalDeed_None;
  const int at = kRecords + record, value = Word(kRecords + kAlignment);
  if (dismissing) {
    *tenths = DismissTenths(record);
    return kPascalDeed_Dismiss;
  }
  const PascalLeaning its = PascalAlignment_Leaning(Word(at + kAlignment)), own = PascalAlignment_Leaning(value);
  const bool refuses = its != own && its != kPascalLeaning_Neutral && own != kPascalLeaning_Neutral;
  const uint32_t summon_fee = (uint32_t)((Word(at + kLevel) << 5) & 0xFFFF);
  if (refuses || Long(kMoney) < summon_fee || (g_pascal_config.bug_fixes && PascalAlignment_Locked()))
    return kPascalDeed_Summon;
  if (its == kPascalLeaning_Law && value) *tenths = -1;
  if (its == kPascalLeaning_Chaos && value < kTop) *tenths = 1;
  return kPascalDeed_Summon;
}
