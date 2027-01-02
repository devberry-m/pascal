/*
 * How one frame of this game runs. The framework's beam driver
 * (runner/src/beam_frame_driver.h) does it: a frame is one picture, cut where
 * vertical blank begins, with interrupts taken where the beam meets them.
 * What this game needs on top of that is in patches/tasks.c.
 */

#include "game_rtl.h"

#include <string.h>

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "gfx/layers.h"
#include "gfx/soften.h"
#include "patches/auto_walk.h"
#include "patches/battle_names.h"
#include "patches/demon_memory.h"
#include "patches/game_state.h"
#include "patches/gameplay.h"
#include "patches/randomizer.h"
#include "patches/roster.h"
#include "patches/run.h"
#include "patches/spell_fixes.h"
#include "patches/tap.h"
#include "patches/tasks.h"
#include "remaster/classic.h"
#include "remaster/log.h"
#include "remaster/lower.h"
#include "remaster/page.h"
#include "remaster/remaster.h"
#include "remaster/ui.h"
#include "snes/ppu.h"
#include "ui/achievements.h"
#include "ui/narrate.h"
#include "ui/overlay.h"
#include "ui/script.h"

/* The Terminal copies a save file over several frames and marks it last. The mark is always the same, so what an
 * interrupted copy leaves of two saves would count as one. Between frames everybody gets to see the files as they were
 * before; the unfinished ones wait here for the next frame. */
enum { kFilesSize = 2 * 0x1000 };
static uint8_t s_unfinished[kFilesSize];

/* $02:D4BC copies for saving and for loading. A bank of the save memory as its target ($E2) tells which. */
static bool WritesFile(uint32_t pc, const uint8_t *ram)
{
    enum { kTargetBank = 0xE2, kSaveMemory = 0x70 };
    pc &= 0x7FFFFF;
    if (pc >= 0x02D4BC && pc <= 0x02D4CE) return ram[kTargetBank] == kSaveMemory;
    return (pc >= 0x02D3F7 && pc <= 0x02D457) || (pc >= 0x02D4CF && pc <= 0x02D4E9);
}

static bool IsWritingFile(void)
{
    uint32_t pc;
    bool wai;
    snes_beam_frame_driver_get_position(&pc, &wai);
    return WritesFile(pc, g_ram);
}

/* The question closes after "Yes", for some frames, and the game then saves without asking again. All that time the
 * task's last wait is one of these two. */
static bool IsAboutToSave(const uint8_t *ram)
{
    enum { kBank = 0x1900, kAddress = 0x190C, kTasks = 3, kNo = 0x0A58, kSaves = 0x0E0E /* or loads */,
           kBoxCloses = 0x0F8AC2, kBoxClosed = 0x0F8AF2 };
    if (ram[kNo] || !ram[kSaves]) return false;
    for (int task = 0; task < kTasks; task++) {
        const uint8_t *at = ram + kAddress + 2 * task;
        const int wait = (ram[kBank + task] & 0x7F) << 16 | at[1] << 8 | at[0];
        if (wait == kBoxCloses || wait == kBoxClosed) return true;
    }
    return false;
}

/* A state of such a moment would write a file as soon as it is loaded, also one that is newer by then. */
static bool StateIsAllowed(void)
{
    return RtlIsRollbackSave() || RtlIsRollbackLoad() || (!IsWritingFile() && !IsAboutToSave(g_ram));
}

void GameFinishSaving(void)
{
    enum { kMost = 120 };
    for (int i = 0; i < kMost && !StateIsAllowed(); i++) RtlRunFrame(0);
}

void GameRunOneFrame(void)
{
    static uint8_t before[kFilesSize];
    if (RtlSpeculativeFrame()) PascalGameplay_BeforeFrame();
    const bool files = g_sram && g_sram_size >= kFilesSize;
    if (files) {
        memcpy(before, g_sram, kFilesSize);
        if (IsWritingFile()) memcpy(g_sram, s_unfinished, kFilesSize);
    }
    snes_beam_frame_driver_run_frame();
    if (files && IsWritingFile()) {
        memcpy(s_unfinished, g_sram, kFilesSize);
        memcpy(g_sram, before, kFilesSize);
    }
}

void GameDrawPpuFrame(void)
{
    PascalLayers_DrawFrame();
    if (!PpuPixelsRequested()) PascalOverlay_ObserveFrame();
}

/* What this port remembers about the moments before no longer holds. */
static void ForgetThePast(bool session_reset)
{
    PascalScript_Forget();
    PascalUi_ForgetAlignment();
    PascalUi_ForgetWindows();
    PascalUi_ForgetParty();
    PascalUi_ForgetFusion();
    PascalUi_ForgetFight();
    PascalPage_Forget();
    PascalClassic_Forget();
    PascalLog_Forget(session_reset);
    PascalRemaster_Forget(session_reset);
    PascalLower_Forget();
    PascalSoften_Forget();
    PascalLayers_Forget();
    PascalNarrate_Forget();
    PascalWalk_Forget();
    PascalTap_Forget();
    PascalGameplay_Forget();
    PascalSpells_Forget();
    PascalRun_Forget(session_reset);
    PascalBattleNames_Forget();
    PascalRoster_Forget();
    PascalGameState_Forget();
}

void GameSessionReset(void)
{
    snes_beam_frame_driver_reset();
    PascalTasks_Reset();
    PascalMemory_Clear();
    PascalPress_Reset();
    ForgetThePast(true);
    PascalAchievements_Restarted();
}

/* The framework's part, then ours. */
static void SaveState(struct SaveLoadInfo *sli)
{
    snes_beam_frame_driver_state_save(sli);
    PascalPress_SaveState(sli);
    PascalMemory_SaveState(sli);
}

static void LoadState(struct SaveLoadInfo *sli, uint32_t version)
{
    snes_beam_frame_driver_state_load(sli, version);
    PascalPress_LoadState(sli);
    PascalMemory_LoadState(sli);
}

/* States from before 0.1.3 can be of a moment in which a file is written. The framework's part begins with a mark, its
 * size and the address at which the game goes on. */
static bool StateWritesFile(const uint8_t *data, size_t size)
{
    uint32_t pc;
    size_t ram;
    const size_t at = RtlSnapshotGuestLayout(NULL, &ram);
    if (!at || at > size || size - at < 3 * sizeof(pc) || ram > at || at - ram < sizeof(g_ram)) return true;
    memcpy(&pc, data + at + 2 * sizeof(pc), sizeof(pc));
    return WritesFile(pc, data + ram) || IsAboutToSave(data + ram);
}

/* Asked right before a state is loaded. The framework expects nothing after its part. */
static bool StateIsSound(const void *data, size_t size)
{
    size_t ours = data ? PascalMemory_StateSize(data, size) : 0;
    if (data) ours += PascalPress_StateSize(data, size - ours);
    if (!snes_beam_frame_driver_state_preflight(data, size - ours))
        return false;
    if (RtlIsRollbackLoad()) return true;
    if (StateWritesFile((const uint8_t *)data, size)) return false;
    PascalRun_StateComes();
    return true;
}

static void RollbackUnfinished(PascalRollback *r)
{
    uint8_t writing = IsWritingFile();
    PascalRollback_Move(r, &writing, sizeof(writing));
    const bool most = !r->in && !r->out; /* asked for the size */
    if (writing || most) PascalRollback_Move(r, s_unfinished, sizeof(s_unfinished));
}

/* Host-side hook and task state across a run-ahead rollback. */
static void RunRollback(PascalRollback *r)
{
    uint32_t mark = 0x52425350u;
    PascalRollback_Move(r, &mark, sizeof(mark));
    if (r->in && mark != 0x52425350u) { r->ok = false; return; }
    PascalTasks_Rollback(r);
    PascalWalk_Rollback(r);
    PascalTap_Rollback(r);
    PascalGameplay_Rollback(r);
    PascalSpells_Rollback(r);
    PascalRun_Rollback(r);
    PascalBattleNames_Rollback(r);
    PascalRoster_Rollback(r);
    PascalGameState_Rollback(r);
    PascalScript_Rollback(r);
    PascalPress_Rollback(r);
    RollbackUnfinished(r);
}

static size_t ExecStateBound(void)
{
    PascalRollback r = {.ok = true};
    RunRollback(&r);
    return r.at;
}

static size_t ExecStateSave(void *out, size_t capacity)
{
    PascalRollback r = {.out = (uint8_t *)out, .size = capacity, .ok = out != NULL};
    RunRollback(&r);
    return r.ok ? r.at : 0;
}

static int ExecStateLoad(const void *in, size_t size)
{
    PascalRollback r = {.in = (const uint8_t *)in, .size = size, .ok = in != NULL};
    RunRollback(&r);
    return r.ok && r.at == size;
}

static void OnStateLoaded(uint32_t version)
{
    snes_beam_frame_driver_state_loaded(version);
    if (RtlIsRollbackLoad()) return; /* ExecStateLoad puts the live frame state back */
    PascalTasks_Reset();
    ForgetThePast(false);
    PascalRun_StateLoaded();
    PascalAchievements_StateLoaded(PascalRun_IsResuming());
    PascalPress_StateLoaded();
    PascalRandomizer_Update();
}

const RtlGameInfo kGameInfo = {
    .title = "pascal",
    .initialize = &PascalTasks_Init,
    .run_frame = &GameRunOneFrame,
    .draw_ppu_frame = &GameDrawPpuFrame,
    .save_name_prefix = "save",
    .session_reset = &GameSessionReset,
    .hardware_reset = &GameSessionReset,
    .state_save_extra = &SaveState,
    .state_load_extra = &LoadState,
    .on_state_loaded = &OnStateLoaded,
    .exec_state_bound = &ExecStateBound,
    .exec_state_save = &ExecStateSave,
    .exec_state_load = &ExecStateLoad,
    .snapshot_guard_identity = &snes_beam_frame_driver_state_identity,
    .snapshot_preflight = &StateIsSound,
    .snapshot_allowed = &StateIsAllowed,
};
