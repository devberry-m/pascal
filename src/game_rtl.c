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
#include "patches/auto_walk.h"
#include "patches/demon_memory.h"
#include "patches/tasks.h"
#include "remaster/ui.h"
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
static void ForgetThePast(void)
{
    PascalScript_Forget();
    PascalUi_ForgetAlignment();
    PascalWalk_Forget();
}

void GameSessionReset(void)
{
    snes_beam_frame_driver_reset();
    PascalTasks_Reset();
    PascalMemory_Clear();
    ForgetThePast();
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

/* The framework expects nothing after its part. */
static bool StateIsSound(const void *data, size_t size)
{
    return snes_beam_frame_driver_state_preflight(data, data ? size - PascalMemory_StateSize(data, size) : size);
}

static void OnStateLoaded(uint32_t version)
{
    snes_beam_frame_driver_state_loaded(version);
    PascalTasks_Reset();
    if (!RtlIsRollbackLoad()) ForgetThePast(); /* run-ahead loads a state every frame */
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
    .snapshot_guard_identity = &snes_beam_frame_driver_state_identity,
    .snapshot_preflight = &StateIsSound,
};
