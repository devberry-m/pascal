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

/* $01:D78C, about to look up how the target takes a blow that landed. */
uint32 PascalHook_Blow(CpuState *cpu, uint32 pc24) {
  (void)cpu, (void)pc24;
  const int target = g_ram[kTarget] | g_ram[kTarget + 1] << 8, kind = g_ram[kKindOfBlow] | g_ram[kKindOfBlow + 1] << 8;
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

/* ---- Save states ---- */

static const char kStateMark[8] = "PASCMEM";
enum { kStateSize = sizeof(kStateMark) + sizeof(Memory) };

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
