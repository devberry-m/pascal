#include "patches/run.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config.h"
#include "config/runtime_config.h"
#include "desktop/sdl_compat.h"
#include "game/difficulty.h"
#include "game/places.h"
#include "game_rtl.h"
#include "mod_hook.h"
#include "patches/game_state.h"
#include "recomp_persistence/atomic_file.h"
#include "remaster/ui.h"

/* 56 bytes from $0728 on. The game clears them at its start and saves them as part of $0700-$07FF; nothing of it reads
 * or writes them. */
enum { kRun = 0x0728, kAreas = 224, kPlaces = 160 /* the rest are districts */, kLastLost = 16 };
typedef struct Run {
  uint8_t mark[2];
  uint8_t flags;
  uint8_t lost;           /* 255 for any more */
  uint8_t number[2];      /* the seed, which two playthroughs may share */
  uint8_t areas[kAreas / 8];
  uint8_t last[kLastLost]; /* demons, the latest first */
  uint8_t items_used;     /* in this battle */
  uint8_t own[2];         /* with the number, tells Nuzlocke runs apart. 0 for games that are none */
  uint8_t falling[2];     /* a bit for each demon whose fall is taken down, but which the game still has to remove */
  uint8_t pending;       /* one bit per story item held for a full bag */
} Run;
_Static_assert(sizeof(Run) == 0x38, "the run fills what the game leaves free");
/* The last two are notes: that the whole playthrough so far was on Hard or Merciless, and with random items and demons.
 * RecompLauncher's list for Pascal has rules about the mark, the flags and lost, so they have to stay where they are. */
enum { kFlag_Nuzlocke = 1, kFlag_Left = 4, kFlag_Hard = 8, kFlag_Random = 16, kNotes = kFlag_Hard | kFlag_Random };
static const uint8_t kMark[2] = {'R', 1};

/* In a save file of 0x1000 bytes. */
enum { kFiles = 2, kFileSize = 0x1000, kFileParty = 0x000, kFileRun = 0x028, kFileRecords = 0x100 };
enum { kRecords = 0x1000, kDemons = 0x180, kDemonsEnd = 0x600, kRecordSize = 0x60 };
enum { kState = 0x00, kNumber = 0x04, kPartySize = 6 };

static Run *Now(void) { return (Run *)(g_ram + kRun); }
static bool Is(const Run *r) { return !memcmp(r->mark, kMark, sizeof(kMark)); }
static bool RestIsZero(const Run *r) {
  const uint8_t *bytes = (const uint8_t *)r;
  for (size_t i = 0; i + 1 < sizeof(*r); i++)
    if (bytes[i]) return false;
  return true;
}

static uint8_t s_items_used;
static bool s_was_on, s_loaded_file;

bool PascalRun_IsOn(void) {
  PascalGameState state;
  PascalGameState_Read(&state);
  return state.in_game;
}

int PascalRun_Number(void) { return Is(Now()) ? Now()->number[0] | Now()->number[1] << 8 : 0; }

int PascalRun_Take(void) {
  enum { kRandom = 0x0ED5, kHeroName = 0x0410, kNameSize = 8 };
  if (PascalRun_Number()) return PascalRun_Number();
  /* The game's own chance is still at its start when the hero gets a name, but nobody takes equally long to get there.
   * A recording of the same buttons comes to the same number. */
  uint32_t h = 2166136261u;
  for (int i = 0; i < 5; i++) h = (h ^ g_ram[kRandom + i]) * 16777619u;
  for (int i = 0; i < kNameSize; i++) h = (h ^ g_ram[kHeroName + i]) * 16777619u;
  for (int i = 0; i < 4; i++) h = (h ^ ((uint32_t)snes_frame_counter >> 8 * i & 0xFF)) * 16777619u;
  h = (h ^ h >> 15) * 0x85EBCA6Bu;
  h ^= h >> 13;
  const int number = g_pascal_config.seed ? g_pascal_config.seed : (int)(h & 0xFFFF) | 1;
  *Now() = (Run){.mark = {kMark[0], kMark[1]}, .number = {(uint8_t)number, (uint8_t)(number >> 8)},
                 .items_used = s_items_used, .pending = (uint8_t)PascalRun_Pending()};
  return PascalRun_Number();
}

bool PascalRun_IsNuzlocke(void) { return Is(Now()) && Now()->flags & kFlag_Nuzlocke; }
bool PascalRun_WasNuzlocke(void) { return Is(Now()) && Now()->flags & kFlag_Left; }
bool PascalRun_MayGoBack(void) {
  if (!PascalRun_IsOn() || !PascalRun_IsNuzlocke()) return true;
  PascalUi_Notify("No rewinding or save states in a Nuzlocke run", PascalTheme_Dim());
  return false;
}

/* ---- Saves of the same run ---- */

/* A save file that has a run in it, or NULL. */
static uint8_t *AnyFile(int file) {
  if (!g_sram || (file + 1) * kFileSize > g_sram_size) return NULL;
  uint8_t *at = g_sram + file * kFileSize;
  return Is((Run *)(at + kFileRun)) ? at : NULL;
}

/* Whether it is the playthrough that is on. */
static bool IsNow(const Run *run) {
  return !memcmp(run->number, Now()->number, sizeof(run->number)) && !memcmp(run->own, Now()->own, sizeof(run->own));
}

static uint8_t *File(int file) {
  uint8_t *at = AnyFile(file);
  return at && IsNow((const Run *)(at + kFileRun)) ? at : NULL;
}

bool PascalRun_FileNote(int file, char *text, size_t size) {
  const uint8_t *at = AnyFile(file);
  const Run *run = at ? (const Run *)(at + kFileRun) : NULL;
  if (!run || !(run->flags & kFlag_Nuzlocke)) return false;
  if (run->lost) snprintf(text, size, "Nuzlocke run, %d lost", run->lost);
  else snprintf(text, size, "Nuzlocke run");
  return true;
}

static int Word(const uint8_t *at) { return at[0] | at[1] << 8; }

/* Out of the marching order and the computer of a save file. */
static void Remove(uint8_t *file, int demon) {
  for (int record = kDemons; record < kDemonsEnd; record += kRecordSize) {
    uint8_t *at = file + kFileRecords + record;
    if (!(Word(at + kState) & 0x8000) || Word(at + kNumber) != demon) continue;
    at[kState] = at[kState + 1] = 0;
    uint8_t *party = file + kFileParty;
    int kept = 0;
    for (int i = 0; i < kPartySize; i++)
      if (Word(party + 2 * i) != record) memmove(party + 2 * kept++, party + 2 * i, 2);
    memset(party + 2 * kept, 0xFF, (size_t)(2 * (kPartySize - kept)));
  }
}

/* Everything but the areas: a demon that joined after the file was saved is not in it, so its area is open again. */
static void WriteThrough(void) {
  for (int i = 0; i < kFiles; i++) {
    uint8_t *file = File(i);
    if (!file) continue;
    Run *saved = (Run *)(file + kFileRun);
    saved->flags = (uint8_t)((saved->flags & kNotes) | (Now()->flags & ~kNotes));
    saved->lost = Now()->lost;
    memcpy(saved->last, Now()->last, sizeof(saved->last));
  }
}

/* The framework writes the save files and the autosave when the program ends, and a program can end without that. The
 * next start would then know nothing of what has just happened. So both are written at once, or as soon as they can. */
static struct {
  bool files, autosave, told;
  int pause;
  Run run;                      /* whose autosave it is */
  char path[RTL_SAVE_PATH_MAX]; /* where it was. The Demo Sandbox has saves of its own */
} s_store;

static void StoreAutosave(void) {
  if (RtlSpeculativeFrame()) return;
  s_store.autosave = g_config.autosave;
  s_store.pause = 0;
  s_store.run = *Now();
  RtlSaveSlotPath(0, s_store.path, sizeof(s_store.path));
}

static void StoreFiles(void) {
  if (RtlSpeculativeFrame()) return;
  if (File(0) || File(1)) s_store.files = true;
  StoreAutosave();
}

/* A state of this moment in place of the one there, which stays if the new one cannot be written. Before the first save
 * at a Terminal it is all there is of the playthrough. */
static bool ReplaceState(const char *path) {
  FILE *old = path[0] ? fopen(path, "rb") : NULL;
  if (!old) return path[0] && errno == ENOENT;
  fclose(old);
  size_t size = RtlSaveSnapshotToMemory(NULL, 0);
  void *state = size ? malloc(size) : NULL;
  size = state ? RtlSaveSnapshotToMemory(state, size) : 0;
  const bool written = size && recomp_atomic_file_store(path, state, size);
  free(state);
  return written;
}

void PascalRun_Store(void) {
  enum { kAgain = 300 };
  if ((!s_store.files && !s_store.autosave) || RtlSpeculativeFrame() || (s_store.pause && s_store.pause--)) return;
  char path[RTL_SAVE_PATH_MAX];
  RtlSaveSlotPath(0, path, sizeof(path));
  if (strcmp(path, s_store.path)) {
    s_store.files = s_store.autosave = s_store.told = false;
    return;
  }
  if (s_store.files && RtlTryWriteSram()) s_store.files = false;
  if (!s_store.files && s_store.autosave && (!g_config.autosave || !IsNow(&s_store.run) || ReplaceState(path)))
    s_store.autosave = false;
  if (!s_store.files && !s_store.autosave) {
    s_store.told = false;
    return;
  }
  if (!s_store.told)
    PascalUi_Notify(s_store.files ? "Your save file could not be written. Trying again."
                                  : "Autosave failed. Trying again.", PascalTheme_Bad());
  s_store.told = true, s_store.pause = kAgain;
}

void PascalRun_FlushStore(void) {
  if (!s_store.files && !s_store.autosave) return;
  s_store.pause = 0;
  PascalRun_Store();
}

static void End(Run *run) { run->flags = (uint8_t)((run->flags & ~kFlag_Nuzlocke) | kFlag_Left); }

/* A standard game that began as a copy of a run. The run itself may go on, and must not take the copy for its own. */
static void EndCopy(Run *run) {
  End(run);
  run->own[0] = run->own[1] = 0;
}

void PascalRun_EndNuzlocke(void) {
  GameFinishSaving();
  if (!PascalRun_IsNuzlocke()) return;
  End(Now());
  WriteThrough();
  StoreFiles();
}

/* ---- Areas ---- */

int PascalRun_Area(void) {
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!state.in_game) return -1;
  if (state.outdoors) {
    const int district = PascalCity_DistrictNumber(state.x, state.y);
    return district < 0 || district >= kAreas - kPlaces ? -1 : kPlaces + district;
  }
  const int area = PascalPlaces_Area(state.x, state.y);
  return area < 0 || (area & 0xFF) >= kPlaces ? -1 : area & 0xFF;
}

bool PascalRun_AreaUsed(int area) {
  return Is(Now()) && area >= 0 && area < kAreas && Now()->areas[area / 8] >> area % 8 & 1;
}

void PascalRun_UseArea(int area) {
  if (!Is(Now()) || area < 0 || area >= kAreas) return;
  const uint8_t bit = (uint8_t)(1 << area % 8);
  if (Now()->areas[area / 8] & bit) return;
  Now()->areas[area / 8] |= bit;
  if (PascalRun_IsNuzlocke()) StoreAutosave();
}

/* Counting items and holding story gifts must not stamp a permanent Run header when challenge modes are off. */
int PascalRun_Pending(void) {
  return Is(Now()) || RestIsZero(Now()) ? Now()->pending & 0x1F : 0;
}

void PascalRun_SetPending(int mask) {
  if (!Is(Now()) && !RestIsZero(Now())) memset(Now(), 0, sizeof(*Now()));
  Now()->pending = (uint8_t)(mask & 0x1F);
}

int PascalRun_ItemsUsed(void) { return Is(Now()) ? Now()->items_used : s_items_used; }

void PascalRun_SetItemsUsed(int count) {
  const uint8_t clamped = (uint8_t)(count < 0 ? 0 : count < 255 ? count : 255);
  s_items_used = clamped;
  if (Is(Now())) Now()->items_used = clamped;
}

/* ---- Losses ---- */

static int FallingBit(int record) { return (record - kDemons) / kRecordSize; }

void PascalRun_Lose(int record) {
  if (!PascalRun_IsNuzlocke() || record < kDemons || record >= kDemonsEnd) return;
  Run *run = Now();
  const int bit = FallingBit(record), demon = g_ram[kRecords + record + kNumber];
  if (run->falling[bit / 8] >> bit % 8 & 1) return;
  run->falling[bit / 8] |= (uint8_t)(1 << bit % 8);
  if (run->lost < 255) run->lost++;
  memmove(run->last + 1, run->last, sizeof(run->last) - 1);
  run->last[0] = (uint8_t)demon;
  WriteThrough();
  for (int i = 0; i < kFiles; i++)
    if (File(i)) Remove(File(i), demon);
  StoreFiles();
}

void PascalRun_FreeRecord(int record) {
  const int bit = FallingBit(record);
  if (Is(Now()) && record >= kDemons && record < kDemonsEnd) Now()->falling[bit / 8] &= (uint8_t)~(1 << bit % 8);
}

int PascalRun_Lost(void) { return Is(Now()) ? Now()->lost : 0; }

int PascalRun_LostDemons(uint8_t *demons, int max) {
  int count = PascalRun_Lost();
  if (count > kLastLost) count = kLastLost;
  if (count > max) count = max;
  if (count > 0) memcpy(demons, Now()->last, (size_t)count);
  return count > 0 ? count : 0;
}

/* ---- A new game ---- */

bool PascalRun_AtStart(void) {
  enum { kMode = 0x0400, kInBattle = 0x40, kProgress = 0x07C0, kParkBattleWon = 1 << 6,
         kExperience = 0x100C, kMagnetite = 0x0409 };
  /* The arcade and dreams already set several bytes of flags. The first
   * mandatory battle sets flag 06 even when experience is disabled. */
  if (!PascalRun_IsOn() || (g_ram[kMode] & kInBattle) || (g_ram[kProgress] & kParkBattleWon)) return false;
  for (int i = 0; i < 4; i++) if (g_ram[kExperience + i]) return false;
  for (int i = 0; i < 4; i++) if (g_ram[kMagnetite + i]) return false;
  return true;
}

void PascalRun_BeginNuzlocke(void) {
  if (PascalRun_IsNuzlocke() || PascalRun_WasNuzlocke() || !PascalRun_AtStart()) return;
  PascalRun_Take();
  uint64_t time = SDL_GetPerformanceCounter();
  time = (time ^ time >> 29) * 0x9E3779B97F4A7C15u;
  Now()->own[0] = (uint8_t)(time >> 48) | 1;
  Now()->own[1] = (uint8_t)(time >> 56);
  Now()->flags |= kFlag_Nuzlocke;
  PascalUi_Notify("Nuzlocke run started", PascalTheme_Gold());
}

/* A note can only be made before the story begins. Once its setting is turned down it is gone for good. */
static void TakeNotes(void) {
  const PascalRuntimeConfig *c = &g_pascal_config;
  const int notes = (c->difficulty > kPascalDifficulty_Normal ? kFlag_Hard : 0) |
                    (c->randomizer && c->random_demons ? kFlag_Random : 0);
  if (notes && PascalRun_AtStart()) {
    PascalRun_Take();
    Now()->flags |= (uint8_t)notes;
  }
  if (Is(Now())) Now()->flags &= (uint8_t)(notes | ~kNotes);
}

void PascalRun_Update(void) {
  const bool on = PascalRun_IsOn();
  if (!on) {
    s_was_on = s_loaded_file = false;
    return;
  }
  const bool fresh = !s_was_on && !s_loaded_file;
  s_was_on = true;
  if (fresh && g_pascal_config.nuzlocke) PascalRun_BeginNuzlocke();
  TakeNotes();
}

/* ---- Loading ---- */

void PascalRun_Loaded(void) {
  s_loaded_file = true;
  s_was_on = true;
  s_items_used = Is(Now()) ? Now()->items_used : 0;
  if (PascalRun_IsNuzlocke()) PascalUi_Notify("Nuzlocke run", PascalTheme_Gold());
}

void PascalRun_Forget(bool session_reset) {
  if (session_reset) {
    s_items_used = 0;
    s_was_on = s_loaded_file = false;
  } else {
    s_items_used = Is(Now()) ? Now()->items_used : 0;
    s_was_on = PascalRun_IsOn();
    s_loaded_file = s_was_on;
  }
}

void PascalRun_Rollback(PascalRollback *r) {
  uint8_t state[3] = {s_items_used, s_was_on, s_loaded_file};
  PascalRollback_Move(r, state, sizeof(state));
  if (r->in && r->ok) {
    s_items_used = state[0];
    s_was_on = state[1] != 0;
    s_loaded_file = state[2] != 0;
  }
}

static bool s_resuming;

void PascalRun_Resuming(bool on) { s_resuming = on; }
bool PascalRun_IsResuming(void) { return s_resuming; }

/* A state also holds the save files, as they were when it was made. */
static uint8_t s_files[kFiles][kFileSize];
static bool s_kept;

void PascalRun_StateComes(void) {
  s_kept = g_sram && g_sram_size >= (int)sizeof(s_files);
  if (s_kept) memcpy(s_files, g_sram, sizeof(s_files));
}

static const Run *Kept(int file) {
  const Run *run = (const Run *)(s_files[file] + kFileRun);
  return s_kept && Is(run) ? run : NULL;
}

/* The files of a run stay as they are, or a state would bring back whom it has lost. Runs that only the state knows go
 * on as standard games, unless there is nothing yet that they could go back behind. */
static void KeepFiles(void) {
  const bool known = !s_resuming || Kept(0) || Kept(1);
  for (int i = 0; s_kept && i < kFiles; i++) {
    uint8_t *file = AnyFile(i);
    const Run *saved = Kept(i);
    if (saved && (saved->flags & (kFlag_Nuzlocke | kFlag_Left)))
      memcpy(g_sram + i * kFileSize, s_files[i], kFileSize);
    else if (known && file && ((Run *)(file + kFileRun))->flags & kFlag_Nuzlocke) EndCopy((Run *)(file + kFileRun));
  }
}

/* Whether one of the files, as they were before the state came, knows of a later point in the same run. */
static bool IsBehindFiles(void) {
  for (int i = 0; i < kFiles; i++) {
    const Run *run = Kept(i);
    if (!run || !IsNow(run)) continue;
    if (!(run->flags & kFlag_Nuzlocke) || run->lost > Now()->lost) return true;
    for (size_t k = 0; k < sizeof(run->areas); k++)
      if (run->areas[k] & ~Now()->areas[k]) return true;
  }
  return false;
}

void PascalRun_StateLoaded(void) {
  KeepFiles();
  const bool behind = IsBehindFiles();
  s_kept = false;
  if (!PascalRun_IsNuzlocke() || (s_resuming && !behind)) return;
  EndCopy(Now());
  PascalUi_Notify("Loaded from a save state: now a standard game", PascalTheme_Dim());
}
