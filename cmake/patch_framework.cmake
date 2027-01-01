# Builds corrected copies of some framework files, leaving the submodules alone.
# Configuring fails if a file no longer has the text to correct, so that an
# update of the submodule cannot drop a correction silently.

function(pascal_replace_once text_var old new)
    string(FIND "${${text_var}}" "${old}" first)
    string(FIND "${${text_var}}" "${old}" last REVERSE)
    if(first EQUAL -1 OR NOT first EQUAL last)
        message(FATAL_ERROR "cmake/patch_framework.cmake no longer matches "
            "the submodules. Check whether its correction is still needed.")
    endif()
    string(REPLACE "${old}" "${new}" result "${${text_var}}")
    set(${text_var} "${result}" PARENT_SCOPE)
endfunction()

# pascal_correct(NAME OLD NEW [OLD NEW]...): compile a copy of runner/src/snes/NAME in which each NEW replaces its OLD.
function(pascal_correct name)
    set(source ${SNESRECOMP_ROOT}/runner/src/snes/${name})
    set(copy ${CMAKE_BINARY_DIR}/framework/${name})
    file(READ ${source} text)
    string(REPLACE "\r\n" "\n" text "${text}")
    math(EXPR last "${ARGC} - 1")
    foreach(i RANGE 1 ${last} 2)
        math(EXPR j "${i} + 1")
        pascal_replace_once(text "${ARGV${i}}" "${ARGV${j}}")
    endforeach()
    file(WRITE ${copy}.new "${text}")
    configure_file(${copy}.new ${copy} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
    get_property(definitions SOURCE ${source} PROPERTY COMPILE_DEFINITIONS)
    set_property(SOURCE ${copy} PROPERTY COMPILE_DEFINITIONS ${definitions})
    list(TRANSFORM SNESRECOMP_RUNNER_SOURCES REPLACE "^.*/snes/${name}$" "${copy}")
    set(SNESRECOMP_RUNNER_SOURCES "${SNESRECOMP_RUNNER_SOURCES}" PARENT_SCOPE)
endfunction()

# Compiled code gives an instruction it cannot run itself, such as a write to a
# hardware register, back to the interpreter. The framework then forgets the
# compiled routine and interprets the rest of it. This game writes to hardware
# registers inside its busiest loops, so most of its work stayed interpreted.
#
# The correction keeps a record of the routine that says "continue at the next
# instruction", a form the framework already uses for callers.
#
# The rest is about the loop in which the game waits for the next frame, three
# quarters of the console's time. The framework can skip through it, but never
# did here: its runs end at every line of the picture, before the oldest of the
# steps it compared with had been seen twice, and it refused wherever a timer
# interrupt was armed, even if none could come before the end of the run. When
# it did skip, a line's HDMA took a few clocks too many or too few, as it was
# placed in an instruction from before. Now it ends every run at the same clock
# as without skipping. It also looked up a debug switch at the start of every
# run, some 300 times in a frame.
pascal_correct(interp_bridge.c
"    if (slot >= 0 && cpu_entry_frame(slot, &e, &h, &t) && e == entry_s) {
        aot_resume_walk(slot, pc24 & 0xFFFFFFu, cpu->S, chain, 0);
        return;
    }"
"    /* An instruction handed back in place: its frame, live or just popped,
     * continues at whatever instruction comes next. */
    const int in_place = s_aot_resume_skip == (pc24 & 0xFFFFFFu);
    if (in_place && g_recomp_yield_popped_top == g_recomp_stack_top)
        slot = g_recomp_stack_top;
    if (slot >= 0 && cpu_entry_frame(slot, &e, &h, &t) && e == entry_s) {
        aot_resume_walk(slot, in_place ? 0 : pc24 & 0xFFFFFFu, cpu->S, chain, 0);
        return;
    }
    slot = g_recomp_stack_top - 1;"
"static void aot_resume_note_handback(uint32_t target_pc24, uint32_t site_pc24) {
    if (aot_resume_on() && cpu_dispatch_pc_matches(target_pc24, site_pc24))
        s_aot_resume_skip = target_pc24 & 0xFFFFFFu;
}"
"static void aot_resume_note_handback(uint32_t target_pc24, uint32_t site_pc24) {
    s_aot_resume_skip = aot_resume_on() && cpu_dispatch_pc_matches(target_pc24, site_pc24)
        ? target_pc24 & 0xFFFFFFu : 0xFFFFFFFFu;
}"
"static int bridge_idle_replay_allowed(const Interp816 *in, long period) {"
"static uint64_t s_lle_master_deadline;
/* Whether a timer interrupt can come before the end of the run. */
static int bridge_irq_in_run(void) {
    uint64_t match;
    if (!g_snes->hIrqEnabled && !g_snes->vIrqEnabled) return 0;
    if (g_snes->inIrq || snes_irq_match_at_beam(g_snes)) return 1;
    return snes_next_irq_master(g_snes, g_snes->beamMasterLast, &match) && match < s_lle_master_deadline;
}

static int bridge_idle_replay_allowed(const Interp816 *in, long period) {"
"if (!in->i && (g_snes->hIrqEnabled || g_snes->vIrqEnabled)) return 0;"
"if (!in->i && bridge_irq_in_run()) return 0;"
"!(irq_unmasked &&
                            (g_snes->hIrqEnabled || g_snes->vIrqEnabled))) {"
"!(irq_unmasked && bridge_irq_in_run())) {"
"            int idle_seen = 0;
" ""
"    const int wlog_state_sync = getenv(\"SNESRECOMP_WLOG_STATE\") != NULL;"
"    static int wlog_state_sync = -1;
    if (wlog_state_sync < 0) wlog_state_sync = getenv(\"SNESRECOMP_WLOG_STATE\") != NULL;"
"if (s_idle_poll_count && !idle_seen &&"
"if (s_idle_poll_count && old->idle_repeats >= now.idle_repeats &&"
"                    idle_seen = 1;
" ""
"uint8_t cyc, open_bus; } idle_cost[64];"
"uint8_t cyc, open_bus, op, i_before; __typeof__(s_last_insn) insn; } idle_cost[64];"
"            idle_cost[steps & 63].open_bus = cpu->open_bus;"
"            idle_cost[steps & 63].open_bus = cpu->open_bus;
            idle_cost[steps & 63].op = op;
            idle_cost[steps & 63].i_before = i_before;
            idle_cost[steps & 63].insn = s_last_insn;"
"                            uint64_t beam_event = idle_beam_event(g_snes);"
"                            uint64_t beam_event = idle_beam_event(g_snes);
                            uint32_t last_pc = 0;
                            uint8_t last_mf = 0, last_xf = 0;"
"                                cpu->master_cycles += idle_cost[e].master;"
"                                s_last_insn = idle_cost[e].insn;
                                s_last_insn.start = cpu->master_cycles;
                                last_pc = at->pc;
                                last_mf = at->mf;
                                last_xf = at->xf;
                                cpu->master_cycles += idle_cost[e].master;
                                if (irq_poll_sees_old_i(idle_cost[e].op))
                                    interp_bridge_irq_poll_sampled(cpu, idle_cost[e].i_before);"
"                            in.k = at->k; in.pc = (uint16_t)at->pc;"
"                            if (last_pc && g_interp_bridge_pc_hook)
                                g_interp_bridge_pc_hook(last_pc & 0xFFFFFFu, last_mf ? 1 : 0, last_xf ? 1 : 0);
                            in.k = at->k; in.pc = (uint16_t)at->pc;"
"lle_resume_set(at->pc, INTERP_RESUME_SITE_DEADLINE, in.sp);"
"lle_resume_set(at->pc, g_snes->inIrq && !irq_poll_i(cpu, in.i)
                                ? INTERP_RESUME_SITE_IRQ_PENDING : INTERP_RESUME_SITE_DEADLINE, in.sp);")

# In video mode 0 the fast renderer gave background 4 the layer number of
# background 2 (the second digit), so color math followed the wrong setting. The
# letter cursor of the name entry box is drawn with color math over background 4
# and was missing. The new numbers keep the order from front to back.
pascal_correct(ppu.c
"kMode0Hi[4] = { 0xc000, 0xb100, 0x3200, 0x3100 };
    static const PpuZbufType kMode0Lo[4] = { 0x8000, 0x7100, 0x1200, 0x1100 };"
"kMode0Hi[4] = { 0xc000, 0xb100, 0x4200, 0x3300 };
    static const PpuZbufType kMode0Lo[4] = { 0x8000, 0x7100, 0x2200, 0x1300 };")

# pascal_correct_source(TARGET SOURCE OLD NEW [OLD NEW]...): the same for a file
# that the framework has added to TARGET by its full path.
function(pascal_correct_source target source)
    get_filename_component(name ${source} NAME)
    get_filename_component(folder ${source} DIRECTORY)
    set(copy ${CMAKE_BINARY_DIR}/framework/${name})
    file(READ ${source} text)
    string(REPLACE "\r\n" "\n" text "${text}")
    math(EXPR last "${ARGC} - 1")
    foreach(old RANGE 2 ${last} 2)
        math(EXPR new "${old} + 1")
        pascal_replace_once(text "${ARGV${old}}" "${ARGV${new}}")
    endforeach()
    file(WRITE ${copy}.new "${text}")
    configure_file(${copy}.new ${copy} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
    get_property(definitions SOURCE ${source} PROPERTY COMPILE_DEFINITIONS)
    set_property(SOURCE ${copy} PROPERTY COMPILE_DEFINITIONS ${definitions})
    get_target_property(sources ${target} SOURCES)
    list(FIND sources ${source} index)
    if(index EQUAL -1)
        message(FATAL_ERROR "cmake/patch_framework.cmake: ${source} is not built into ${target}.")
    endif()
    list(TRANSFORM sources REPLACE "^.*/${name}$" "${copy}" AT ${index})
    set_property(TARGET ${target} PROPERTY SOURCES ${sources})
    target_include_directories(${target} PRIVATE ${folder})
endfunction()

function(pascal_correct_host target)
    # Everything beyond the stock picture is opt-in here; the framework turns
    # its high-resolution Mode 7 on unless config.ini says otherwise.
    #
    # The keys of the host can be changed in the settings too (src/ui/controls.c).
    # A comma parts them in config.ini, and a "#" begins a comment, so those two
    # keys need names.
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/desktop/config.c
"  g_config.mode7 = SnesHdDefaultSettings();"
"  g_config.mode7 = SnesHdDefaultSettings();
  g_config.mode7.enabled = false;"
"    if (key == SDLK_UNKNOWN) {
      fprintf(stderr, \"Unknown key: '%s'\\n\", s);"
"    extern int PascalControls_KeyNamed(const char *name);
    if (key == SDLK_UNKNOWN) key = (SDL_Keycode)PascalControls_KeyNamed(s);
    if (key == SDLK_UNKNOWN) {
      fprintf(stderr, \"Unknown key: '%s'\\n\", s);")
    # The same for the console's limit on sprites per line.
    #
    # The next two corrections keep the music whole on a busy computer. The
    # sound is made by the game's frames, so late frames leave the speakers
    # without sound. The hook keep_pacing_debt (see src/main.c) lets the next
    # frames catch up, but each of them still waited for the display. While the
    # game is catching up, up to three pictures in a row are now left out.
    #
    # The next two pass the sound on to videos (src/ui/capture.c) and leave it on
    # while the game is held for the book, the map or the settings (src/ui/music.c).
    #
    # The next one is about Autosave in config.ini. The state it loads at the
    # start is from the last time the program was closed, and it holds the save
    # files of that time. After a crash they are older than those on the disk.
    # Only this state and the one for a restart go on with a Nuzlocke run.
    #
    # Then a save in the game that the player has just said "Yes" to is finished
    # before the program ends.
    #
    # The next ones are for the faster speeds (src/ui/speed.c). Up to three frames
    # of the game then go by for each picture. Only the last one gets it, as in
    # run-ahead, so the clock, the display and the work for a picture stay as they
    # are.
    #
    # Then all that a controller can do besides the game's own buttons is looked
    # up in src/ui/controls.c, so that the player can change it. The two that the
    # host had by itself, Select with R and with R3, are there as well.
    #
    # The last ones are about the keyboard. It did nothing while the controller
    # chosen for player 1 was not connected. Some keyboards report a "joystick"
    # for their volume keys, which does not count as one.
    #
    # On Android the controller in use is always player 1, and so are the buttons
    # on the screen. With no controller, the keyboard or a certain controller
    # chosen on the start page they became player 2, whom the game does not have.
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/desktop/host_main.c
"per scan line\\n\"
  \"NoSpriteLimits = 1"
"per scan line\\n\"
  \"NoSpriteLimits = 0"
"    const char *anchor = strstr(src, \"NoSpriteLimits = 1\\n\");
    if (anchor) {
      size_t split = (size_t)(anchor - src) + strlen(\"NoSpriteLimits = 1\\n\");"
"    const char *anchor = strstr(src, \"NoSpriteLimits = 0\\n\");
    if (anchor) {
      size_t split = (size_t)(anchor - src) + strlen(\"NoSpriteLimits = 0\\n\");"
"    if (paced_realtime) {
      bool keep_debt = game->keep_pacing_debt && game->keep_pacing_debt();
      snes_host_clock_simulation_done_from_start(&video_clock, guest_start,
                                      MonotonicSeconds(), keep_debt,
                                      RtlLastFramePeriods());
    }"
"    static unsigned pictures_left_out;
    bool catching_up = false;
    if (paced_realtime) {
      bool keep_debt = game->keep_pacing_debt && game->keep_pacing_debt();
      snes_host_clock_simulation_done_from_start(&video_clock, guest_start,
                                      MonotonicSeconds(), keep_debt,
                                      (periods_before + RtlLastFramePeriods()) / frames);
      catching_up = keep_debt && pictures_left_out < 3 &&
          snes_host_clock_simulation_due(&video_clock, MonotonicSeconds());
    }"
"    if (!g_snes->disableRender &&
        (!paced_custom ||"
"    pictures_left_out = catching_up ? pictures_left_out + 1 : 0;
    if (!g_snes->disableRender && !catching_up &&
        (!paced_custom ||"
"    g_audio_producer_active = paced_realtime && g_audio_device != 0;
"
"    g_audio_producer_active = paced_realtime && g_audio_device != 0;
    extern int PascalSpeed_Now(void), PascalSpeed_Frames(void), PascalSpeed_ForHost(void);
    extern void RtlApuShareTime(int halves);
    const bool may_be_faster = !prepare_frame && !g_turbo;
    const int frames = may_be_faster ? PascalSpeed_Frames() : 1;
    double periods_before = 0;
    RtlApuShareTime(may_be_faster ? PascalSpeed_Now() : 2);
    for (int i = 1; i < frames; ++i) {
      RtlRunFrame(lua_bridge_frame_start(inputs | GetActiveControllers() | debug_server_get_controller_active_mask()));
      lua_bridge_frame_end();
      ApplyScriptForcePokes();
      snes_osd_note_frame();
      const bool was_drawing = PpuSetPixelsRequested(false);
      if (g_rtl_game_info && g_rtl_game_info->draw_ppu_frame) g_rtl_game_info->draw_ppu_frame();
      PpuSetPixelsRequested(was_drawing);
      snes_rewind_note_frame();
      periods_before += RtlLastFramePeriods();
      if (game->before_run_frame) game->before_run_frame();
    }
"
"    snes_osd_set_turbo(g_turbo);"
"    snes_osd_set_turbo(g_turbo ? 1 : PascalSpeed_ForHost());"
"  int opened = snes_savestate_menu_poll_open(human);
"
"  (void)human;
  int opened = snes_savestate_menu_poll_open(0);
"
"  PadGestureConfigure(&g_rewind_gesture, g_config.rewind_gesture, \"Select+R3\",
                      \"rewind\", \"RewindGesture\");"
"  if (g_config.rewind_gesture[0])
    PadGestureConfigure(&g_rewind_gesture, g_config.rewind_gesture, \"Select+R3\",
                        \"rewind\", \"RewindGesture\");"
"static void RequestScreenshot(void) {
  static double"
"void SnesHostCommand(int command, bool pressed) {
  if (!g_overlay_modal) HandleCommand((uint32)command, pressed);
}

static void RequestScreenshot(void) {
  static double"
"  RtlRenderAudio(samples, frames, 2);
  const int volume"
"  RtlRenderAudio(samples, frames, 2);
  extern void PascalCapture_Sound(const int16_t *samples, int count);
  PascalCapture_Sound(samples, frames);
  const int volume"
"    const bool pause_audio = g_paused || lua_bridge_paused();"
"    extern bool PascalMusic_Plays(void);
    const bool pause_audio = (g_paused && !PascalMusic_Plays()) || lua_bridge_paused();"
"  if (g_config.autosave && !g_netplay_session)
    HandleCommand(kKeys_Load + 0, true);"
"  extern void PascalRun_Resuming(bool on);
  if (g_config.autosave && !g_netplay_session) {
    PascalRun_Resuming(true);
    HandleCommand(kKeys_Load + 0, true);
    PascalRun_Resuming(false);
    if (!game->sram_read_allowed || game->sram_read_allowed()) RtlReadSram();
  }"
"    bool resumed = RtlLoadSnapshot(args.resume_state);"
"    char own_resume[1024] = \"\";
    const bool is_own_resume = snesrecomp_abspath(\"saves/resume.sav\", own_resume, sizeof(own_resume)) &&
        strcmp(args.resume_state, own_resume) == 0;
    PascalRun_Resuming(is_own_resume);
    bool resumed = RtlLoadSnapshot(args.resume_state);
    PascalRun_Resuming(false);"
"  if (g_config.autosave && !g_netplay_session)
    HandleCommand(kKeys_Save + 0, true);"
"  extern void GameFinishSaving(void);
  GameFinishSaving();
  if (g_config.autosave && !g_netplay_session)
    HandleCommand(kKeys_Save + 0, true);"
"static bool KeyIsPadControl(int key) {"
"static bool KeyboardPlaysFirst(void) {
  if (g_config.player_src[0] != 2) return g_config.player_src[0] == 1;
  for (int seat = 1; seat < kSnesHostPadSeats; ++seat)
    if (g_config.player_src[seat] == 1) return false;
  return g_gamepad[0].joystick_id == -1 || g_gamepad[0].raw_joystick;
}

static bool KeyIsPadControl(int key) {"
"  if (g_config.player_src[0] != 1 || sc <= SDL_SCANCODE_UNKNOWN"
"  if (!KeyboardPlaysFirst() || sc <= SDL_SCANCODE_UNKNOWN"
"  uint32 p1 = g_config.player_src[0] == 1
"
"  uint32 p1 = KeyboardPlaysFirst()
"
"static uint32 GetActiveControllers(void) {
  uint32 ctrl = g_script_controllers |
                (g_config.player_src[0] == 1 ? 1u : 0u) |"
"static uint32 GetActiveControllers(void) {
  uint32 ctrl = g_script_controllers |
                (KeyboardPlaysFirst() ? 1u : 0u) |"
"  printf(\"Found controller '%s' assigning to player %d\\n\", SDL_GameControllerName(controller), found_idx + 1);"
"#ifdef __ANDROID__
  if (g_gamepad[0].joystick_id == -1) found_idx = 0;
#endif
  printf(\"Found controller '%s' assigning to player %d\\n\", SDL_GameControllerName(controller), found_idx + 1);")
    # Six frames of sound wait for the speakers instead of four (100 ms, not
    # 67), so that a short delay passes unheard. A guest snapshot is now 1.25 MB,
    # above the 1 MB ceiling that run-ahead sized its rollback buffer from.
    # In a Nuzlocke run no state can be loaded; the rewind below asks as well.
    #
    # In the settings the game's sound waits, and the mixer goes on for theirs.
    # The battery save is read and written by src/patches/save_file.c. Here one
    # that could not be opened counted as empty and was written over at the end,
    # and every end of the program made the backup a copy of the save.
    #
    # The rest is for the faster speeds: the sound chip, a computer of its own, gets
    # so much less time for each frame. So the music keeps its tempo and its pitch.
    # A share of 2 is the usual speed, 3 is one and a half times that, and so on.
    # After each number that the game sends, it gets all of the time for 16 ms. The
    # game does not wait for every answer: after a song it only counts to 32, and
    # a chip that has not looked by then hangs, and the game with it. The longest
    # that the chip took to look was 10867 cycles, and 16 ms are 16384.
    # A state can be of a moment at which the two clocks were further apart. What
    # run-ahead has to put back is kept here and not in RtlRollbackResidue, which
    # is a part of the saved states.
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/common_rtl.c
"  rtl_audio_deliver(g_snes->apu->dsp, audio_buffer, samples);"
"  extern bool PascalMusic_IsHeld(void);
  if (PascalMusic_IsHeld()) memset(audio_buffer, 0, (size_t)samples * 2 * sizeof(int16));
  else rtl_audio_deliver(g_snes->apu->dsp, audio_buffer, samples);"
"#define RTL_AUDIO_TARGET_MS (2136.0 *"
"#define RTL_AUDIO_TARGET_MS (3204.0 *"
"  size_t base=(1u << 20)+sizeof(uint32)+sizeof(RtlRollbackResidue);"
"  size_t base=(2u << 20)+sizeof(uint32)+sizeof(RtlRollbackResidue);"
"  FILE *f = fopen(path, \"rb\");
  if (f) {
    if (fread(g_sram, 1, g_sram_size, f) != g_sram_size)
      fprintf(stderr, \"Error reading %s\\n\", path);
    fclose(f);
  }
}

int RtlWriteSramImage("
"  extern void PascalSaveFile_Read(const char *path, uint8 *bytes, size_t size);
  PascalSaveFile_Read(path, g_sram, (size_t)g_sram_size);
}

int RtlWriteSramImage("
"  return RtlWriteSramImage(path, g_sram, (size_t)g_sram_size);"
"  extern int PascalSaveFile_Write(const char *path, const uint8 *bytes, size_t size);
  return PascalSaveFile_Write(path, g_sram, (size_t)g_sram_size);"
"bool RtlLoadSnapshot(const char *filename) {
"
"bool RtlLoadSnapshot(const char *filename) {
  extern bool PascalRun_MayGoBack(void);
  if (!PascalRun_MayGoBack()) return false;
"
"static int64_t rtl_apu_spc_cycle(int64_t half) {
  int64_t c = half / 2 - s_apu_spc_offset;"
"static int s_apu_share = 2;
static int64_t s_apu_share_from, s_apu_share_to, s_apu_share_saved[2];
static int64_t rtl_apu_shared(int64_t cycle) {
  enum { kAnswered = 16384 };
  const int64_t gone = cycle - s_apu_share_from;
  return s_apu_share_to + (gone <= kAnswered ? gone : kAnswered + (gone - kAnswered) * 2 / s_apu_share);
}
static void rtl_apu_share_from(int64_t cycle) {
  s_apu_share_to = rtl_apu_shared(cycle);
  s_apu_share_from = cycle;
}
void RtlApuShareTime(int halves) {
  if (halves == s_apu_share) return;
  RtlApuLock();
  rtl_apu_share_from((int64_t)(rtl_apu_half_ticks() / 2));
  s_apu_share = halves;
  RtlApuUnlock();
}
static void rtl_apu_share_after_load(void) {
  RtlApuLock();
  const int64_t now = (int64_t)(rtl_apu_half_ticks() / 2);
  const int64_t ahead = now - s_apu_spc_offset - (int64_t)g_snes->apu->portClock;
  s_apu_share_from = s_apu_share_to = now;
  if (ahead > 65536) s_apu_spc_offset += ahead;
  RtlApuUnlock();
}
static int64_t rtl_apu_spc_cycle(int64_t half) {
  int64_t c = rtl_apu_shared(half / 2) - s_apu_spc_offset;"
"    uint64_t target = rtl_apu_write_target();
    s_apu_access_write = false;"
"    if (s_apu_share > 2) rtl_apu_share_from((int64_t)(rtl_apu_half_ticks() / 2));
    uint64_t target = rtl_apu_write_target();
    s_apu_access_write = false;"
"    g_rtl_game_info->on_state_loaded(hdr[1]);
  ++s_state_generation;
"
"    g_rtl_game_info->on_state_loaded(hdr[1]);
  if (!s_rollback_load) rtl_apu_share_after_load();
  ++s_state_generation;
"
"  RtlApuLock();
  rtl_rb_residue_capture(&residue);
  RtlApuUnlock();
  memcpy((uint8 *)data + used, &residue, sizeof(residue));
  return used + sizeof(residue);
"
"  RtlApuLock();
  rtl_rb_residue_capture(&residue);
  s_apu_share_saved[0] = s_apu_share_from, s_apu_share_saved[1] = s_apu_share_to;
  RtlApuUnlock();
  memcpy((uint8 *)data + used, &residue, sizeof(residue));
  return used + sizeof(residue);
"
"    s_state_generation = generation; }
"
"    s_state_generation = generation; }
  s_apu_share_from = s_apu_share_saved[0], s_apu_share_to = s_apu_share_saved[1];
")
    # The display says "2X" as it says "TURBO".
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/snes_osd.c
"static int      s_turbo;"
"static int      s_turbo;
static const char *const kSpeeds[] = {\"\", \"  TURBO\", \"\", \"  1.5X\", \"  2X\", \"\", \"  3X\"};"
"(int)(snes_osd_interpolated_fps() + 0.5f), s_turbo ? \"  TURBO\" : \"\");"
"(int)(snes_osd_interpolated_fps() + 0.5f), kSpeeds[s_turbo]);"
"\"%d FPS%s\", fps, s_turbo ? \"  TURBO\" : \"\");"
"\"%d FPS%s\", fps, kSpeeds[s_turbo]);"
"        snprintf(next, sizeof(next), \"TURBO\");"
"        snprintf(next, sizeof(next), \"%s\", kSpeeds[s_turbo] + 2);"
"void snes_osd_set_turbo(int on) {
    on = on ? 1 : 0;"
"void snes_osd_set_turbo(int on) {")
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/snes_rewind.c
"    if (s_count < 2) return 0;         /* nothing to go back to */
"
"    if (s_count < 2) return 0;         /* nothing to go back to */
    extern bool PascalRun_MayGoBack(void);
    if (!PascalRun_MayGoBack()) return 0;
"
"void snes_rewind_close(void) { s_open = 0; s_sel = 0; }"
"void snes_rewind_close(void) { s_open = 0; s_sel = 0; }

void snes_rewind_clear(void) {
    if (s_ring) {
        for (int i = 0; i < s_depth; i++) {
            s_ring[i].valid = 0;
            s_ring[i].have_thumb = 0;
        }
    }
    s_count = 0;
    s_head = 0;
    s_sel = 0;
    s_open = 0;
    s_frame_tick = 0;
    s_have_live_thumb = 0;
}")
    # A second window made the first one as small as itself, and once the player
    # had closed it, it never came back.
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/desktop/secondary_views.c
"      arrange(primary, view->window, w, h);"
"      (void)arrange;"
"  int closed = view->closed;
  destroy(view);
  view->closed = closed;"
"  destroy(view);")
    # The line below the list of sections is wider than the menu.
    pascal_correct_source(${target} ${RECOMP_UI_ROOT}/src/common/recomp_runtime_ui.c
"UP/DOWN SELECT  LEFT/RIGHT CHANGE  ENTER ACCEPT"
"UP/DOWN SELECT  ENTER OPEN  ESC BACK")
endfunction()

# On Android the launcher only knows SDL2. With SDL3 it asked for desktop OpenGL, looked for its pictures and fonts in
# the wrong folder, and on a small screen it was larger than the screen, which cannot be scrolled. A finger could only
# move its lists by their bars.
function(pascal_correct_launcher target)
    pascal_correct_source(${target} ${RECOMP_UI_ROOT}/src/common/backends/imgui/launcher_imgui.cpp
"    const char* base = SDL_AndroidGetInternalStoragePath();"
"    const char* base = std::getenv(\"SNESRECOMP_DATA_DIR\");"
"#include \"imgui_impl_opengl3.h\""
"#include \"imgui_impl_opengl3.h\"
#include \"imgui_internal.h\"

static void pascal_swipe() {
    static ImGuiID window_id = 0;
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    if (ImGui::IsMouseClicked(0)) {
        ImGuiWindow* w = g.HoveredWindow;
        while (w && w->ScrollMax.y <= 0) w = w->ParentWindow;
        window_id = w ? w->ID : 0;
    }
    if (!ImGui::IsMouseDown(0)) window_id = 0;
    ImGuiWindow* window = window_id ? ImGui::FindWindowByID(window_id) : nullptr;
    if (!window || !window->WasActive || g.ActiveId == ImGui::GetWindowScrollbarID(window, ImGuiAxis_Y)) return;
    const ImVec2 way = ImGui::GetMouseDragDelta(0, g.IO.DisplaySize.y * .02f);
    if (std::abs(way.y) <= std::abs(way.x)) return;
    ImGui::ClearActiveID();
    ImGui::SetScrollY(window, window->Scroll.y - g.IO.MouseDelta.y);
}"
"        if (!provider_job_pending()) card_manager_ui::draw(m);"
"        if (!provider_job_pending()) card_manager_ui::draw(m);
        pascal_swipe();")
    pascal_correct_source(${target} ${RECOMP_UI_ROOT}/src/common/launcher_platform_sdl3.c
"    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);"
"    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);"
"        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;"
"        SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;"
"    forced = forced_display_scale();"
"    const float fit = SDL_min((float)p->pixel_w / 820, (float)p->pixel_h / 600);
    if (s > fit) s = SDL_max(fit, 1.0f);
    forced = forced_display_scale();")
endfunction()

# Corrections to the setup wizard host:
# - The first start showed "2. 2. Generate C sources": the launcher counts the
#   steps itself.
# - On Linux the setup program loads the build tools' env.sh, which is written
#   for bash, with /bin/sh. Where that is dash (Ubuntu, Debian), env.sh failed
#   to locate its compiler. Prefer /bin/bash (or /usr/bin/bash), clear BASH_ENV
#   and CDPATH so user startup scripts cannot pollute JSON progress, and append
#   ~/.cargo/bin for GUI launches in a source checkout.
# - If the Linux package was unpacked without symbolic links (for example on an
#   exFAT/FAT drive or by an unpacker that writes link targets as small text
#   stubs), report that directly instead of offering an 800 MB download or
#   failing inside CMake.
# - A binary compiled with SNESRECOMP_HAS_GENERATED_CODE already carries the
#   recompiled game; keeping generated C outside src/gen must not lock Play
#   behind Setup required.
# - A failed configure or a moved folder leaves a stale CMakeCache.txt behind.
#   Require cmake_install.cmake and a matching build-directory header in
#   CMakeCache.txt, and clear stale cache files before reconfiguring.
# - On Windows a script of cmd.exe did the second half of the setup. It took a
#   failed build for a finished one, because it looked at the result of the
#   program that wrote the log, and closed its window. tools/windows_rebuild.py
#   now does the work, also after a failed attempt or in a moved folder.
# - cmd.exe takes the quotes off a path with a space and brackets, such as that
#   of a second download, and never found the script. /S with quotes around the
#   quotes keeps them.
# - cmd.exe gives up a whole script when a program in a pipe cannot be started:
#   the window closed at once and the log said nothing. env.bat of the build
#   tools pipes the player's PATH, which fails with an ampersand in it or without
#   the folder of Windows. It also has a dash beyond ASCII and Unix line ends, so
#   with code page 932 (Japanese Windows) or 65001 (UTF-8) cmd.exe reads it from
#   the wrong place. tools/windows_rebuild.py now sets these values and waits for
#   the setup program, and the script runs nothing else. /K keeps the window open
#   whatever else ends it.
# - In a path with letters beyond ASCII, cmd.exe misreads the script, and
#   cmake_path() of CMake 3.31 can end CMake, because it takes UTF-8 for the
#   code page of the system. Say so before the player waits for the generator.
# - An update unpacked over the folder was told by dates. Those in the packages
#   are set back two days, so a game built shortly before the update came out
#   seemed newer: it was started as it was, and a rebuild would have left out
#   what had changed. SOURCE_REVISIONS tells the versions apart: CMakeLists.txt
#   copies it beside the finished game. Everything is compiled anew if the
#   objects are of another version, which Ninja does when its log is gone.
# - Under RecompLauncher nothing is downloaded or looked up: it keeps the whole
#   package up to date.
function(pascal_correct_setup target)
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/host/snesrecomp_codegen_host.c
[=[static void rmtree_path(const char* path) {
    if (!path || !path[0] || !path_is_dir(path)) return;
    char cmd[3000];
#if defined(_WIN32)
    snprintf(cmd, sizeof(cmd), "cmd.exe /C rmdir /S /Q \"%s\"", path);
#else
    snprintf(cmd, sizeof(cmd), "rm -rf \"%s\"", path);
#endif
    (void)system(cmd);
}]=]
[=[#if !defined(_WIN32)
static void rmtree_posix(const char* path, int depth) {
    if (!path || !path[0] || depth > 64) return;
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        unlink(path);
        return;
    }
    DIR* dir = opendir(path);
    if (dir) {
        struct dirent* ent;
        while ((ent = readdir(dir)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                continue;
            char child[1400];
            if (join_path(child, sizeof(child), path, ent->d_name))
                rmtree_posix(child, depth + 1);
        }
        closedir(dir);
    }
    rmdir(path);
}
#endif

static void rmtree_path(const char* path) {
    if (!path || !path[0] || !path_is_dir(path)) return;
#if defined(_WIN32)
    char cmd[3000];
    snprintf(cmd, sizeof(cmd), "cmd.exe /C rmdir /S /Q \"%s\"", path);
    (void)system(cmd);
#else
    rmtree_posix(path, 0);
#endif
}]=]
[=[static int resolve_tools(char* why, size_t why_cap) {
    activate_toolchain();]=]
[=[static int broken_pack_links(const char* root, char* why, size_t why_cap) {
#if !defined(_WIN32) && !defined(__APPLE__)
    char real_cc[1400];
    if (!root || !root[0] || !join_path(real_cc, sizeof(real_cc), root, "bin/clang-22") ||
        !path_is_file(real_cc))
        return 0;
    static const char* const kLinks[] = {
        "bin/clang", "bin/clang++", "python/bin/python3", "lib/libxml2.so.2"
    };
    for (size_t i = 0; i < sizeof(kLinks) / sizeof(kLinks[0]); ++i) {
        char link_path[1400];
        struct stat st;
        if (!join_path(link_path, sizeof(link_path), root, kLinks[i]) ||
            stat(link_path, &st) != 0 || st.st_size < 1024) {
            if (why && why_cap)
                snprintf(why, why_cap,
                         "The build tools' links are missing or broken (toolchain/%s). "
                         "Unpack the zip on a Linux drive (not exFAT or FAT) with Files or unzip.",
                         kLinks[i]);
            return 1;
        }
    }
#else
    (void)root; (void)why; (void)why_cap;
#endif
    return 0;
}

#if defined(_WIN32)
static int is_plain_path(const char* path) {
    for (; *path; ++path)
        if ((unsigned char)*path >= 0x80) return 0;
    return 1;
}

/* This process has UTF-8 from its manifest, the build tools what the system uses. */
static int system_code_page_is_utf8(void) {
    char page[16] = "";
    DWORD size = sizeof(page);
    return RegGetValueA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\Nls\\CodePage", "ACP",
                        RRF_RT_REG_SZ, NULL, page, &size) == ERROR_SUCCESS && strcmp(page, "65001") == 0;
}
#endif

static int unreadable_path(char* why, size_t why_cap) {
#if defined(_WIN32)
    if ((is_plain_path(g_project_root) && is_plain_path(g_toolchain_root)) || system_code_page_is_utf8())
        return 0;
    if (why && why_cap)
        snprintf(why, why_cap,
                 "The build tools cannot read some letters in the path of this folder. "
                 "Move the folder to a path with only plain English letters, "
                 "such as C:\\Pascal, and start pascal.exe there.");
    return 1;
#else
    (void)why; (void)why_cap;
    return 0;
#endif
}

/* RecompLauncher installs and updates all that comes with the game, the build tools too. */
static int has_a_launcher(void) {
    const char* value = getenv("RECOMPLAUNCHER");
    return value && value[0] && strcmp(value, "0") != 0;
}

/* What downloading the tools again would not help. */
static int unusable_place(char* why, size_t why_cap) {
    return broken_pack_links(g_toolchain_root, why, why_cap) || unreadable_path(why, why_cap);
}

static int resolve_tools(char* why, size_t why_cap) {
    activate_toolchain();
    if (unusable_place(why, why_cap))
        return 0;]=]
[=[static int host_toolchain_is_ready(void) {
    char why[256];
    return resolve_tools(why, sizeof(why));
}

/* download: 0 = cache or zip_path only, 1 = download if missing, 2 = update. */
static int host_ensure_toolchain_with_progress(
    int download, const char* zip_path, char* err_msg, size_t err_cap,
    RecompLauncherCPrepareProgressFn on_progress, void* progress_ctx) {
    char why[256];
    const int force = (download == 2);
    if (!force && resolve_tools(why, sizeof(why)))
        return 1;]=]
[=[static int host_toolchain_is_ready(void) {
    char why[256];
    if (resolve_tools(why, sizeof(why))) return 1;
    return unusable_place(NULL, 0);
}

/* download: 0 = cache or zip_path only, 1 = download if missing, 2 = update. */
static int host_ensure_toolchain_with_progress(
    int download, const char* zip_path, char* err_msg, size_t err_cap,
    RecompLauncherCPrepareProgressFn on_progress, void* progress_ctx) {
    char why[256];
    const int force = (download == 2);
    if (!force && resolve_tools(why, sizeof(why)))
        return 1;
    if (!force && unusable_place(err_msg, err_cap))
        return 0;
    if (has_a_launcher()) {
        snprintf(err_msg, err_cap, "The build tools come with the game. Install the game again in RecompLauncher.");
        return 0;
    }]=]
[=[    local_ver[0] = '\0';
    remote_ver[0] = '\0';]=]
[=[    local_ver[0] = '\0';
    remote_ver[0] = '\0';
    if (has_a_launcher()) return 0;]=]
[=[    static char script[] =
        "if [ -n \"$0\" ] && [ -f \"$0/env.sh\" ]; then . \"$0/env.sh\"; fi; exec \"$@\"";
    if (argc_in + 5 > cap_out) return 0;
    int n = 0;
    argv_out[n++] = "/bin/sh";]=]
[=[    static char script[] =
        "unset BASH_ENV ENV CDPATH; "
        "if [ -n \"$0\" ] && [ -f \"$0/env.sh\" ]; then . \"$0/env.sh\"; fi; "
        "if [ -d \"$HOME/.cargo/bin\" ]; then PATH=\"$PATH:$HOME/.cargo/bin\"; export PATH; fi; "
        "exec \"$@\"";
    if (argc_in + 5 > cap_out) return 0;
    unsetenv("BASH_ENV");
    unsetenv("ENV");
    unsetenv("CDPATH");
    int n = 0;
    argv_out[n++] = access("/bin/bash", X_OK) == 0 ? "/bin/bash"
                  : access("/usr/bin/bash", X_OK) == 0 ? "/usr/bin/bash"
                  : "/bin/sh";]=]
[=[int snesrecomp_codegen_host_sources_missing(
    const SnesrecompCodegenHostConfig* cfg) {
    if (!cfg || !cfg->cmake_target || !cfg->exe_basename)
        return 0;]=]
[=[int snesrecomp_codegen_host_sources_missing(
    const SnesrecompCodegenHostConfig* cfg) {
#if defined(SNESRECOMP_HAS_GENERATED_CODE) && SNESRECOMP_HAS_GENERATED_CODE
    (void)cfg;
    return 0;
#endif
    if (!cfg || !cfg->cmake_target || !cfg->exe_basename)
        return 0;]=]
[=[static int build_dir_is_configured(void) {
    char cache[1400];
    return join_path(cache, sizeof(cache), g_build_dir, "CMakeCache.txt") &&
           path_is_file(cache);
}]=]
[=[static int build_dir_is_configured(void) {
    char path[1400], buf[2048];
    if (!join_path(path, sizeof(path), g_build_dir, "cmake_install.cmake") ||
        !path_is_file(path) ||
        !join_path(path, sizeof(path), g_build_dir, "CMakeCache.txt"))
        return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    const char* key = "# For build in directory: ";
    const char* p = strstr(buf, key);
    if (!p) return 0;
    p += strlen(key);
    size_t len = strcspn(p, "\r\n");
    return len == strlen(g_build_dir) && strncmp(p, g_build_dir, len) == 0;
}]=]
[=[static void fix_future_mtimes_posix(void) {
    char marker[1400];
    if (!join_path(marker, sizeof(marker), g_build_dir, ".snesrecomp_now")) return;
    mkdir_p(g_build_dir);
    FILE* f = fopen(marker, "w");
    if (!f) return;
    fclose(f);
    char cmd[4096];
    snprintf(cmd, sizeof(cmd),
             "find \"%s\" -path \"%s\" -prune -o -newer \"%s\" -type f -exec touch {} + 2>/dev/null",
             g_project_root, g_build_dir, marker);
    unsigned long code = 0;
    if (run_cmdline_wait(cmd, &code) && code == 0)
        step_log_line("checked for future-dated files (zip time zone)");
    remove(marker);
}

static int run_cmake_configure_posix(RecompLauncherCPrepareProgressFn on_progress,
                                     void* progress_ctx, char* err_msg,
                                     size_t err_cap) {
    fix_future_mtimes_posix();]=]
[=[static void clamp_future_tree_posix(const char* path, const struct timespec* now, int depth) {
    if (!path || !path[0] || depth > 64 || strcmp(path, g_build_dir) == 0) return;
    struct stat st;
    if (lstat(path, &st) != 0 || S_ISLNK(st.st_mode)) return;
    if (S_ISDIR(st.st_mode)) {
        DIR* dir = opendir(path);
        if (!dir) return;
        struct dirent* ent;
        while ((ent = readdir(dir)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                continue;
            char child[1400];
            if (join_path(child, sizeof(child), path, ent->d_name))
                clamp_future_tree_posix(child, now, depth + 1);
        }
        closedir(dir);
        return;
    }
    if (S_ISREG(st.st_mode) && st.st_mtime > now->tv_sec) {
        const struct timespec times[2] = {*now, *now};
        (void)utimensat(AT_FDCWD, path, times, 0);
    }
}

static void fix_future_mtimes_posix(void) {
    char marker[1400];
    struct stat st;
    if (!join_path(marker, sizeof(marker), g_build_dir, ".snesrecomp_now")) return;
    mkdir_p(g_build_dir);
    FILE* f = fopen(marker, "w");
    if (!f) return;
    fclose(f);
    if (stat(marker, &st) == 0) {
        struct timespec now = {st.st_mtime, 0};
        clamp_future_tree_posix(g_project_root, &now, 0);
        step_log_line("checked for future-dated files (zip time zone)");
    }
    remove(marker);
}

static int run_cmake_configure_posix(RecompLauncherCPrepareProgressFn on_progress,
                                     void* progress_ctx, char* err_msg,
                                     size_t err_cap) {
    {
        char stale[1400];
        if (join_path(stale, sizeof(stale), g_build_dir, "CMakeCache.txt"))
            remove(stale);
        if (join_path(stale, sizeof(stale), g_build_dir, "CMakeFiles"))
            rmtree_path(stale);
    }
    fix_future_mtimes_posix();]=]
[=[    bat_write_set(f, "CMAKE", g_cmake);]=]
[=[    bat_write_set(f, "CMAKE", g_cmake);
    bat_write_set(f, "PYTHON", g_python);]=]
[=[            /* A setup zip ships no build tree: configure on first rebuild. */
            "if not exist \"%%BUILD_DIR%%\\CMakeCache.txt\" (\r\n"
            /* Zip time is zone-less; files unpacked west of the packer sit
             * in the future and ninja regenerates forever. Pull them back. */
            "  powershell -NoProfile -Command \"Get-ChildItem -Recurse -File "
            "-Exclude build | Where-Object { $_.LastWriteTime -gt (Get-Date) } | "
            "ForEach-Object { $_.LastWriteTime = Get-Date }\"\r\n"
            "  echo Configuring...\r\n"
            "  \"%%CMAKE%%\" -S \"%%ROOT%%\" -B \"%%BUILD_DIR%%\" -G Ninja "
            "-DCMAKE_BUILD_TYPE=Release\r\n"
            "  if errorlevel 1 (\r\n"
            "    echo.\r\n"
            "    echo Configure failed. Fix the errors above, then retry.\r\n"
            "    pause\r\n"
            "    exit /b 1\r\n"
            "  )\r\n"
            ")\r\n"
            "echo Building...\r\n"
            /* The console shows the build live; the log keeps it for a
             * failure report after the window has gone. */
            "\"%%CMAKE%%\" --build \"%%BUILD_DIR%%\" --parallel "
            "--target \"%%TARGET%%\" 2>&1 | "
            "powershell -NoProfile -Command \"$input | Tee-Object -FilePath "
            "'%%BUILD_DIR%%\\snesrecomp_rebuild.log' -Append\"\r\n"
            "if errorlevel 1 (\r\n"
            "  echo.\r\n"
            "  echo Build failed. Fix the errors above, then rebuild manually.\r\n"
            "  pause\r\n"
            "  exit /b 1\r\n"
            ")\r\n"]=]
[=[            "\"%%PYTHON%%\" -I -B \"%%ROOT%%\\tools\\windows_rebuild.py\" --build \"%%BUILD_DIR%%\" "
            "--cmake \"%%CMAKE%%\" --target \"%%TARGET%%\" --pack \"%%PACK%%\" --after %%PARENT_PID%%\r\n"
            "if not \"%%ERRORLEVEL%%\"==\"0\" (\r\n"
            "  echo.\r\n"
            "  pause\r\n"
            "  exit 1\r\n"
            ")\r\n"]=]
[=[            ":waitloop\r\n"
            "tasklist /FI \"PID eq %%PARENT_PID%%\" 2>NUL | "
            "findstr /I \"%%PARENT_PID%%\" >NUL\r\n"
            "if not errorlevel 1 (\r\n"
            "  ping -n 2 127.0.0.1 >NUL\r\n"
            "  goto waitloop\r\n"
            ")\r\n"
            /* The pack's env.bat is its own statement of how to use it
             * (PATH, CC/CXX, SDL3_DIR); calling it beats a second copy. */
            "if exist \"%%PACK%%\\env.bat\" call \"%%PACK%%\\env.bat\"\r\n"]=]
[=[            ">> \"%%BUILD_DIR%%\\snesrecomp_rebuild.log\" echo ==== rebuild ====\r\n"]=]
[=[            "endlocal\r\n");]=]
[=[            "exit 0\r\n");]=]
[=[            snprintf(cmd, sizeof(cmd), "cmd.exe /C \"%s\"", exe);]=]
[=[            snprintf(cmd, sizeof(cmd), "cmd.exe /D /S /K \"\"%s\"\"", exe);]=]
[=[static int host_rebuild_game(const char* rom_path, char* out_exe_path,]=]
[=[/* Whether build/NAME holds the same as SOURCE_REVISIONS in the project folder: 1 or 0, and -1 if there is none, as in
 * a folder that did not come from a package. */
static int has_these_revisions(const char* name) {
    char path[1400], here[4096], there[4096];
    if (!join_path(path, sizeof(path), g_project_root, "SOURCE_REVISIONS")) return -1;
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    const size_t n = fread(here, 1, sizeof(here), f);
    const int here_whole = feof(f) && !ferror(f);
    fclose(f);
    if (!here_whole) return 0;
    if (!join_path(path, sizeof(path), g_build_dir, name) || !(f = fopen(path, "rb"))) return 0;
    const size_t m = fread(there, 1, sizeof(there), f);
    const int there_whole = feof(f) && !ferror(f);
    fclose(f);
    return there_whole && n == m && !memcmp(here, there, n);
}

static void forget_objects_of_another_version(void) {
    static const char* const kStale[] = {
        "CMakeCache.txt", ".ninja_log", ".ninja_deps", "compiled_revisions.txt"
    };
    char path[1400];
    if (has_these_revisions("compiled_revisions.txt")) return;
    for (size_t i = 0; i < sizeof(kStale) / sizeof(kStale[0]); ++i)
        if (join_path(path, sizeof(path), g_build_dir, kStale[i])) remove(path);
}

#if !defined(_WIN32)
static void remember_compiled_revisions(void) {
    char path[1400], text[4096];
    mkdir_p(g_build_dir);
    if (!join_path(path, sizeof(path), g_project_root, "SOURCE_REVISIONS")) return;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    const size_t n = fread(text, 1, sizeof(text), f);
    const int whole = feof(f) && !ferror(f);
    fclose(f);
    if (!whole) return;
    if (!join_path(path, sizeof(path), g_build_dir, "compiled_revisions.txt") || !(f = fopen(path, "wb"))) return;
    fwrite(text, 1, n, f);
    fclose(f);
}
#endif

static int host_rebuild_game(const char* rom_path, char* out_exe_path,]=]
[=[        snprintf(err_msg, err_cap, "CMake build environment is not available.");
        return 0;
    }

#if defined(_WIN32)
    if (on_progress)]=]
[=[        snprintf(err_msg, err_cap, "CMake build environment is not available.");
        return 0;
    }
    forget_objects_of_another_version();

#if defined(_WIN32)
    if (on_progress)]=]
[=[    snprintf(out_exe_path, out_cap, "%s", g_exe_path);
    if (on_progress)
        on_progress(progress_ctx, 1.0f, "Build complete");]=]
[=[    remember_compiled_revisions();
    snprintf(out_exe_path, out_cap, "%s", g_exe_path);
    if (on_progress)
        on_progress(progress_ctx, 1.0f, "Build complete");]=]
[=[    if (have_self && file_is_newer(self, g_exe_path)) {
        fprintf(stderr,
                "snesrecomp-codegen: %s is newer than the rebuilt game in "
                "build/ — rebuild before playing, or the update does nothing\n",
                self);
        return;
    }]=]
[=[    const int same = has_these_revisions("SOURCE_REVISIONS");
    if (same == 0 || (same < 0 && have_self && file_is_newer(self, g_exe_path))) {
        fprintf(stderr,
                "snesrecomp-codegen: the game in build/ is of another version "
                "than %s: rebuild it\n",
                g_project_root);
        return;
    }]=]
"prepare_section_title = \"2. Generate"
"prepare_section_title = \"Generate")
endfunction()
