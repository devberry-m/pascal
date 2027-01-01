#include "patches/save_file.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "recomp_persistence/atomic_file.h"

enum { kPath = 4096 };
typedef enum Found { kFound_Nothing, kFound_Whole, kFound_Broken } Found;

/* What the game started with, where that was not the file itself. */
static struct {
  char path[kPath];
  uint8_t *bytes;
  size_t size;
  bool unread; /* there is a file that nobody has seen the inside of */
} s_start;
static const char *s_trouble;

static Found Look(const char *path, uint8_t *bytes, size_t size) {
  errno = 0;
  FILE *file = fopen(path, "rb");
  if (!file) return errno == ENOENT ? kFound_Nothing : kFound_Broken;
  const size_t got = fread(bytes, 1, size, file);
  fclose(file);
  return got == size ? kFound_Whole : kFound_Broken;
}

/* A virus scanner or a program that copies the saves to the net may have hold of the file for a moment. */
enum { kTries = 10 };
static void Wait(void) {
  enum { kPause = 100 };
#ifdef _WIN32
  Sleep(kPause);
#else
  nanosleep(&(struct timespec){.tv_nsec = kPause * 1000000L}, NULL);
#endif
}

static Found LookAgain(const char *path, uint8_t *bytes, size_t size) {
  Found found = Look(path, bytes, size);
  for (int i = 1; i < kTries && found == kFound_Broken; i++) Wait(), found = Look(path, bytes, size);
  return found;
}

static bool Beside(char out[kPath], const char *path, const char *ending) {
  const int length = snprintf(out, kPath, "%s%s", path, ending);
  return length > 0 && length < kPath;
}

static void Forget(void) {
  free(s_start.bytes);
  memset(&s_start, 0, sizeof(s_start));
}

static void Remember(const char *path, const uint8_t *bytes, size_t size, bool unread) {
  if (!Beside(s_start.path, path, "") || !(s_start.bytes = malloc(size))) return;
  memcpy(s_start.bytes, bytes, size);
  s_start.size = size, s_start.unread = unread;
}

/* Versions up to 0.1.6 moved the file to ".bak" and then ".tmp" to its place. Ended between the two, they left both and
 * no file, which nothing else does. The newest save is in ".tmp" then. */
static void EndOldWrite(const char *path, uint8_t *room, size_t size) {
  char backup[kPath], whole[kPath];
  if (!Beside(backup, path, ".bak") || !Beside(whole, path, ".tmp")) return;
  if (Look(path, room, size) != kFound_Nothing || Look(backup, room, size) == kFound_Nothing) return;
  if (Look(whole, room, size) == kFound_Whole && !rename(whole, path))
    fprintf(stderr, "[saves] %s was not in its place yet, and is now\n", path);
}

void PascalSaveFile_Read(const char *path, uint8_t *bytes, size_t size) {
  char backup[kPath];
  uint8_t *read = malloc(size);
  if (read) EndOldWrite(path, read, size);
  const Found file = read ? LookAgain(path, read, size) : kFound_Broken;
  Forget();
  s_trouble = NULL;
  if (file == kFound_Whole) {
    memcpy(bytes, read, size);
    free(read);
    return;
  }
  const Found kept = read && Beside(backup, path, ".bak") ? Look(backup, read, size) : kFound_Nothing;
  /* Without a file the player has cleared the save in the launcher, or lost it. The backup may not be wanted then. */
  if (file == kFound_Nothing && kept != kFound_Nothing) s_trouble = "There is no save file, but a backup: save.srm.bak";
  if (file == kFound_Broken && kept == kFound_Whole) {
    memcpy(bytes, read, size);
    s_trouble = "Your save file could not be read. This is the backup.";
  } else if (file == kFound_Broken) {
    s_trouble = "Your save file could not be read. It is kept as it is.";
  }
  if (s_trouble) fprintf(stderr, "[saves] %s: %s\n", path, s_trouble);
  Remember(path, bytes, size, file == kFound_Broken);
  free(read);
}

const char *PascalSaveFile_Trouble(void) { return s_trouble; }

/* To the first name that is free. */
static bool PutAside(const char *path) {
  enum { kMost = 99 };
  char ending[16], aside[kPath];
  for (int i = 1; i <= kMost; i++) {
    snprintf(ending, sizeof(ending), i > 1 ? ".unread%d" : ".unread", i);
    if (!Beside(aside, path, ending)) return false;
    errno = 0;
    FILE *file = fopen(aside, "rb");
    if (file) fclose(file);
    if (file || errno != ENOENT) continue;
    if (rename(path, aside)) return false;
    fprintf(stderr, "[saves] %s could not be read and is now %s\n", path, aside);
    return true;
  }
  return false;
}

/* Each file is replaced in one step, so at no moment is there none. */
static bool Replace(const char *path, const uint8_t *bytes, uint8_t *before, size_t size) {
  char backup[kPath];
  const bool mine = s_start.bytes && s_start.size == size && !strcmp(path, s_start.path);
  if (mine && !memcmp(bytes, s_start.bytes, size)) return true; /* nothing was saved since */
  const Found found = Look(path, before, size);
  if (found == kFound_Whole && !memcmp(bytes, before, size)) return true;
  if (found == kFound_Broken || (found == kFound_Whole && mine && s_start.unread)) {
    if (!PutAside(path)) return false;
  } else if (found == kFound_Whole) {
    if (!Beside(backup, path, ".bak") || !recomp_atomic_file_store(backup, before, size)) return false;
  }
  if (!recomp_atomic_file_store(path, bytes, size)) return false;
  if (mine) Forget(), s_trouble = NULL;
  return true;
}

int PascalSaveFile_Write(const char *path, const uint8_t *bytes, size_t size) {
  static bool refused; /* it was waited for once, and the game would stand still at each further try */
  uint8_t *before = malloc(size);
  bool written = before && Replace(path, bytes, before, size);
  for (int i = 1; i < kTries && before && !written && !refused; i++) Wait(), written = Replace(path, bytes, before, size);
  refused = !written;
  if (!written) fprintf(stderr, "[saves] %s could not be written\n", path);
  free(before);
  return written;
}
