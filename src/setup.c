#include "setup.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "host_paths.h"

#ifdef _WIN32
#define SEPARATOR "\\"
#define GAME "pascal.exe"
#define PYTHON "toolchain\\python\\python.exe"
#else
#define SEPARATOR "/"
#define GAME "pascal"
#define PYTHON "toolchain/python/bin/python3"
#endif

enum { kMostArguments = 32, kPathSize = 1024, kNotBuilt = 20 /* explained in recomplauncher.json */ };

static bool Join(char out[kPathSize], const char *folder, const char *name) {
  return snprintf(out, kPathSize, "%s" SEPARATOR "%s", folder, name) < kPathSize;
}

static bool IsFile(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

/* A value that is already there stays: the player may have set it. */
static void SetVariable(const char *name, const char *value) {
  if (getenv(name)) return;
#ifdef _WIN32
  SetEnvironmentVariableA(name, value);
  _putenv_s(name, value);
#else
  setenv(name, value, 0);
#endif
}

/* The finished game writes beside itself, so its folder takes most along. The other two would go to the user's folders. */
static void UseDataFolder(void) {
  static const struct { const char *variable, *name; } kPlaces[] = {
    {"SNESRECOMP_BUILD_DIR", "build"},
    {"SNESRECOMP_COVERAGE_DIR", "coverage"},
    {"RECOMP_UI_KEYBOARD_PROFILES_DIR", "keyboard-profiles"}};
  const char *data = getenv("RECOMPLAUNCHER_DATA");
  char path[kPathSize];
  if (!data || !*data) return;
  for (size_t i = 0; i < sizeof(kPlaces) / sizeof(*kPlaces); i++)
    if (Join(path, data, kPlaces[i].name)) SetVariable(kPlaces[i].variable, path);
}

#ifdef _WIN32
/* Adds an argument the way that programs take their command line apart: backslashes count only before a quote. */
static bool Quote(char *line, size_t size, const char *argument) {
  size_t n = strlen(line), slashes = 0;
  if (n + 2 * strlen(argument) + 4 > size) return false;
  if (n) line[n++] = ' ';
  line[n++] = '"';
  for (const char *p = argument; *p; p++) {
    if (*p == '"')
      for (slashes++; slashes; slashes--) line[n++] = '\\';
    slashes = *p == '\\' ? slashes + 1 : 0;
    line[n++] = *p;
  }
  for (; slashes; slashes--) line[n++] = '\\';
  line[n++] = '"', line[n] = 0;
  return true;
}

/* Waits for the program, so that whoever started this one sees when it ends and how. */
static int Start(char **arguments, bool has_window) {
  static char line[8 * kPathSize];
  for (; *arguments; arguments++)
    if (!Quote(line, sizeof(line), *arguments)) return 1;
  STARTUPINFOA start = {.cb = sizeof(start), .dwFlags = STARTF_USESTDHANDLES, .hStdInput = GetStdHandle(STD_INPUT_HANDLE),
                        .hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE), .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
  PROCESS_INFORMATION process;
  if (!CreateProcessA(NULL, line, NULL, NULL, TRUE, has_window ? 0 : CREATE_NO_WINDOW, NULL, NULL, &start, &process)) {
    fprintf(stderr, "Windows could not start %s (error %lu).\n", line, (unsigned long)GetLastError());
    return 1;
  }
  DWORD code = 1;
  WaitForSingleObject(process.hProcess, INFINITE);
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return (int)(code & 0x7FFFFFFF);
}
#else
/* The other program takes the place of this one. */
static int Start(char **arguments, bool has_window) {
  (void)has_window;
  fflush(NULL);
  execv(arguments[0], arguments);
  perror(arguments[0]);
  return 1;
}
#endif

static int Prepare(const char *build, int count, char **options) {
  char python[kPathSize], script[kPathSize];
  char *arguments[kMostArguments + 8] = {python, "-I", "-B", "-X", "utf8", script, "--build", (char *)build};
  if (!snesrecomp_exe_dir_path(PYTHON, python, sizeof(python)) || !IsFile(python) ||
      !snesrecomp_exe_dir_path("tools" SEPARATOR "prepare.py", script, sizeof(script))) {
    printf("The build tools that come with Pascal are missing. Install Pascal again.\n");
    return 1;
  }
  if (count > kMostArguments - 1) return 2;
  memcpy(arguments + 8, options, (size_t)count * sizeof(*options));
  return Start(arguments, false);
}

static int Play(const char *build, int count, char **options) {
  char game[kPathSize], rom[kPathSize], ready[kPathSize];
  char *arguments[kMostArguments + 4] = {game, "--rom", rom, "--no-launcher"};
  int n = 4;
  if (!Join(game, build, GAME) || !Join(rom, build, "rom.sfc") || !Join(ready, build, "prepared.txt") || !IsFile(game) ||
      !IsFile(ready)) {
    printf("Pascal has not been built from your ROM yet.\n");
    return kNotBuilt;
  }
  if (count > kMostArguments - 1) return 2;
  for (int i = 0; i < count; i++)
    if (!strcmp(options[i], "--launcher")) n = 3;
  memcpy(arguments + n, options, (size_t)count * sizeof(*options));
  return Start(arguments, true);
}

int PascalSetup_Run(int argc, char **argv) {
  char build[kPathSize];
  UseDataFolder();
  if (argc < 2 || (strcmp(argv[1], "--prepare") && strcmp(argv[1], "--play"))) return -1;
  const char *chosen = getenv("SNESRECOMP_BUILD_DIR");
  if (chosen && *chosen ? snprintf(build, sizeof(build), "%s", chosen) >= (int)sizeof(build)
                        : !snesrecomp_exe_dir_path("build", build, sizeof(build))) return 1;
  return (strcmp(argv[1], "--play") ? Prepare : Play)(build, argc - 2, argv + 2);
}
