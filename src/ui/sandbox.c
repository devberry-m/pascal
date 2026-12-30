#include "ui/sandbox.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "config.h"
#include "config/options.h"
#include "config/runtime_config.h"
#include "desktop/host_main.h"
#include "desktop/presentation_history.h"
#include "game/sandbox_save.h"
#include "game_rtl.h"
#include "patches/game_state.h"
#include "patches/gameplay.h"
#include "patches/run.h"

extern void snes_rewind_clear(void);

/* The save files of the player's own game, for the way back: the file they came from may be out of reach by then. */
static uint8_t *s_main;
static char s_main_root[RTL_SAVE_PATH_MAX];
static bool s_on;

bool PascalSandbox_IsOn(void) { return s_on; }

/* What the host's Reset key does; the cartridge's save memory is kept. */
static void Reset(void) {
  RtlReset(1);
  snes_rewind_clear();
  SnesPresentationHistoryClear();
  snesrecomp_desktop_request_clock_reset();
}

static bool FirstFileIsEmpty(void) {
  for (int i = 0; i < kPascalSandboxSaveSize; i++)
    if (g_sram[i]) return false;
  return true;
}

/* Where one of the game's tasks sleeps. */
static bool WaitsAt(int first, uint32_t address) {
  enum { kBank = 0x1900, kAddress = 0x190C, kTasks = 3 };
  for (int task = first; task < kTasks; task++) {
    const uint8_t *at = &g_ram[kAddress + 2 * task];
    if ((uint32_t)(at[0] | at[1] << 8 | g_ram[kBank + task] << 16) == address) return true;
  }
  return false;
}

/* The button that leads on from the pages before the game: "Continue", the first file and "Yes". */
static uint32_t WayIn(int frame) {
  enum { kStart = 0x008, kRight = 0x080, kA = 0x100, kTitleMenu = 0x0FC9E0, kPress = 4, kEvery = 24 };
  static int in_menu;
  in_menu = WaitsAt(0, kTitleMenu) ? in_menu + 1 : 0;
  if (in_menu && in_menu <= kEvery) return in_menu > kPress && in_menu <= 2 * kPress ? kRight : 0;
  if (frame % kEvery >= kPress) return 0;
  return in_menu || WaitsAt(0, 0x0F88D9) || WaitsAt(0, 0x0F8A2B) ? kA : kStart;
}

/* Runs through the logos, the title and the page of the files without showing them, until the party stands in the
 * dungeon. If that does not come about, the player is left where it got to. */
static void GoOnFromFirstFile(void) {
  enum { kMost = 60 * 60, kSettled = 90 };
  int settled = 0;
  RtlAudioSetFastForward(true);
  for (int frame = 0; frame < kMost && settled < kSettled; frame++) {
    PascalGameState state;
    PascalGameState_Read(&state);
    settled = state.in_game && state.exploring ? settled + 1 : 0;
    PascalGameplay_BeforeFrame();
    RtlRunFrame(state.in_game ? 0 : WayIn(frame));
  }
  RtlAudioSetFastForward(false);
  snesrecomp_desktop_request_clock_reset();
}

/* False if there is a file but it cannot be read: it would be replaced later. */
static bool ReadSandbox(void) {
  char path[RTL_SAVE_PATH_MAX];
  RtlSetSaveRoot("saves/sandbox");
  RtlEnsureSaveDir();
  RtlSramFilePath(path, sizeof(path));
  if (!path[0]) return false;
  FILE *file = fopen(path, "rb");
  if (!file) {
    if (errno != ENOENT) return false;
    memset(g_sram, 0, (size_t)g_sram_size);
    return true;
  }
  const size_t size = fread(g_sram, 1, (size_t)g_sram_size, file);
  return fclose(file) == 0 && size == (size_t)g_sram_size;
}

static void RestoreMain(void) {
  RtlSetSaveRoot(s_main_root[0] ? s_main_root : "saves");
  memcpy(g_sram, s_main, (size_t)g_sram_size);
  free(s_main);
  s_main = NULL;
}

static void UseSandboxPreset(void) {
  const PascalRuntimeConfig kept = g_pascal_config;
  PascalPreset_Use(kPascalPreset_Experimental);
  g_pascal_config.english = kept.english;
  g_pascal_config.script = kept.script;
  g_pascal_config.pad_layout = kept.pad_layout;
  g_pascal_config.less_flashing = kept.less_flashing;
  g_pascal_config.readable_font = kept.readable_font;
  g_pascal_config.speech = kept.speech;
  g_pascal_config.menu_sounds = kept.menu_sounds;
  g_pascal_config.second_screen = kept.second_screen;
  g_pascal_config.difficulty = 1;
  g_pascal_config.damage_taken = 100;
  g_pascal_config.damage_dealt = 100;
  g_pascal_config.experience = 100;
  g_pascal_config.money = 100;
  g_pascal_config.level_cap = 0;
  g_pascal_config.battle_items = 0;
  g_pascal_config.party_demons = 0;
  g_pascal_config.nuzlocke = 0;
  g_pascal_config.randomizer = 0;
  g_pascal_config.random_demons = 0;
  g_pascal_config.seed = 0;
}

static bool Fits(void) { return g_sram && g_sram_size >= kPascalSandboxSaveSize; }

bool PascalSandbox_Enter(void) {
  if (s_on || !Fits()) return false;
  GameFinishSaving();
  PascalRun_FlushStore();
  if (g_config.autosave && PascalRun_IsOn()) RtlSaveLoad(kSaveLoad_Save, 0);
  if (!RtlTryWriteSram()) {
    fprintf(stderr, "[pascal] the game's save could not be written, so the Demo Sandbox stays closed\n");
    return false;
  }
  const char *root = RtlSaveRoot();
  snprintf(s_main_root, sizeof(s_main_root), "%s", root && root[0] ? root : "saves");
  s_main = malloc((size_t)g_sram_size);
  if (!s_main) return false;
  memcpy(s_main, g_sram, (size_t)g_sram_size);
  if (!ReadSandbox()) {
    fprintf(stderr, "[pascal] the Demo Sandbox's save could not be read, so it stays closed\n");
    RestoreMain();
    return false;
  }
  s_on = true;
  PascalConfig_Hold(true);
  UseSandboxPreset();
  if (FirstFileIsEmpty()) memcpy(g_sram, kPascalSandboxSave, kPascalSandboxSaveSize);
  Reset();
  GoOnFromFirstFile();
  return true;
}

void PascalSandbox_StartOver(void) {
  if (!s_on) return;
  GameFinishSaving();
  memcpy(g_sram, kPascalSandboxSave, kPascalSandboxSaveSize);
  Reset();
  GoOnFromFirstFile();
}

void PascalSandbox_Leave(void) {
  if (!s_on) return;
  GameFinishSaving();
  PascalRun_FlushStore();
  if (!RtlTryWriteSram()) fprintf(stderr, "[pascal] the Demo Sandbox's save could not be written\n");
  s_on = false;
  RestoreMain();
  PascalConfig_Hold(false);
  Reset();
}
