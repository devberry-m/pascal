/* Checks src/patches/save_file.c without the game. tests/test_save_file.py builds and runs it, in an empty folder. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "patches/save_file.h"

enum { kSize = 64 };
static int s_failures;

static void Check(const char *what, int good) {
  if (!good) s_failures++, printf("FAIL %s\n", what);
}

static void Put(const char *path, int fill, size_t size) {
  uint8_t bytes[kSize];
  FILE *file = fopen(path, "wb");
  memset(bytes, fill, sizeof(bytes));
  fwrite(bytes, 1, size, file);
  fclose(file);
}

/* The byte that the whole file consists of, -1 if it is not there and -2 if it is something else. */
static int Has(const char *path) {
  uint8_t bytes[kSize + 1];
  FILE *file = fopen(path, "rb");
  if (!file) return -1;
  const size_t size = fread(bytes, 1, sizeof(bytes), file);
  fclose(file);
  for (size_t i = 0; i < size; i++)
    if (bytes[i] != bytes[0]) return -2;
  return size == kSize ? bytes[0] : -2;
}

static uint8_t s_bytes[kSize];
static int Start(void) {
  memset(s_bytes, 0, sizeof(s_bytes));
  PascalSaveFile_Read("save.srm", s_bytes, kSize);
  return s_bytes[0];
}
static int Save(int fill) {
  memset(s_bytes, fill, sizeof(s_bytes));
  return PascalSaveFile_Write("save.srm", s_bytes, kSize);
}
static int Leave(void) { return PascalSaveFile_Write("save.srm", s_bytes, kSize); }
static void Clear(void) {
  static const char *const kNames[] = {"save.srm", "save.srm.bak", "save.srm.unread", "save.srm.unread2", "save.srm.tmp"};
  for (int i = 0; i < 5; i++) remove(kNames[i]);
}

int main(void) {
  Check("a new player starts empty", Start() == 0 && !PascalSaveFile_Trouble());
  Check("nothing saved, nothing written", Leave() && Has("save.srm") == -1);
  Check("the first save", Save(1) && Has("save.srm") == 1 && Has("save.srm.bak") == -1);
  Check("the second keeps the first", Save(2) && Has("save.srm") == 2 && Has("save.srm.bak") == 1);
  Check("leaving keeps both", Leave() && Has("save.srm") == 2 && Has("save.srm.bak") == 1);
  Check("and after another start", Start() == 2 && Leave() && Has("save.srm") == 2 && Has("save.srm.bak") == 1);

  /* Cleared in the launcher, which keeps a backup. */
  Clear(), Put("save.srm.bak", 3, kSize);
  Check("a backup alone is not taken, but told", Start() == 0 && PascalSaveFile_Trouble());
  Check("and it stays", Leave() && Has("save.srm") == -1 && Has("save.srm.bak") == 3);
  Check("also after a save", Save(4) && Has("save.srm") == 4 && Has("save.srm.bak") == 3 && !PascalSaveFile_Trouble());

  /* An older version was ended while it changed the files. */
  Clear(), Put("save.srm.bak", 18, kSize), Put("save.srm.tmp", 19, kSize);
  Check("the save that was on its way", Start() == 19 && !PascalSaveFile_Trouble() && Has("save.srm") == 19 && Has("save.srm.bak") == 18);
  Clear(), Put("save.srm.bak", 18, kSize), Put("save.srm.tmp", 19, kSize / 2);
  Check("but only if it is whole", Start() == 0 && Has("save.srm") == -1 && Has("save.srm.bak") == 18);
  Clear(), Put("save.srm", 20, kSize), Put("save.srm.bak", 18, kSize), Put("save.srm.tmp", 19, kSize);
  Check("and the file is missing", Start() == 20 && Has("save.srm") == 20);

  Clear(), Put("save.srm", 5, kSize / 2), Put("save.srm.bak", 6, kSize);
  Check("a short file: the backup", Start() == 6 && PascalSaveFile_Trouble());
  Check("leaving changes nothing", Leave() && Has("save.srm") == -2 && Has("save.srm.bak") == 6);
  Check("a save puts the file aside", Save(7) && Has("save.srm") == 7 && Has("save.srm.bak") == 6 && Has("save.srm.unread") == -2);
  Check("the next one is as ever", Save(8) && Has("save.srm") == 8 && Has("save.srm.bak") == 7);

  Put("save.srm", 9, kSize / 2), remove("save.srm.bak");
  Check("a short file without a backup", Start() == 0 && PascalSaveFile_Trouble());
  Check("another name if one is taken", Save(10) && Has("save.srm") == 10 && Has("save.srm.unread2") == -2);

  /* Locked at the start and free again later: what is in it was never seen, so it is no older save. */
  Clear(), Put("save.srm", 11, kSize), Put("save.srm.bak", 12, kSize);
  chmod("save.srm", 0);
  FILE *open = fopen("save.srm", "rb");
  if (open) fclose(open); /* this is root, whom nothing stops */
  else {
    Check("a locked file: the backup", Start() == 12 && PascalSaveFile_Trouble());
    chmod("save.srm", 0600);
    Check("leaving keeps it", Leave() && Has("save.srm") == 11 && Has("save.srm.bak") == 12);
    Check("a save keeps all three", Save(13) && Has("save.srm") == 13 && Has("save.srm.bak") == 12 && Has("save.srm.unread") == 11);
  }

  /* Another program is still writing it. */
  Clear(), Put("save.srm", 16, kSize / 2), Put("save.srm.bak", 17, kSize);
  const pid_t other = fork();
  if (!other) {
    usleep(300000);
    Put("new", 16, kSize);
    _exit(rename("new", "save.srm") != 0);
  }
  Check("a file that is whole a moment later", Start() == 16 && !PascalSaveFile_Trouble());
  waitpid(other, NULL, 0);

  Clear(), Put("save.srm", 21, kSize);
  Start(), chmod(".", 0500);
  const pid_t later = fork();
  if (!later) {
    usleep(300000);
    _exit(chmod(".", 0700) != 0);
  }
  Check("a folder that is free a moment later", Save(22) && Has("save.srm") == 22 && Has("save.srm.bak") == 21);
  waitpid(later, NULL, 0);

  Clear(), Put("save.srm", 14, kSize);
  Start(), chmod(".", 0500);
  FILE *made = fopen("other", "wb");
  if (made) fclose(made);
  else {
    Check("the disk refuses", !Save(15) && Has("save.srm") == 14);
    chmod(".", 0700);
    Check("and takes it later", Leave() && Has("save.srm") == 15 && Has("save.srm.bak") == 14);
  }
  chmod(".", 0700);

  Check("another folder is not held up by this one", PascalSaveFile_Write("other.srm", s_bytes, kSize) && Has("other.srm") == 15);
  printf("%d failures\n", s_failures);
  return s_failures != 0;
}
