#include "ui/sandbox.h"

#include <stdio.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "config/runtime_config.h"
#include "desktop/host_main.h"
#include "desktop/presentation_history.h"
#include "game/sandbox_save.h"
#include "patches/game_state.h"
#include "patches/gameplay.h"

static bool s_on;

bool PascalSandbox_IsOn(void) { return s_on; }

/* What the host's Reset key does; the cartridge's save memory is kept. */
static void Reset(void) {
  RtlReset(1);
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

static void Load(const char *root) {
  RtlSetSaveRoot(root);
  RtlEnsureSaveDir();
  memset(g_sram, 0, (size_t)g_sram_size);
  RtlReadSram();
}

static bool Fits(void) { return g_sram && g_sram_size >= kPascalSandboxSaveSize; }

bool PascalSandbox_Enter(void) {
  if (s_on || !Fits()) return false;
  if (!RtlTryWriteSram()) {
    fprintf(stderr, "[pascal] the game's save could not be written, so the Demo Sandbox stays closed\n");
    return false;
  }
  s_on = true;
  PascalConfig_Hold(true);
  Load("saves/sandbox");
  if (FirstFileIsEmpty()) memcpy(g_sram, kPascalSandboxSave, kPascalSandboxSaveSize);
  Reset();
  GoOnFromFirstFile();
  return true;
}

void PascalSandbox_StartOver(void) {
  if (!s_on) return;
  memcpy(g_sram, kPascalSandboxSave, kPascalSandboxSaveSize);
  Reset();
  GoOnFromFirstFile();
}

void PascalSandbox_Leave(void) {
  if (!s_on) return;
  RtlTryWriteSram();
  s_on = false;
  Load("saves");
  PascalConfig_Hold(false);
  Reset();
}
