#include "patches/limits.h"

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "mod_hook.h"
#include "patches/arm.h"
#include "patches/run.h"

enum {
  kMode = 0x0400, kInBattle = 0x40,
  kFound = 0x068A,                       /* how many are on the list of whom to call */
  kParty = 0x0700, kPlaces = 6,          /* six records in marching order, then FFFF */
  kActor = 0x0715,                       /* the record of who is being told what to do */
  kRecords = 0x1000, kFirstDemon = 0x180, kAction = 0x08, kUsesItem = 0x08,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

int PascalLimits_Items(void) {
  static const int kMost[] = {kPascalNoLimit, 5, 3, 1, 0};
  return kMost[g_pascal_config.battle_items];
}

int PascalLimits_Demons(void) {
  static const int kMost[] = {kPascalNoLimit, 2, 1, 0};
  return kMost[g_pascal_config.party_demons];
}

/* ---- Items in battle ---- */

/* Those the others have been told to use in this round. */
static int ItemsPlanned(void) {
  int count = 0;
  for (int i = 0; i < kPlaces; i++) {
    const int member = Word(kParty + 2 * i);
    if (member & 0x8000) break;
    count += member < kFirstDemon && member != Word(kActor) && g_ram[kRecords + member + kAction] & kUsesItem;
  }
  return count;
}

/* $01:A000, with what is in one place of the bag in A: the list for a battle takes it up if it is of use there. */
uint32 PascalHook_ItemForBattle(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  if (PascalRun_ItemsUsed() + ItemsPlanned() >= PascalLimits_Items()) cpu->A = 0; /* an empty place */
  return 0;
}

/* $01:CB16, about to take the item out of the bag that somebody uses in a battle. A is free. What demons ask for or
 * give in a talk goes another way. */
uint32 PascalHook_ItemUsed(CpuState *cpu, uint32 pc24) {
  enum { kDone = 0x5AA5 };
  (void)pc24;
  if (cpu->A == kDone) return 0;
  cpu->A = kDone;
  PascalRun_SetItemsUsed(PascalRun_ItemsUsed() + 1);
  return 0;
}

/* ---- Demons with the party ---- */

/* $01:9246, about to see whether there is anybody to call. */
uint32 PascalHook_AnybodyToCall(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  g_ram[kFound] = g_ram[kFound + 1] = 0;
  return 0;
}

/* $01:98C5 and $01:98FC, with the number of demons in X that are with the party, and then with those called in this
 * round. Four are always too many. */
uint32 PascalHook_DemonsHere(CpuState *cpu, uint32 pc24) {
  enum { kTooMany = 4 };
  (void)pc24;
  if (cpu->X >= PascalLimits_Demons()) cpu->X = kTooMany;
  return 0;
}

void PascalLimits_Apply(void) {
  ARM(PascalLimits_Items() != kPascalNoLimit, 0x01A000);
  ARM(true, 0x01CB16); /* A limit enabled mid-battle includes earlier uses. */
  ARM(!PascalLimits_Demons(), 0x019246);
  ARM(PascalLimits_Demons() != kPascalNoLimit, 0x0198C5, 0x0198FC);
}

void PascalLimits_Update(void) {
  if (PascalRun_ItemsUsed() && !(g_ram[kMode] & kInBattle)) PascalRun_SetItemsUsed(0);
}
