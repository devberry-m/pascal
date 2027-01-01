#include "ui/deeds.h"

#include <stdint.h>

#include "common_rtl.h"
#include "game/demons.h"
#include "game/places.h"
#include "patches/demon_memory.h"
#include "patches/game_state.h"

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

/* ---- What is so from some moment on ---- */

/* Kinds of demons that have ever been with the player. */
static int KindsOwned(void) {
  int count = 0;
  for (int demon = 0; demon < PASCAL_DEMON_COUNT; demon++) count += PascalMemory_Owned(demon);
  return count;
}

static bool HasTen(void) { return KindsOwned() >= 10; }
static bool HasThirty(void) { return KindsOwned() >= 30; }

static bool HasEveryJewel(void) {
  enum { kBag = 0x0780, kSlots = 30, kFirst = 0xE4, kJewels = 12 };
  int found = 0;
  for (int i = 0; i < kSlots; i++) {
    const int jewel = g_ram[kBag + 2 * i] - kFirst;
    if (jewel >= 0 && jewel < kJewels && g_ram[kBag + 2 * i + 1]) found |= 1 << jewel;
  }
  return found == (1 << kJewels) - 1;
}

static struct {
  const char *name;
  bool (*done)(void);
  bool told;
} s_lasting[] = {
  {"demons_10", HasTen, false}, {"demons_30", HasThirty, false}, {"twelve_jewels", HasEveryJewel, false},
  {"whole_building", PascalPlaces_WalkedAll, false},
};
enum { kLasting = sizeof(s_lasting) / sizeof(*s_lasting) };

/* ---- In a battle ---- */

enum { kMode = 0x0400, kInBattle = 0x40, kEnemies = 0x050A, kLeft = 0x0512 /* a word for each of the two groups */,
       kStanding = 0x0516, kActing = 0x0518 /* a record, the last one that was not held */,
       kOrder = 0x052C /* records, then FFFF */, kTurn = 0x0548 /* offset in there */, kPlaces = 14, kRecords = 0x1000,
       kAilments = 2, kNumber = 4, kNoTurn = 0xF078 /* the ailments that hold */, kFirstEnemy = 0x600, kEnemiesEnd = 0x900,
       kFirstBoss = 0x100, kNobody = 0xFFFF };
static bool s_fighting, s_foes, s_acted; /* a battle is on, somebody is left to fight, a boss has acted */

static bool IsBoss(int enemy) { return enemy >= kFirstBoss && enemy != kNobody; }

static bool BossActs(void) {
  const int turn = Word(kTurn), who = turn < 2 * kPlaces ? Word(kOrder + turn) : kNobody;
  return who >= kFirstEnemy && who < kEnemiesEnd && Word(kActing) == who && IsBoss(Word(kRecords + who + kNumber)) &&
         !(Word(kRecords + who + kAilments) & kNoTurn);
}

/* A boss was beaten that never got to act. */
static bool WasHelpless(void) {
  const bool on = g_ram[kMode] & kInBattle;
  if (!on || !s_fighting) {
    s_foes = s_acted = false;
    s_fighting = on;
    return false;
  }
  if (BossActs()) s_acted = true;
  const bool had_foes = s_foes;
  s_foes = Word(kLeft) || Word(kLeft + 2);
  return had_foes && !s_foes && Word(kStanding) && !s_acted &&
         (IsBoss(Word(kEnemies)) || IsBoss(Word(kEnemies + 2)));
}

/* ---- Telling ---- */

/* Frames at the start of a game, new or loaded, in which everything still counts as part of the save. */
enum { kSettling = 60, kSeldom = 30 };
static int s_settling = kSettling;

void PascalDeeds_Loaded(void) {
  s_settling = kSettling;
  s_fighting = g_ram[kMode] & kInBattle;
  s_acted = true; /* nobody knows what came before */
}

void PascalDeeds_Look(PascalDeedFn tell) {
  static int pause;
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!state.in_game) { /* the title: the next game begins with nothing */
    for (int i = 0; i < kLasting; i++) s_lasting[i].told = false;
    s_settling = kSettling, s_fighting = false;
    return;
  }
  if (WasHelpless()) tell("helpless_boss", false);
  const bool earlier = s_settling > 0;
  if (earlier) s_settling--;
  if (pause-- > 0) return;
  pause = earlier ? 0 : kSeldom;
  for (int i = 0; i < kLasting; i++) {
    const bool done = s_lasting[i].done();
    if (done && !s_lasting[i].told) tell(s_lasting[i].name, earlier);
    s_lasting[i].told = done;
  }
}
