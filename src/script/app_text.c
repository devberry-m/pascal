#include "script/app_text.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_runtime.h"
#include "script/file.h"
#include "sha256.h"

enum {
  kLargestFile = 0x8000000,
  kLargestProgram = 0x2000000,
  kMaxPages = 16,
  kMaxPage = 1024,
  kMaxRow = 1024,
};

static const char kMap[] = "translations/ios.txt";

/* ---- The program file ---- */

enum { kMachO = 0xFEEDFACE, kMachExecute = 2, kHeaderSize = 28 }; /* for processors of 32 bits: there is no other */

static bool IsProgram(const uint8_t *data, size_t size) {
  return size > kHeaderSize && PascalPlayerFile_Little(data, 4) == kMachO &&
         PascalPlayerFile_Little(data + 12, 4) == kMachExecute;
}

/* Apps come from the store encrypted, and say so in their header. */
static bool IsEncrypted(const PascalPlayerFile *app) {
  enum { kEncryption = 0x21 };
  size_t at = kHeaderSize;
  for (uint32_t left = PascalPlayerFile_Little(app->data + 16, 4); left && at + 20 <= app->size; left--) {
    if (PascalPlayerFile_Little(app->data + at, 4) == kEncryption) return PascalPlayerFile_Little(app->data + at + 16,
            4) != 0;
    const uint32_t size = PascalPlayerFile_Little(app->data + at + 4, 4);
    if (size < 8 || size > app->size) break;
    at += size;
  }
  return false;
}

/* A row like "area.START.LENGTH checksum": the part of the program the rows below read from. */
static bool AreaMatches(const PascalPlayerFile *app, const char *row) {
  unsigned at, length;
  int used = 0;
  if (sscanf(row, "area.%x.%x %n", &at, &length, &used) != 2 || used <= 0 || at > app->size ||
      length > app->size - at)
    return false;
  const char *hex = row + used;
  for (int i = 0; i < 64; i++)
    if (!isxdigit((unsigned char)hex[i])) return false;
  uint8_t digest[32];
  sha256_compute(app->data + at, length, digest);
  for (int i = 0; i < 32; i++) {
    unsigned byte;
    if (sscanf(hex + 2 * i, "%2x", &byte) != 1 || byte != digest[i]) return false;
  }
  return true;
}

/* ---- The texts ---- */

typedef struct Pages {
  int count;
  size_t length; /* of the last one */
  char *page[kMaxPages];
} Pages;

static void Letter(Pages *p, char c) {
  char *text = p->page[p->count - 1];
  if (c == ' ' && (!p->length || text[p->length - 1] == ' ')) return;
  if (p->length + 1 < kMaxPage) text[p->length++] = c, text[p->length] = 0;
}

static void Word(Pages *p, const char *word) {
  while (*word) Letter(p, *word++);
}

static bool Copy(Pages *p, const PascalPlayerFile *app, const char *part) {
  const size_t step = *part == 'w' ? 2 : 1;
  unsigned at, length;
  int used = 0;
  if (sscanf(part + step - 1, "%x.%x%n", &at, &length, &used) != 2 || part[step - 1 + (size_t)used] ||
      length > kMaxPage || at > app->size || length * step > app->size - at) return false;
  for (unsigned i = 0; i < length; i++) {
    enum { kLetters = 0x12 }; /* the high byte of letters of 16 bits */
    const uint8_t *c = app->data + at + i * step;
    const bool letter = *c > ' ' && *c < 0x7F && (step == 1 || c[1] == kLetters);
    Letter(p, letter ? (char)*c : ' ');
  }
  return true;
}

static bool ReadText(Pages *p, const PascalPlayerFile *app, char *row) {
  p->count = 1, p->length = 0, *p->page[0] = 0;
  for (char *part = strtok(row, " "); part; part = strtok(NULL, " ")) {
    if (*part == '-') continue;
    if (*part == '+') Letter(p, ' ');
    else if (*part == '|') Letter(p, '|');
    else if (*part == '/') {
      if (p->count == kMaxPages) return false;
      p->length = 0, *p->page[p->count++] = 0;
    } else if (!strcmp(part, "{yen}")) Word(p, "\xC2\xA5");
    else if (!strcmp(part, "{macca}")) Word(p, " Macca");
    else if (*part == '{') Word(p, part);
    else if (!Copy(p, app, part)) return false;
  }
  return true;
}

/* ---- Loading ---- */

static const char kName[] = "iOS";

static PascalPlayerFile Program(void) {
  const PascalPlayerFile none = {NULL, 0};
  char path[1024];
  if (!snes_mod_runtime_resource_path_c("pascal.scripts", "scripts", "ios", path, sizeof(path))) return none;
  PascalPlayerFile file = PascalPlayerFile_Read(path, kLargestFile);
  const bool there = file.data != NULL;
  if (file.data && !IsProgram(file.data, file.size)) {
    const PascalPlayerFile inside = PascalPlayerFile_Unzip(&file, kLargestProgram, IsProgram);
    free(file.data);
    file = inside;
  }
  if (file.data && !IsEncrypted(&file)) return file;
  PascalPlayerFile_Refuse(kName, file.data ? "encrypted, cannot be read" : there ? "not that app, or damaged"
                          : "not found");
  free(file.data);
  return none;
}

bool PascalAppText_Read(void (*take)(const char *key, char *const *page, int count)) {
  PascalPlayerFile app = Program();
  if (!app.data) return false;
  FILE *f = fopen(kMap, "r");
  if (!f) fprintf(stderr, "[pascal] %s is missing\n", kMap);
  Pages pages = {0};
  bool good = f != NULL;
  for (int i = 0; i < kMaxPages; i++) good = (pages.page[i] = malloc(kMaxPage)) != NULL && good;
  bool same = true;
  int found = 0;
  for (char row[kMaxRow]; good && same && fgets(row, sizeof(row), f);) {
    row[strcspn(row, "\r\n")] = 0;
    char *text = strchr(row, ' ');
    if (*row == '#' || !text) continue;
    if (!strncmp(row, "area.", 5)) {
      same = AreaMatches(&app, row);
      continue;
    }
    *text++ = 0;
    if (ReadText(&pages, &app, text)) take(row, pages.page, pages.count), found++;
    else fprintf(stderr, "[pascal] %s: %s is damaged\n", kMap, row);
  }
  if (!same) PascalPlayerFile_Refuse(kName, "another version of the app");
  if (same && found) fprintf(stderr, "[pascal] script found: the iOS version's\n");
  for (int i = 0; i < kMaxPages; i++) free(pages.page[i]);
  if (f) fclose(f);
  free(app.data);
  return same && found > 0;
}
