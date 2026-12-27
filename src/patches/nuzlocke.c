#include "patches/nuzlocke.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "mod_hook.h"
#include "patches/arm.h"
#include "patches/game_state.h"
#include "patches/run.h"
#include "remaster/ui.h"
#include "ui/script.h"

enum {
  kMode = 0x0400, kInBattle = 0x0040,
  kTarget = 0x051A, kParty = 0x0700, kPartySize = 6, kFound = 0x0E00,
  kRecords = 0x1000, kRecordSize = 0x60, kDemons = 0x180, kDemonsEnd = 0x600,
};
enum { kState = 0x00, kAilments = 0x02, kNumber = 0x04 };   /* fields of a record */
enum { kPresent = 0x8000, kFallen = 0xC000 };

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}
static int Field(int record, int field) { return Word(kRecords + record + field); }

/* ---- One demon for each area ---- */

/* $03:AA2A, about to compare the number of demons in the computer with the room there. In a talk, an area that has
 * given its demon leaves no room. The story's own demons are asked for outside of battle. */
uint32 PascalHook_RoomForDemon(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  if (!(g_ram[kMode] & kInBattle) || !PascalRun_AreaUsed(PascalRun_Area())) return 0;
  g_ram[kFound] = 0xFF;
  PascalUi_Notify("Nuzlocke: you already recruited a demon in this area", PascalTheme_Dim());
  return 0;
}

/* $01:BD4A, a demon joins after a talk. */
uint32 PascalHook_DemonJoins(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  PascalRun_UseArea(PascalRun_Area());
  return 0;
}

/* ---- A demon that falls is gone ---- */

/* The game has taken it out of the party. */
static void Bury(int record) {
  const int demon = Field(record, kNumber) & 0xFF;
  PascalRun_Lose(record);
  PascalRun_FreeRecord(record);
  SetWord(kRecords + record + kState, 0);
  char text[64];
  const char *name = PascalUi_NameOf(kPascalThing_Demon, demon);
  snprintf(text, sizeof(text), "%s is gone for good", name ? name : "Your demon");
  PascalUi_Notify(text, PascalTheme_Bad());
}

static bool HasFallen(int record) {
  return record >= kDemons && record < kDemonsEnd && Field(record, kState) & kPresent &&
         Field(record, kAilments) & kFallen;
}

/* The game is about to say who has fallen, and then waits for a button. The loss must be in the save files by then, or
 * whoever closes the program at that moment gets the demon back. */
static void Falls(int record) {
  if (HasFallen(record)) PascalRun_Lose(record);
}

/* $01:D36B, in a battle. */
uint32 PascalHook_TargetFalls(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  Falls(Word(kTarget));
  return 0;
}

/* $01:F1F8, somebody gives their life for the others, and $00:D452, while walking. The record is in X. */
uint32 PascalHook_ActorFalls(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  Falls(cpu->X);
  return 0;
}

/* $01:D37D, when the game has taken the fallen demon out of the party. */
uint32 PascalHook_DemonFell(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  if (HasFallen(Word(kTarget))) Bury(Word(kTarget));
  return 0;
}

/* $01:F20F, when a demon has given its life for the others and the game has taken it out of the party. */
uint32 PascalHook_DemonGaveItself(CpuState *cpu, uint32 pc24) {
  enum { kActor = 0x0715 };
  (void)cpu, (void)pc24;
  if (HasFallen(Word(kActor))) Bury(Word(kActor));
  return 0;
}

/* Those that fell in another way, as by poison. */
static void BuryOthers(void) {
  for (int record = kDemons; record < kDemonsEnd; record += kRecordSize) {
    if (!HasFallen(record)) continue;
    int kept = 0, party[kPartySize];
    for (int i = 0; i < kPartySize; i++)
      if (Word(kParty + 2 * i) != record) party[kept++] = Word(kParty + 2 * i);
    while (kept < kPartySize) party[kept++] = 0xFFFF;
    for (int i = 0; i < kPartySize; i++) SetWord(kParty + 2 * i, party[i]);
    Bury(record);
  }
}

void PascalNuzlocke_Update(void) {
  const bool on = PascalRun_IsOn() && PascalRun_IsNuzlocke();
  ARM(on, 0x03AA2A, 0x01BD4A, 0x01D36B, 0x01D37D, 0x01F1F8, 0x01F20F, 0x00D452);
  if (!on) return;
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!(g_ram[kMode] & kInBattle) && (state.exploring || (state.outdoors && PascalGameState_Idle()))) BuryOthers();
}
