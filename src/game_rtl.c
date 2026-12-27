/*
 * How one frame of this game runs. The framework's beam driver
 * (runner/src/beam_frame_driver.h) does it: a frame is one picture, cut where
 * vertical blank begins, with interrupts taken where the beam meets them.
 * What this game needs on top of that is in patches/tasks.c.
 */

#include "game_rtl.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "gfx/layers.h"
#include "gfx/soften.h"
#include "patches/auto_walk.h"
#include "patches/battle_names.h"
#include "patches/demon_memory.h"
#include "patches/game_state.h"
#include "patches/gameplay.h"
#include "patches/roster.h"
#include "patches/run.h"
#include "patches/tap.h"
#include "patches/tasks.h"
#include "remaster/log.h"
#include "remaster/remaster.h"
#include "remaster/ui.h"
#include "ui/narrate.h"
#include "ui/script.h"

void GameRunOneFrame(void)
{
    snes_beam_frame_driver_run_frame();
}

void GameDrawPpuFrame(void)
{
    PascalLayers_DrawFrame();
}

/* What this port remembers about the moments before no longer holds. */
static void ForgetThePast(bool session_reset)
{
    PascalScript_Forget();
    PascalUi_ForgetAlignment();
    PascalUi_ForgetWindows();
    PascalUi_ForgetParty();
    PascalLog_Forget(session_reset);
    PascalRemaster_Forget(session_reset);
    PascalSoften_Forget();
    PascalLayers_Forget();
    PascalNarrate_Forget();
    PascalWalk_Forget();
    PascalTap_Forget();
    PascalGameplay_Forget();
    PascalBattleNames_Forget();
    PascalRoster_Forget();
    PascalGameState_Forget();
}

void GameSessionReset(void)
{
    snes_beam_frame_driver_reset();
    PascalTasks_Reset();
    PascalMemory_Clear();
    ForgetThePast(true);
}

/* The framework's part, then ours. */
static void SaveState(struct SaveLoadInfo *sli)
{
    snes_beam_frame_driver_state_save(sli);
    PascalMemory_SaveState(sli);
}

static void LoadState(struct SaveLoadInfo *sli, uint32_t version)
{
    snes_beam_frame_driver_state_load(sli, version);
    PascalMemory_LoadState(sli);
}

/* Asked right before a state is loaded. The framework expects nothing after its part. */
static bool StateIsSound(const void *data, size_t size)
{
    if (!RtlIsRollbackLoad()) PascalRun_StateComes();
    return snes_beam_frame_driver_state_preflight(data, data ? size - PascalMemory_StateSize(data, size) : size);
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
    PascalBattleNames_Rollback(r);
    PascalRoster_Rollback(r);
    PascalGameState_Rollback(r);
    PascalScript_Rollback(r);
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
};
