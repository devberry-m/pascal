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

# pascal_correct(NAME OLD NEW): compile a copy of runner/src/snes/NAME in which NEW replaces OLD.
function(pascal_correct name old new)
    set(source ${SNESRECOMP_ROOT}/runner/src/snes/${name})
    set(copy ${CMAKE_BINARY_DIR}/framework/${name})
    file(READ ${source} text)
    string(REPLACE "\r\n" "\n" text "${text}")
    pascal_replace_once(text "${old}" "${new}")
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
    slot = g_recomp_stack_top - 1;")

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
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/desktop/config.c
"  g_config.mode7 = SnesHdDefaultSettings();"
"  g_config.mode7 = SnesHdDefaultSettings();
  g_config.mode7.enabled = false;")
    # The same for the console's limit on sprites per line.
    #
    # The next two corrections keep the music whole on a busy computer. The
    # sound is made by the game's frames, so late frames leave the speakers
    # without sound. The hook keep_pacing_debt (see src/main.c) lets the next
    # frames catch up, but each of them still waited for the display. While the
    # game is catching up, up to three pictures in a row are now left out.
    #
    # The last two pass the sound on to videos (src/ui/capture.c) and leave it on
    # while the game is held for the book or the map (src/ui/music.c).
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/desktop/host_main.c
"per scan line\\n\"
  \"NoSpriteLimits = 1"
"per scan line\\n\"
  \"NoSpriteLimits = 0"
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
                                      RtlLastFramePeriods());
      catching_up = keep_debt && pictures_left_out < 3 &&
          snes_host_clock_simulation_due(&video_clock, MonotonicSeconds());
    }"
"    if (!g_snes->disableRender &&
        (!paced_custom ||"
"    pictures_left_out = catching_up ? pictures_left_out + 1 : 0;
    if (!g_snes->disableRender && !catching_up &&
        (!paced_custom ||"
"  RtlRenderAudio(samples, frames, 2);
  const int volume"
"  RtlRenderAudio(samples, frames, 2);
  extern void PascalCapture_Sound(const int16_t *samples, int count);
  PascalCapture_Sound(samples, frames);
  const int volume"
"    const bool pause_audio = g_paused || lua_bridge_paused();"
"    extern bool PascalMusic_Plays(void);
    const bool pause_audio = (g_paused && !PascalMusic_Plays()) || lua_bridge_paused();")
    # Six frames of sound wait for the speakers instead of four (100 ms, not
    # 67), so that a short delay passes unheard. A guest snapshot is now 1.25 MB,
    # above the 1 MB ceiling that run-ahead sized its rollback buffer from.
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/runner/src/common_rtl.c
"#define RTL_AUDIO_TARGET_MS (2136.0 *"
"#define RTL_AUDIO_TARGET_MS (3204.0 *"
"  size_t base=(1u << 20)+sizeof(uint32)+sizeof(RtlRollbackResidue);"
"  size_t base=(2u << 20)+sizeof(uint32)+sizeof(RtlRollbackResidue);")
    # The line below the list of sections is wider than the menu.
    pascal_correct_source(${target} ${RECOMP_UI_ROOT}/src/common/recomp_runtime_ui.c
"UP/DOWN SELECT  LEFT/RIGHT CHANGE  ENTER ACCEPT"
"UP/DOWN SELECT  ENTER OPEN  ESC BACK")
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
function(pascal_correct_setup target)
    pascal_correct_source(${target} ${SNESRECOMP_ROOT}/host/snesrecomp_codegen_host.c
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

static int resolve_tools(char* why, size_t why_cap) {
    activate_toolchain();
    if (broken_pack_links(g_toolchain_root, why, why_cap))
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
    return broken_pack_links(g_toolchain_root, NULL, 0);
}

/* download: 0 = cache or zip_path only, 1 = download if missing, 2 = update. */
static int host_ensure_toolchain_with_progress(
    int download, const char* zip_path, char* err_msg, size_t err_cap,
    RecompLauncherCPrepareProgressFn on_progress, void* progress_ctx) {
    char why[256];
    const int force = (download == 2);
    if (!force && resolve_tools(why, sizeof(why)))
        return 1;
    if (!force && broken_pack_links(g_toolchain_root, err_msg, err_cap))
        return 0;]=]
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
[=[static int run_cmake_configure_posix(RecompLauncherCPrepareProgressFn on_progress,
                                     void* progress_ctx, char* err_msg,
                                     size_t err_cap) {
    fix_future_mtimes_posix();]=]
[=[static int run_cmake_configure_posix(RecompLauncherCPrepareProgressFn on_progress,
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
"prepare_section_title = \"2. Generate"
"prepare_section_title = \"Generate")
endfunction()
