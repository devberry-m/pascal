#include "patches/demon_memory.h"

#include <string.h>

#include "common_rtl.h"
#include "game/demons.h"
#include "mod_hook.h"
#include "patches/game_state.h"
#include "patches/run.h"
#include "snes/saveload.h"
#include "ui/achievements.h"

/* A save file is 0x1000 bytes. The game writes the first 0xE00 and a mark in the last eight. */
enum { kFree = 0x0E00, kFreeSize = 0x01F8, kFile = 0x0E02 /* where the file being saved or loaded begins */ };
enum { kTarget = 0x051A, kKindOfBlow = 0x05BE, kRecords = 0x1000, kNumber = 4, kEnemies = 0x600, kRecordsEnd = 0x0C00,
       kFirstBoss = 0x100 };

enum { kBits = 14, kAllBits = (1 << kBits) - 1, kBosses = 18 };
typedef struct Memory {
  uint8_t mark[2];
  uint8_t demons[(PASCAL_DEMON_COUNT * kBits + 7) / 8]; /* a bit for each kind but Almighty; all of them once owned */
  uint8_t bosses[kBosses][3]; /* the last ones fought, the latest first: number and 1, then a bit for each kind */
  uint8_t spare;
} Memory;
_Static_assert(sizeof(Memory) == kFreeSize, "the record fills what a save file leaves empty");

static const uint8_t kMark[2] = {'K', 1};
static Memory s_memory = {{'K', 1}, {0}, {{0}}, 0};

/* ---- The record ---- */

static int BitOf(PascalKind kind) {
  if ((int)kind < 0 || kind == kPascalKind_Almighty || kind >= kPascalKind_Support) return -1;
  return kind < kPascalKind_Almighty ? (int)kind : (int)kind - 1;
}

static bool IsDemon(int demon) { return demon >= 0 && demon < PASCAL_DEMON_COUNT; }
static bool Has(int demon, int bit) {
  const int at = demon * kBits + bit;
  return s_memory.demons[at / 8] >> at % 8 & 1;
}
static void Set(int demon, int bit) {
  const int at = demon * kBits + bit;
  s_memory.demons[at / 8] |= (uint8_t)(1 << at % 8);
}

static uint8_t *Boss(int boss) {
  for (int i = 0; i < kBosses; i++)
    if (s_memory.bosses[i][0] == boss + 1) return s_memory.bosses[i];
  return NULL;
}

bool PascalMemory_Owned(int demon) {
  if (!IsDemon(demon)) return false;
  for (int bit = 0; bit < kBits; bit++) if (!Has(demon, bit)) return false;
  return true;
}

bool PascalMemory_Tried(int demon, bool boss, PascalKind kind) {
  if (boss) {
    const uint8_t *seen = Boss(demon);
    return seen && (int)kind >= 0 && kind < kPascalKind_Support && (seen[1] | seen[2] << 8) >> kind & 1;
  }
  const int bit = BitOf(kind);
  return IsDemon(demon) && bit >= 0 && Has(demon, bit);
}

static void Note(int demon, bool boss, PascalKind kind) {
  if (kind >= kPascalKind_Support) return;
  if (!boss) {
    const int bit = BitOf(kind);
    if (IsDemon(demon) && bit >= 0) Set(demon, bit);
    return;
  }
  /* It moves to the front, and the one that was fought longest ago makes room for a new one. */
  uint8_t *seen = Boss(demon), row[3] = {(uint8_t)(demon + 1)};
  if (seen) memcpy(row, seen, sizeof(row));
  else seen = s_memory.bosses[kBosses - 1];
  memmove(s_memory.bosses[1], s_memory.bosses[0], (size_t)(seen - s_memory.bosses[0]));
  seen = memcpy(s_memory.bosses[0], row, sizeof(row));
  seen[1 + kind / 8] |= (uint8_t)(1 << kind % 8);
}

void PascalMemory_Clear(void) {
  memset(&s_memory, 0, sizeof(s_memory));
  memcpy(s_memory.mark, kMark, sizeof(kMark));
}

/* Anything else than a record of ours counts as an empty one. */
static void Take(const void *from) {
  memcpy(&s_memory, from, sizeof(s_memory));
  if (memcmp(s_memory.mark, kMark, sizeof(kMark))) PascalMemory_Clear();
}

void PascalMemory_Update(void) {
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!state.in_game) {
    PascalMemory_Clear(); /* the title, or a new game before the hero has a name */
    return;
  }
  for (int demon = 0; demon < PASCAL_DEMON_COUNT; demon++)
    if (PascalDemon_Owned(demon))
      for (int bit = 0; bit < kBits; bit++) Set(demon, bit);
}

/* ---- Where the game does these things ---- */

/* Press Turn, an early version: side phases, bonus turns and a command for each turn. Challenge, off by default. */
#include <math.h>
#include <stdio.h>
#include <SDL3/SDL.h>
#include "game/battle.h"
#include "ui/script.h"
#include "config/runtime_config.h"
#include "patches/difficulty.h"
#include "remaster/ui.h"
#include "ui/controls.h"
#include "ui/menu_pad.h"
#include "ui/settings_menu.h"
#include "remaster/book.h"
#include "patches/tap.h"
#include "snes_rewind.h"
#include "snes_savestate_menu.h"
#include "game_rtl.h"
#include "game/items.h"
#include "game/alignment.h"
enum { kPtOrder = 0x052C, kPtTurn = 0x0548, kPtActing = 0x0518, kPtPlaces = 14, kPtSlots = 0x900 / 0x60 };
static struct { int saved[kPtSlots], side[2][kPtPlaces], n[2], bonus[2]; int result; int next[2], order[kPtPlaces]; bool extra[kPtPlaces], live, answered; int answered_who, answered_turn; bool guard[kPtSlots]; int talks; /* turns owed for talking */ uint8_t taken[kPtSlots]; } s_pt; /* taken[]: what the action came to for each target */ /* order[i]: chosen for turn i */
/* The setting, taken over between battles only, so that it never changes in the middle of one. */
static bool s_on;
bool PascalPress_Active(void) { return s_on; }
static int Word(int a) { return g_ram[a] | g_ram[a + 1] << 8; }
static void PutWord(int a, int v) { g_ram[a] = (uint8_t)v, g_ram[a + 1] = (uint8_t)(v >> 8); }
static int SideOf(int who) { return who >= kEnemies; }
void PascalPress_RoundStart(void) {
  /* A defender stays on guard until its own next turn, which may come after the enemy's in the next round. */
  bool guard[kPtSlots];
  memcpy(guard, s_pt.guard, sizeof guard);
  int talks = s_pt.talks;
  memset(&s_pt, 0, sizeof s_pt); /* also takes the icons down until the first turn */
  memcpy(s_pt.guard, guard, sizeof guard);
  int score[2] = {0, 0}; /* the game's own scores, its random part included ($0600, beside the order) */
  for (int i = 0; i < kPtPlaces; i++) {
    const int who = Word(kPtOrder + 2 * i);
    if (who == 0xFFFF) break;
    if (who < 0x900) {
      score[SideOf(who)] += Word(0x0600 + 2 * i);
      s_pt.side[SideOf(who)][s_pt.n[SideOf(who)]++] = who;
    }
  }
  /* Within a side, the faster goes first, as in Nocturne: speed alone, with no chance and nothing for the front row. */
  for (int side = 0; side < 2; side++)
    for (int i = 1; i < s_pt.n[side]; i++) {
      const int who = s_pt.side[side][i];
      int at = i;
      for (; at && Word(kRecords + s_pt.side[side][at - 1] + 0x18) < Word(kRecords + who + 0x18); at--)
        s_pt.side[side][at] = s_pt.side[side][at - 1];
      s_pt.side[side][at] = who;
    }
  /* The side with the higher average score starts. In a surprise the game lists one side only. */
  const bool enemy_first = s_pt.n[1] && score[1] * s_pt.n[0] > score[0] * s_pt.n[1];
  int out = 0;
  for (int turn = 0; turn < 2; turn++) {
    const int side = turn ^ enemy_first;
    /* As in Nocturne, talking takes a turn. It was the hero who talked, so his goes first, then the next in line. */
    bool gone[kPtPlaces] = {false};
    for (int owed = side ? 0 : talks; owed; owed--) {
      int at = -1;
      for (int i = 0; i < s_pt.n[side]; i++)
        if (!gone[i] && (at < 0 || !s_pt.side[side][i])) at = i;
      if (at < 0) break;
      gone[at] = true;
      PascalUi_Notify("Talking took a turn", PascalTheme_Gold());
    }
    for (int i = 0; i < s_pt.n[side]; i++)
      if (!gone[i]) PutWord(kPtOrder + 2 * out++, s_pt.side[side][i]);
  }
  while (out < kPtPlaces) PutWord(kPtOrder + 2 * out++, 0xFFFF);
  for (int who = 0; who < kEnemies; who += 0x60) s_pt.saved[who / 0x60] = Word(kRecords + who + 8);
}
/* What an action has come to, weakest first; the highest of its blows counts, so one that lands undoes a miss. */
enum { kRes_None, kRes_Miss, kRes_Hit, kRes_Weak, kRes_Null, kRes_Repel };
static void Outcome(int result);
static void Judge(int target, int result);

/* The turn menu: what a member of the party does, asked when the turn arrives. The turn waits at $01:CAB0 until then. */
enum { kChoose_Do, kChoose_Skills, kChoose_Target, kChoose_Pass, kChoose_Items, kChoose_Comp, kChoose_Summon, kChoose_Return, kChoose_Replace };
enum { kLevel_Main, kLevel_Skills, kLevel_Targets, kPmRows = 40, kPmShown = 10, kBag = 0x0780, kBagSlots = 30 };
typedef struct Entry { char label[40]; int kind, action, skill, aim; } Entry;
static struct {
  bool open, done, released, bonus;
  int who, level, row, count;
  uint32_t since;
  char title[64], ask[64];
  Entry entries[kPmRows], chosen;
} s_pm;
bool PascalPress_IsOpen(void) { return s_pm.open; }

static void NameOfFighter(const PascalFighter *f, char *out, size_t size) {
  if (f->person) PascalScript_Name(&g_ram[0x0410 + 8 * (f->record / 0x60)], out, size);
  else {
    const char *name = PascalScript_NameOf(kPascalThing_Demon, f->demon);
    snprintf(out, size, "%s", name ? name : "");
  }
}
static Entry *Add(int kind, const char *label) {
  if (s_pm.count >= kPmRows) return &s_pm.entries[kPmRows - 1];
  Entry *e = &s_pm.entries[s_pm.count++];
  memset(e, 0, sizeof *e);
  e->kind = kind;
  snprintf(e->label, sizeof e->label, "%s", label);
  return e;
}
/* The spells and skills of a fighter that can be used now. */
static int Skills(int who, int *out) {
  int n = 0, all[32];
  if (who < 0x180) {
    const int person = Word(kRecords + who + 4) & 0x7FFF;
    const int list = person >= 1 && person <= 3 ? RomPtr(0x01AEDB + 2 * person)[0] | RomPtr(0x01AEDB + 2 * person)[1] << 8 : 0;
    const int wisdom = Word(kRecords + who + 0x12);
    const int learned = ((wisdom >> 1) + (wisdom & 1) + 2 * Word(kRecords + who + 0x0A) + Word(kRecords + who + 0x14)) >> 3;
    for (int i = 0; list && i < 32 && (i == 0 || i < learned); i++) {
      const int spell = *RomPtr(0x010000 | (list + i));
      if (spell == 0xFF) break;
      all[n++] = spell;
    }
  } else {
    for (int i = 0; i < 3; i++) all[n++] = Word(kRecords + who + 0x3E + 2 * i);
  }
  int kept = 0;
  for (int i = 0; i < n; i++) {
    PascalSkill skill;
    if (all[i] >= 0x76 || !PascalSkill_Read(all[i], &skill) || !skill.battle) continue;
    if (skill.effect == kPascalEffect_None || skill.target == kPascalTarget_None) continue;
    if (all[i] < 0x3E && (Word(kRecords + who + 2) & 0x0604 || skill.cost > Word(kRecords + who + 0x32))) continue;
    out[kept++] = all[i];
  }
  return kept;
}
/* The things in the bag that can be used in a fight, as the bag's places. */
static int Things(int *out) {
  int n = 0;
  for (int i = 0; i < kBagSlots; i++) {
    const int item = g_ram[kBag + 2 * i];
    PascalItem read;
    if (!g_ram[kBag + 2 * i + 1] || !PascalItem_Read(item, &read)) continue;
    if (read.type == kPascalItem_Use && read.battle && read.target != kPascalTarget_None) out[n++] = i;
  }
  return n;
}
static void ItemList(void) {
  s_pm.level = kLevel_Skills, s_pm.row = s_pm.count = 0;
  int places[kBagSlots];
  const int n = Things(places);
  for (int i = 0; i < n; i++) {
    const int item = g_ram[kBag + 2 * places[i]];
    const char *name = PascalScript_NameOf(kPascalThing_Item, item);
    char label[40];
    snprintf(label, sizeof label, "%s  x%d", name ? name : "?", g_ram[kBag + 2 * places[i] + 1]);
    Entry *e = Add(kChoose_Do, label);
    /* What the game keeps of the choice: the thing, and above it its place in the bag. */
    e->action = 8, e->skill = item | 2 * places[i] << 8;
  }
}
/* The computer: calling a demon from stock and sending one back, by the game's own rules ($01:8768, $943D, $9581). */
enum { kList = 0x0700, kListed = 6, kDemonsFrom = 0x180, kStockEnd = 0x600, kMoneyAt = 0x0405, kFlagsAt = 0x07C0 };
static bool FlagSet(int n) { return g_ram[kFlagsAt + n / 8] >> n % 8 & 1; }
static uint32_t Money(void) { return Word(kMoneyAt) | (uint32_t)g_ram[kMoneyAt + 2] << 16; }
static bool Listed(int record) {
  for (int i = 0; i < kListed; i++)
    if (Word(kList + 2 * i) == record) return true;
  return false;
}
static bool HasComp(void) { return FlagSet(2) && !(Word(kRecords + 2) & 0xF678) && !(g_ram[0x045A] & 0x80); }
static int Stock(int *out) {
  int n = 0;
  for (int r = kDemonsFrom; r < kStockEnd; r += 0x60)
    if ((Word(kRecords + r) & 0xC000) == 0x8000 && !(Word(kRecords + r + 2) & 0xE000) && !Listed(r)) out[n++] = r;
  return n;
}
static int Called(void) {
  int n = 0;
  for (int i = 0; i < kListed; i++) {
    const int r = Word(kList + 2 * i);
    if (r >= kDemonsFrom && r < kStockEnd) n++;
  }
  return n;
}
static const char *DemonName(int record) {
  const char *name = PascalScript_NameOf(kPascalThing_Demon, Word(kRecords + record + 4));
  return name ? name : "?";
}
/* Why it cannot be called, or NULL. */
static const char *Refusal(int record) {
  const int own = Word(kRecords + 0x1C), its = Word(kRecords + record + 0x1C);
  if ((own < 0x70 && its >= 0x91) || (own >= 0x91 && its < 0x70)) return "It will not come to you";
  if (Money() < (uint32_t)Word(kRecords + record + 0x0A) * 32) return "Not enough money";
  return NULL;
}
/* The party's turns still to come this round are [*first, *end). They are the side's, not a member's: calling or
 * sending back a demon changes who uses them and not how many there are. */
static void TurnsLeft(int *first, int *end) {
  *first = *end = Word(kPtTurn) / 2 + 1;
  while (*end < kPtPlaces && Word(kPtOrder + 2 * *end) < kEnemies) ++*end;
}
/* Who comes after `who` among those still there. */
static int Follower(int who) {
  int from = -1;
  for (int i = 0; i < s_pt.n[0]; i++)
    if (s_pt.side[0][i] == who) from = i;
  for (int i = 1; i <= s_pt.n[0]; i++) {
    const int next = s_pt.side[0][(from + i) % s_pt.n[0]];
    if (!(Word(kRecords + next + 2) & 0xC000)) return next;
  }
  return 0; /* the hero */
}
static bool Full(void) { return Called() >= (FlagSet(0xF0) ? 4 : 3); }
/* `swap` is for a demon taking another's place, which leaves the number called as it was. */
static void Summon(int record, bool swap) {
  int at = 0;
  while (at < kListed && !(Word(kList + 2 * at) & 0x8000)) at++;
  if (at == kListed || (!swap && Full()) || Refusal(record)) return;
  const uint32_t money = Money() - (uint32_t)Word(kRecords + record + 0x0A) * 32;
  PutWord(kMoneyAt, money & 0xFFFF);
  g_ram[kMoneyAt + 2] = (uint8_t)(money >> 16);
  /* Calling a demon of a side moves the hero a tenth towards it. */
  const int its = Word(kRecords + record + 0x1C);
  if (!(g_pascal_config.bug_fixes && PascalAlignment_Locked())) {
    int value = Word(kRecords + 0x1C), part = Word(0x0726), move = 0;
    if (its < 0x70 && value) move = -0x199A;
    if (its >= 0x91 && value < 0xFF) move = 0x199A;
    if (move) {
      const int32_t next = ((int32_t)value << 16 | part) + move;
      PutWord(0x0726, next & 0xFFFF);
      PutWord(kRecords + 0x1C, next >> 16);
      PutWord(kRecords + 0x60 + 0x1C, next >> 16);
    }
  }
  PutWord(kRecords + record, Word(kRecords + record) | 0x4000);
  PutWord(kList + 2 * at, record);
  PutWord(0x0516, Word(0x0516) + 1);
  /* The new demon is next, and the last in line goes without. */
  int first, end;
  TurnsLeft(&first, &end);
  for (int i = end - 1; i > first; i--) PutWord(kPtOrder + 2 * i, Word(kPtOrder + 2 * (i - 1)));
  if (end > first) PutWord(kPtOrder + 2 * first, record);
  bool known = false;
  for (int i = 0; i < s_pt.n[0]; i++) known |= s_pt.side[0][i] == record;
  if (!known && s_pt.n[0] < kPtPlaces) s_pt.side[0][s_pt.n[0]++] = record;
  s_pt.saved[record / 0x60] = 0;
}
/* A demon sent back has no more turns this round. */
static void Return(int record) {
  int n = 0;
  for (int i = 0; i < kListed; i++)
    if (Word(kList + 2 * i) != record) PutWord(kList + 2 * n++, Word(kList + 2 * i));
  while (n < kListed) PutWord(kList + 2 * n++, 0xFFFF);
  PutWord(kRecords + record, Word(kRecords + record) & 0xBFFF);
  PutWord(kRecords + record + 2, Word(kRecords + record + 2) & 0xF000);
  PutWord(kRecords + record + 8, 0);
  PutWord(0x0516, Word(0x0516) - 1);
  s_pt.guard[record / 0x60] = false;
  int left = 0;
  for (int i = 0; i < s_pt.n[0]; i++)
    if (s_pt.side[0][i] != record) s_pt.side[0][left++] = s_pt.side[0][i];
  s_pt.n[0] = left;
  if (s_pt.next[0] >= left) s_pt.next[0] = 0;
  /* Its turns go to those next in line. */
  int first, end, kept[kPtPlaces], count = 0;
  TurnsLeft(&first, &end);
  for (int i = first; i < end; i++)
    if (Word(kPtOrder + 2 * i) != record) kept[count++] = Word(kPtOrder + 2 * i);
  while (count < end - first) {
    const int last = count ? kept[count - 1] : Word(kPtActing);
    kept[count++] = Follower(last);
  }
  for (int i = 0; i < count; i++) PutWord(kPtOrder + 2 * (first + i), kept[i]);
}
static void SummonList(void) {
  s_pm.level = kLevel_Skills, s_pm.row = s_pm.count = 0;
  int stock[12];
  const int n = Stock(stock);
  for (int i = 0; i < n; i++) {
    char label[40];
    snprintf(label, sizeof label, "%s  %d %s", DemonName(stock[i]), Word(kRecords + stock[i] + 0x0A) * 32,
             PascalItem_MaccaNow() ? "Mc" : "Yen");
    Add(kChoose_Summon, label)->aim = stock[i];
  }
}
/* With no room, which demon makes way. The one coming is kept in `aim`, the one leaving in `skill`. */
static void ReplaceList(int coming) {
  s_pm.level = kLevel_Skills, s_pm.row = s_pm.count = 0;
  snprintf(s_pm.title, sizeof s_pm.title, "Who makes way for %s?", DemonName(coming));
  for (int i = 0; i < kListed; i++) {
    const int r = Word(kList + 2 * i);
    if (r < kDemonsFrom || r >= kStockEnd) continue;
    Entry *e = Add(kChoose_Replace, DemonName(r));
    e->aim = coming, e->skill = r;
  }
}
static void MainList(void) {
  s_pm.level = kLevel_Main, s_pm.row = s_pm.count = 0;
  memcpy(s_pm.title, s_pm.ask, sizeof s_pm.title);
  const int who = s_pm.who;
  Add(kChoose_Do, who < 0x180 ? "Sword" : "Attack")->action = 1;
  if (who < 0x180 && Word(kRecords + who + 0x44) < 0xB0) Add(kChoose_Do, "Gun")->action = 2;
  int skills[32];
  if (Skills(who, skills)) Add(kChoose_Skills, who < 0x180 ? "Magic" : "Skills");
  int stock[12];
  if (who == 0 && HasComp() && Stock(stock)) Add(kChoose_Comp, "Comp");
  if (who < 0x180) {
    int places[kBagSlots];
    if (Things(places)) Add(kChoose_Items, "Item");
    Add(kChoose_Do, "Defend")->action = 0x10;
  }
  /* As in Nocturne, it is the demon that sends itself back. */
  if (who >= kDemonsFrom && HasComp()) Add(kChoose_Return, "Return")->aim = who;
  Add(kChoose_Pass, "Pass");
}
static void SkillList(void) {
  s_pm.level = kLevel_Skills, s_pm.row = s_pm.count = 0;
  int skills[32];
  const int n = Skills(s_pm.who, skills);
  for (int i = 0; i < n && i < kPmRows; i++) {
    const char *name = PascalScript_NameOf(kPascalThing_Skill, skills[i]);
    char label[40];
    if (skills[i] < 0x3E) snprintf(label, sizeof label, "%s  %d MP", name ? name : "?", PascalSkill_Cost(skills[i]));
    else snprintf(label, sizeof label, "%s", name ? name : "?");
    Entry *e = Add(kChoose_Do, label);
    e->action = skills[i] < 0x3E ? 4 : 2, e->skill = skills[i];
  }
}
/* Asks whom, if there is a choice to make. Returns false if there is none. */
static bool TargetList(Entry what) {
  PascalBattle battle;
  if (!PascalBattle_Read(&battle)) return false;
  if (what.action == 0x10) return false;
  PascalSkill skill = {0};
  if (what.action == 8) {
    PascalItem item;
    if (PascalItem_Read(what.skill & 0xFF, &item)) skill.target = item.target;
  } else if (what.skill || what.action == 4) {
    PascalSkill_Read(what.skill, &skill);
  }
  const bool ally = skill.target == kPascalTarget_Ally || skill.target == kPascalTarget_Ailing ||
                    skill.target == kPascalTarget_Person;
  const bool own = ally || skill.target == kPascalTarget_Party || skill.target == kPascalTarget_Self;
  if (ally) {
    s_pm.level = kLevel_Targets, s_pm.row = s_pm.count = 0;
    for (int i = 0; i < PASCAL_PARTY; i++) {
      const PascalFighter *f = &battle.party[i];
      if (f->record < 0 || (skill.target == kPascalTarget_Person && !f->person)) continue;
      char name[32] = "", label[40];
      NameOfFighter(f, name, sizeof name);
      snprintf(label, sizeof label, "%s  %d/%d", name, f->hp, f->max_hp);
      Entry *e = Add(kChoose_Target, label);
      e->action = what.action, e->skill = what.skill, e->aim = f->record;
    }
    return s_pm.count > 0;
  }
  if (!own && skill.target != kPascalTarget_AllEnemies && battle.foes[0].active && battle.foes[1].active) {
    s_pm.level = kLevel_Targets, s_pm.row = s_pm.count = 0;
    for (int g = 0; g < 2; g++) {
      const char *name = PascalScript_NameOf(battle.foes[g].boss ? kPascalThing_Boss : kPascalThing_Demon, battle.foes[g].demon);
      Entry *e = Add(kChoose_Target, name ? name : "Enemy");
      e->action = what.action, e->skill = what.skill, e->aim = 2 * g;
    }
    return true;
  }
  return false;
}
static void Choose(Entry e) {
  if (e.kind == kChoose_Do) {
    if (TargetList(e)) return; /* now asking whom */
    PascalBattle battle;
    e.aim = PascalBattle_Read(&battle) && !battle.foes[0].active ? 2 : 0;
  }
  s_pm.chosen = e, s_pm.done = true;
}
static void Apply(void) {
  const int who = s_pm.who, high = Word(kRecords + who + 8) & 0xFF00;
  const Entry e = s_pm.chosen;
  s_pm.open = false;
  if (e.kind == kChoose_Summon || e.kind == kChoose_Return || e.kind == kChoose_Replace) {
    /* It takes the hero's turn. */
    char text[64];
    snprintf(text, sizeof text, "%s %s", DemonName(e.aim), e.kind == kChoose_Return ? "returned" : "summoned");
    PutWord(kRecords + who + 8, high);
    if (e.kind == kChoose_Replace) Return(e.skill);
    if (e.kind == kChoose_Return) Return(e.aim);
    else Summon(e.aim, e.kind == kChoose_Replace);
    PascalUi_PartyMoved();
    PascalUi_Notify(text, PascalTheme_Gold());
    return;
  }
  if (e.kind == kChoose_Pass) {
    /* A full turn passed becomes a bonus turn for the next in line. A bonus turn passed is used up. */
    const int at = Word(kPtTurn) / 2;
    const bool was_bonus = at < kPtPlaces && s_pt.extra[at];
    PutWord(kRecords + who + 8, high);
    if (!was_bonus) Outcome(kRes_Weak);
    PascalUi_Notify("Passed", PascalTheme_Gold());
    return;
  }
  if (e.action == 0x10) {
    /* A turn with only the defending mark still strikes when it is given in the middle of a round: no action is
     * left for the turn, and the mark is put on before the next one. */
    PutWord(kRecords + who + 8, high);
    s_pt.guard[who / 0x60] = true;
    PascalUi_Notify("Defending", PascalTheme_Gold());
    return;
  }
  PutWord(kRecords + who + 8, high | e.action);
  if (e.action == 8) PutWord(kRecords + who + 0x58, e.skill);
  else if (e.skill) PutWord(kRecords + who + 0x58, (Word(kRecords + who + 0x58) & 0xFF00) | e.skill);
  PutWord(kRecords + who + 0x5C, e.aim);
}
static bool OpenMenu(int who) {
  PascalBattle battle;
  if (!PascalConfig_IsWide() || !PascalBattle_Read(&battle)) return false;
  const PascalFighter *f = NULL;
  for (int i = 0; i < PASCAL_PARTY; i++)
    if (battle.party[i].record == who && battle.party[i].alive) f = &battle.party[i];
  if (!f) return false;
  char name[32] = "";
  NameOfFighter(f, name, sizeof name);
  memset(&s_pm, 0, sizeof s_pm);
  s_pm.who = who, s_pm.open = true, s_pm.since = SDL_GetTicks();
  const int at = Word(kPtTurn) / 2;
  s_pm.bonus = at < kPtPlaces && s_pt.extra[at];
  snprintf(s_pm.ask, sizeof s_pm.ask, "What will %s do?", name);
  MainList();
  return true;
}
/* $01:CAB0. Returns that address to stay there for a while, else 0. */
uint32 PascalPress_TurnStart(CpuState *cpu, int who) {
  enum { kWaitHere = 0x01CAB0, kLine = 1364 };
  if (who >= 0x900) return 0;
  if (s_pm.open && s_pm.who == who) {
    if (!s_pm.released) {
      cpu_add_aot_master_cycles(cpu, kLine); /* so that time passes and pictures are made */
      return kWaitHere;
    }
    Apply();
    s_pt.answered = true, s_pt.answered_who = who, s_pt.answered_turn = Word(kPtTurn);
    return 0;
  }
  /* The same turn can pass here twice, once interpreted and once compiled. It is asked about once. */
  if (s_pt.answered && s_pt.answered_who == who && s_pt.answered_turn == Word(kPtTurn)) return 0;
  s_pt.answered = false;
  /* The game drops the defending mark once the defender's turn is over, which here is in the middle of the round. */
  s_pt.guard[who / 0x60] = false;
  for (int i = 0; i < 0x600 / 0x60; i++)
    if (s_pt.guard[i]) PutWord(kRecords + 0x60 * i + 8, (Word(kRecords + 0x60 * i + 8) & 0xFF00) | 0x10);
  s_pt.result = 0, s_pt.live = true;
  memset(s_pt.taken, 0, sizeof s_pt.taken);
  const int action = Word(kRecords + who + 8), *saved = &s_pt.saved[who / 0x60];
  if (action & 0xFF) s_pt.saved[who / 0x60] = action;
  else if (*saved) PutWord(kRecords + who + 8, *saved);
  if (who < kEnemies && !(Word(kRecords + who + 2) & 0xF078) && OpenMenu(who)) return kWaitHere;
  return 0;
}
static bool Covered(void) {
  return PascalMenu_IsOpen() || PascalBook_IsOpen() || snes_rewind_is_open() || snes_savestate_menu_is_open();
}
static void Press(PascalAction action) {
  if (!s_pm.open || s_pm.done || Covered() || SDL_GetTicks() - s_pm.since < 300) return;
  if (action == kPascalAction_Up) s_pm.row = (s_pm.row + s_pm.count - 1) % s_pm.count;
  if (action == kPascalAction_Down) s_pm.row = (s_pm.row + 1) % s_pm.count;
  if (action == kPascalAction_Cancel && s_pm.level != kLevel_Main) MainList();
  if (action != kPascalAction_Confirm) return;
  const Entry e = s_pm.entries[s_pm.row];
  if (e.kind == kChoose_Skills) SkillList();
  else if (e.kind == kChoose_Items) ItemList();
  else if (e.kind == kChoose_Comp) SummonList();
  else if (e.kind == kChoose_Summon && Refusal(e.aim)) PascalUi_Notify(Refusal(e.aim), PascalTheme_Gold());
  else if (e.kind == kChoose_Summon && Full()) ReplaceList(e.aim);
  else if (e.kind == kChoose_Summon || e.kind == kChoose_Return || e.kind == kChoose_Replace) s_pm.chosen = e, s_pm.done = true;
  else if (e.kind == kChoose_Target) s_pm.chosen = e, s_pm.done = true;
  else Choose(e);
}
bool PascalPress_HandleEvent(const SDL_Event *event) {
  if (!s_pm.open || Covered() || event->type != SDL_EVENT_KEY_DOWN) return false;
  const PascalAction action = PascalControls_ForKey(PascalControls_KeyOf(event), true);
  /* Only what moves through the menu is taken. Saving, loading, rewinding and the rest go on as ever. */
  if (action != kPascalAction_Up && action != kPascalAction_Down && action != kPascalAction_Confirm &&
      (action != kPascalAction_Cancel || s_pm.level == kLevel_Main)) return false;
  if (!event->key.repeat) Press(action);
  return true;
}
/* Controllers, and letting the turn go on once nothing is held, so that the choosing button does not reach the game. */
void PascalPress_Poll(void) {
  static const PascalAction kActions[] = {kPascalAction_Up, kPascalAction_Down, kPascalAction_Confirm, kPascalAction_Cancel};
  static bool before[4];
  bool any = false;
  for (int i = 0; i < 4; i++) {
    const bool now = PascalMenuPad_HoldsOnPage(kActions[i]);
    if (now && !before[i]) Press(kActions[i]);
    before[i] = now, any |= now;
  }
  int keys = 0;
  const uint8_t *held = (const uint8_t *)SDL_GetKeyboardState(&keys);
  for (int i = 0; i < keys; i++) any |= held[i] != 0;
  if (s_pm.done && !any) s_pm.released = true;
  PascalBattle battle;
  if (!PascalBattle_Read(&battle)) {
    PascalPress_Reset(); /* nothing of a battle outlasts it */
    const bool want = g_pascal_config.press_turn && PascalConfig_IsWide();
    if (want != s_on) s_on = want, PascalDifficulty_Apply();
  }
}
/* Turn icons: one for each turn the acting side has left, the current one included. Bonus turns blink. */
static void DrawIcons(PascalPaint *p) {
  PascalBattle battle;
  if (!s_pt.live || !PascalBattle_Read(&battle) || !battle.fighting) return;
  const int now = Word(kPtTurn) / 2;
  if (now >= kPtPlaces || Word(kPtOrder + 2 * now) >= 0x900) return;
  const int side = SideOf(Word(kPtOrder + 2 * now));
  bool extra[kPtPlaces];
  int count = 0;
  /* A weakness or a penalty has already spent the current action: its place is taken by the bonus turn. */
  for (int i = now + (s_pt.result >= kRes_Weak || s_pt.result == kRes_Miss); i < kPtPlaces; i++) {
    const int who = Word(kPtOrder + 2 * i);
    if (who >= 0x900 || SideOf(who) != side) break;
    if (!(Word(kRecords + who + 2) & 0xC000)) extra[count++] = s_pt.extra[i];
  }
  if (!count) return;
  /* A little above the last member's card, kept clear of the message window. */
  const float label = 110, step = count > 6 ? 204.0f / count : 34, w = label + step * count + 16;
  const float x = p->width - w - 24, y = 710;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, 56, 0);
  PascalPaint_TextFit(p, kPascalFace_Strong, 30, x + 18, y + 13, label - 24, kPascalAlign_Left, PascalTheme_Text(),
                      side ? "Enemy" : "Party");
  const bool lit = SDL_GetTicks() / 300 % 2;
  const float half = step < 30 ? step * 0.4f : 13;
  for (int i = 0; i < count; i++) {
    const float cx = x + label + step * i + step / 2, cy = y + 28;
    const PascalPoint corners[] = {{cx, cy - 17}, {cx + half, cy}, {cx, cy + 17}, {cx - half, cy}};
    PascalPaint_Shape(p, corners, 4, !extra[i] ? (side ? 0xFFE0564A : 0xFFF2F4FF) : lit ? 0xFFFFD24A : 0xFF6E5A20);
  }
}
bool PascalPress_Asking(void) { return s_pm.open; }
/* Drawn as the game's own fight menu: a column of buttons at the top right, and the question in the message window. */
void PascalPress_Draw(PascalFrame *frame) {
  DrawIcons(&frame->paint);
  if (!s_pm.open || s_pm.done) return;
  PascalPaint *p = &frame->paint;
  enum { kWidth = 250, kHeight = 54, kGap = 8 };
  const float width = s_pm.level == kLevel_Main ? kWidth : 360;
  const float step = kHeight + kGap;
  const int first = s_pm.row < kPmShown ? 0 : s_pm.row - kPmShown + 1;
  const float x = frame->view_x + frame->view_w - frame->margin - width;
  for (int i = first; i < s_pm.count && i < first + kPmShown; i++) {
    const bool chosen = i == s_pm.row;
    const float shift = chosen ? 14 : 0, y = frame->margin + step * (i - first);
    char text[40];
    size_t c = 0;
    for (; s_pm.entries[i].label[c] && c < sizeof text - 1; c++) text[c] = (char)SDL_toupper((unsigned char)s_pm.entries[i].label[c]);
    text[c] = 0;
    PascalUi_Box(p, chosen ? kPascalBox_Chosen : kPascalBox_Button, x - shift, y, width + shift, kHeight,
                 PascalTheme_Edge());
    PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + (width - shift) / 2, y + 9, width - 40, kPascalAlign_Center,
                        PascalTheme_Text(), text);
  }
  /* Where the game's own message window stands, whose foot moves with the shape of the screen. */
  const float bw = fminf(1180, p->width - 2 * frame->margin), bx = (p->width - bw) / 2;
  const float by = frame->view_y + frame->view_h - 18 - 130;
  PascalUi_Box(p, kPascalBox_Window, bx, by, bw, 130, 0);
  if (s_pm.bonus)
    PascalPaint_TextFit(p, kPascalFace_Strong, 34, bx + 26, by + 22, bw - 52, kPascalAlign_Left, PascalTheme_Gold(),
                        "Bonus turn!");
  PascalPaint_TextFit(p, kPascalFace_Strong, 34, bx + 26, by + (s_pm.bonus ? 66 : 22), bw - 52, kPascalAlign_Left,
                      PascalTheme_Text(), s_pm.title);
}
/* The turns as they were before the action, to start over from when a later blow changes what it came to. */
static struct { int list[kPtPlaces], turn, order[kPtPlaces], bonus[2], next[2]; bool extra[kPtPlaces]; } s_was;

static void WriteList(const int *list, int count) {
  for (int i = 0; i < kPtPlaces; i++) PutWord(kPtOrder + 2 * i, i < count ? list[i] : 0xFFFF);
}
static void AddBonus(int side, int *list, int count, int actor) {
  PascalBattle battle;
  if (!PascalBattle_Read(&battle)) return;
  int n = s_pt.n[side];
  if (!side) {
    n = 0;
    for (int i = 0; i < PASCAL_PARTY; i++) n += battle.party[i].record >= 0 && battle.party[i].alive;
  }
  if (!n || s_pt.bonus[side] >= n || count >= kPtPlaces) return;
  int at = 1;
  while (at < count && SideOf(list[at]) == side) at++;
  /* Next in line, as in Nocturne, passing over those who have fallen or left. */
  int chosen = -1;
  for (int tries = 0; tries < s_pt.n[side] && chosen < 0; tries++) {
    const int who = s_pt.side[side][s_pt.next[side]++ % s_pt.n[side]];
    if (Word(kRecords + who + 2) & 0xC000) continue;
    if (side) chosen = who;
    else
      for (int i = 0; i < PASCAL_PARTY; i++)
        if (battle.party[i].record == who && battle.party[i].alive) chosen = who;
  }
  if (chosen < 0) return;
  s_pt.bonus[side]++;
  memmove(&list[at + 1], &list[at], (size_t)(count - at) * sizeof *list);
  memmove(&s_pt.order[at + 1], &s_pt.order[at], (size_t)(count - at) * sizeof *s_pt.order);
  memmove(&s_pt.extra[at + 1], &s_pt.extra[at], (size_t)(count - at) * sizeof *s_pt.extra);
  list[at] = chosen, s_pt.order[at] = 0, s_pt.extra[at] = true, count++;
  WriteList(list, count);
}
/* Takes up to `lost` of the side's turns after the current one, from the end, where the bonus turns are. */
static void LoseTurns(int side, int *list, int count, int lost) {
  int end = 1;
  while (end < count && SideOf(list[end]) == side) end++;
  if (lost > end - 1) lost = end - 1;
  if (lost <= 0) return;
  memmove(&list[end - lost], &list[end], (size_t)(count - end) * sizeof *list);
  memmove(&s_pt.order[end - lost], &s_pt.order[end], (size_t)(count - end) * sizeof *s_pt.order);
  memmove(&s_pt.extra[end - lost], &s_pt.extra[end], (size_t)(count - end) * sizeof *s_pt.extra);
  WriteList(list, count - lost);
}
static void Outcome(int result) {
  const int actor = Word(kPtActing);
  if (!s_on || !s_pt.live || actor >= 0x900 || result == s_pt.result) return;
  const int side = SideOf(actor);
  if (s_pt.result == kRes_None) {
    /* Drop the turns already taken, so that the current one is first, and keep a copy of the rest. */
    int list[kPtPlaces], count = 0;
    const int first = Word(kPtTurn) / 2;
    for (int i = first; i < kPtPlaces && Word(kPtOrder + 2 * i) != 0xFFFF; i++) list[count++] = Word(kPtOrder + 2 * i);
    if (count < 1 || list[0] != actor) return;
    memmove(s_pt.order, &s_pt.order[first], (size_t)(kPtPlaces - first) * sizeof *s_pt.order);
    memmove(s_pt.extra, &s_pt.extra[first], (size_t)(kPtPlaces - first) * sizeof *s_pt.extra);
    for (int i = kPtPlaces - first; i < kPtPlaces; i++) s_pt.order[i] = 0, s_pt.extra[i] = false;
    WriteList(list, count);
    PutWord(kPtTurn, 0);
    for (int i = 0; i < kPtPlaces; i++) s_was.list[i] = i < count ? list[i] : 0xFFFF;
    memcpy(s_was.order, s_pt.order, sizeof s_was.order), memcpy(s_was.extra, s_pt.extra, sizeof s_was.extra);
    memcpy(s_was.bonus, s_pt.bonus, sizeof s_was.bonus), memcpy(s_was.next, s_pt.next, sizeof s_was.next);
  }
  s_pt.result = result;
  s_pt.answered = false; /* the list has been rewritten */
  int list[kPtPlaces], count = 0;
  while (count < kPtPlaces && s_was.list[count] != 0xFFFF) list[count] = s_was.list[count], count++;
  memcpy(s_pt.order, s_was.order, sizeof s_was.order), memcpy(s_pt.extra, s_was.extra, sizeof s_was.extra);
  memcpy(s_pt.bonus, s_was.bonus, sizeof s_was.bonus), memcpy(s_pt.next, s_was.next, sizeof s_was.next);
  WriteList(list, count);
  if (result == kRes_Weak) AddBonus(side, list, count, actor);
  if (result == kRes_Miss || result == kRes_Null) {
    LoseTurns(side, list, count, 1);
    PascalUi_Notify(result == kRes_Miss ? "Missed: an extra turn lost" : "No effect: an extra turn lost", PascalTheme_Bad());
  }
  if (result == kRes_Repel) {
    LoseTurns(side, list, count, kPtPlaces);
    PascalUi_Notify("Turned back: the phase ends", PascalTheme_Bad());
  }
}
/* For one target a blow that lands undoes a miss. Across targets a penalty counts over a weakness, as in Nocturne. */
static void Judge(int target, int result) {
  static const int kWeight[] = {0, 3, 1, 2, 4, 5}; /* none, miss, hit, weak, null, repel */
  if (target < 0 || target >= 0x900) return;
  uint8_t *const own = &s_pt.taken[target / 0x60];
  if (result <= *own) return;
  *own = (uint8_t)result;
  int overall = kRes_None;
  for (int i = 0; i < kPtSlots; i++)
    if (kWeight[s_pt.taken[i]] > kWeight[overall]) overall = s_pt.taken[i];
  Outcome(overall);
}
static void PressBlow(int target, int kind) {
  const int actor = Word(kPtActing);
  if (!s_on || kind & 0x8000 || target >= 0x900 || actor >= 0x900) return;
  if (SideOf(target) == SideOf(actor)) return; /* help, or what has been thrown back */
  const PascalAffinityKind a = PascalBattle_OwnAffinity(target, (PascalKind)(kind & 15)).kind;
  int result = a == kPascalAffinity_Null ? kRes_Null
               : a == kPascalAffinity_Repel || a == kPascalAffinity_Drain ? kRes_Repel
               : a == kPascalAffinity_Weak ? kRes_Weak : kRes_Hit;
  Judge(target, result);
}
/* $01:D078, an attack or spell has just missed. */
uint32 PascalHook_Miss(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  const int target = Word(0x051A), actor = Word(kPtActing);
  if (s_on && target < 0x900 && actor < 0x900 && SideOf(target) != SideOf(actor)) Judge(target, kRes_Miss);
  return 0;
}

/* $01:BD10 and $01:BD13: a talk has ended and the battle goes on. A talk that failed badly does not come this way: the
 * game has already given the enemy a round to itself. */
uint32 PascalHook_TalkOver(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  if (s_on) s_pt.talks++;
  return 0;
}
/* $01:BD2E, a talk ends the battle, and $01:BBFD, the party tries to run: nothing is owed after either. */
uint32 PascalHook_TalkForgotten(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  s_pt.talks = 0;
  return 0;
}

/* $01:BDD9, Fight: about to ask every member for an order before the round. Each is given an attack here instead, which
 * only says that they take part, and the game goes on from $01:BEDA as if the orders had been confirmed. Each is
 * asked when their turn comes. */
uint32 PascalHook_OrdersGiven(CpuState *cpu, uint32 pc24) {
  enum { kMembers = 6, kList = 0x0700, kAsked = 0x0500, kRefused = 0x0ED2, kGroup = 0x0512, kTargets = 0x105C,
         kStatus = 0x1002, kCommand = 0x1008, kCannotAct = 0xF070, kAttack = 0x0001 };
  (void)cpu, (void)pc24;
  if (!s_on || !PascalConfig_IsWide()) return 0;
  const int group = (int16_t)Word(kGroup) > 0 ? Word(kGroup) : 2;
  for (int i = 0; i < kMembers; i++) {
    const int record = Word(kList + 2 * i);
    if (record & 0x8000) break;
    if (Word(kStatus + record) & kCannotAct) continue;
    PutWord(kCommand + record, (Word(kCommand + record) & 0xFF00) | kAttack);
    PutWord(kTargets + record, group);
  }
  PutWord(kAsked, 2 * kMembers);
  PutWord(kRefused, 0);
  return 0x01BEDA;
}
/* $01:D78C, about to look up how the target takes a blow that landed. */
uint32 PascalHook_Blow(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  const int target = g_ram[kTarget] | g_ram[kTarget + 1] << 8, kind = g_ram[kKindOfBlow] | g_ram[kKindOfBlow + 1] << 8;
  PressBlow(target, kind);
  if (target < kEnemies || target >= kRecordsEnd || kind & 0x8000) return 0;
  const int number = g_ram[kRecords + target + kNumber] | g_ram[kRecords + target + kNumber + 1] << 8;
  Note(number & 0xFF, number >= kFirstBoss, (PascalKind)(kind & 15));
  return 0;
}

static uint8_t *Slot(void) {
  const int at = (g_ram[kFile] | g_ram[kFile + 1] << 8) + kFree;
  return g_sram && at + kFreeSize <= g_sram_size ? g_sram + at : NULL;
}

/* $02:D450, when all of a save file has been written, and $02:D4AF, when all of one has been read. */
uint32 PascalHook_Saved(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  uint8_t *slot = Slot();
  if (slot) memcpy(slot, &s_memory, sizeof(s_memory));
  return 0;
}

uint32 PascalHook_Loaded(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  const uint8_t *slot = Slot();
  if (slot) Take(slot);
  PascalRun_Loaded();
  PascalAchievements_SaveLoaded();
  return 0;
}

/* ---- Save states, rewinding and run-ahead ---- */

static const char kStateMark[8] = "PASCMEM";
enum { kStateSize = sizeof(kStateMark) + sizeof(Memory) };

/* What Press Turn keeps outside the game's memory. A turn can be waiting on its menu in the moment that is kept, so the
 * menu goes with it. A state has this block only while Press Turn is on, before the record of what has been seen. */
static const char kPressMark[8] = "PASCPRS";
enum { kPressSize = sizeof(kPressMark) + sizeof(s_pt) + sizeof(s_pm) + sizeof(s_was) };

void PascalPress_Reset(void) {
  memset(&s_pt, 0, sizeof s_pt), memset(&s_pm, 0, sizeof s_pm), memset(&s_was, 0, sizeof s_was);
}

size_t PascalPress_StateSize(const void *state, size_t size) {
  return size > kPressSize && !memcmp((const uint8_t *)state + size - kPressSize, kPressMark, sizeof(kPressMark))
      ? kPressSize : 0;
}

void PascalPress_SaveState(SaveLoadInfo *sli) {
  if (!s_on) return;
  char mark[sizeof(kPressMark)];
  memcpy(mark, kPressMark, sizeof(mark));
  sli->func(sli, mark, sizeof(mark));
  sli->func(sli, &s_pt, sizeof(s_pt));
  sli->func(sli, &s_pm, sizeof(s_pm));
  sli->func(sli, &s_was, sizeof(s_was));
}

/* Before PascalMemory_LoadState, which expects nothing but its own record to be left. */
void PascalPress_LoadState(SaveLoadInfo *sli) {
  PascalPress_Reset();
  s_on = false; /* a state without the block is of a battle, or a walk, without Press Turn */
  const size_t left = RtlStateBytesRemaining(sli);
  if (left != kPressSize + kStateSize && left != kPressSize) return;
  char mark[sizeof(kPressMark)];
  sli->func(sli, mark, sizeof(mark));
  sli->func(sli, &s_pt, sizeof(s_pt));
  sli->func(sli, &s_pm, sizeof(s_pm));
  sli->func(sli, &s_was, sizeof(s_was));
  if (!g_pascal_config.press_turn) { /* read past it: with Press Turn off nothing here may stay */
    PascalPress_Reset();
    return;
  }
  s_on = true;
  s_pm.since = SDL_GetTicks();
}

/* After a state is loaded and the interface has forgotten what it saw: its list of the party may be behind. */
void PascalPress_StateLoaded(void) {
  PascalDifficulty_Apply();
  if (s_on && s_pt.live) PascalUi_PartyMoved();
}

void PascalPress_Rollback(PascalRollback *r) {
  PascalRollback_Move(r, &s_on, sizeof(s_on));
  PascalRollback_Move(r, &s_pt, sizeof(s_pt));
  PascalRollback_Move(r, &s_pm, sizeof(s_pm));
  PascalRollback_Move(r, &s_was, sizeof(s_was));
}



size_t PascalMemory_StateSize(const void *state, size_t size) {
  return size > kStateSize && !memcmp((const uint8_t *)state + size - kStateSize, kStateMark, sizeof(kStateMark))
      ? kStateSize : 0;
}

void PascalMemory_SaveState(SaveLoadInfo *sli) {
  char mark[sizeof(kStateMark)];
  memcpy(mark, kStateMark, sizeof(mark));
  sli->func(sli, mark, sizeof(mark));
  sli->func(sli, &s_memory, sizeof(s_memory));
}

void PascalMemory_LoadState(SaveLoadInfo *sli) {
  char mark[sizeof(kStateMark)];
  Memory memory;
  PascalMemory_Clear();
  if (RtlStateBytesRemaining(sli) != kStateSize) return;
  sli->func(sli, mark, sizeof(mark));
  sli->func(sli, &memory, sizeof(memory));
  if (!memcmp(mark, kStateMark, sizeof(mark))) Take(&memory);
}
