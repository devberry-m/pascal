#include "script/file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h" /* for its inflate */
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define Little PascalPlayerFile_Little

PascalPlayerFile PascalPlayerFile_Read(const char *path, size_t limit) {
  PascalPlayerFile file = {NULL, 0};
  FILE *f = fopen(path, "rb");
  if (!f) return file;
  size_t room = 0;
  for (size_t got = 1; got && file.size <= limit; file.size += got) {
    if (file.size == room) {
      room = room ? room * 2 : 0x40000;
      uint8_t *more = realloc(file.data, room);
      if (!more) break;
      file.data = more;
    }
    got = fread(file.data + file.size, 1, room - file.size, f);
  }
  const bool good = feof(f) && file.size && file.size <= limit;
  fclose(f);
  if (!good) free(file.data), file = (PascalPlayerFile){NULL, 0};
  return file;
}

PascalPlayerFile PascalPlayerFile_Unzip(const PascalPlayerFile *zip, size_t limit,
                                        bool (*wanted)(const uint8_t *data, size_t size)) {
  enum { kEnd = 0x06054B50, kEntry = 0x02014B50, kLocal = 0x04034B50, kEndSize = 22, kEntrySize = 46, kLocalSize = 30,
         kMaxComment = 65535 };
  const PascalPlayerFile none = {NULL, 0};
  if (!zip->data || zip->size < kEndSize) return none;
  size_t end = zip->size - kEndSize;
  const size_t floor_end = zip->size > kEndSize + kMaxComment ? zip->size - kEndSize - kMaxComment : 0;
  while (end > floor_end && Little(zip->data + end, 4) != kEnd) end--;
  if (Little(zip->data + end, 4) != kEnd) return none;
  size_t at = Little(zip->data + end + 16, 4);
  const size_t total_limit = limit <= SIZE_MAX / 4 ? limit * 4 : SIZE_MAX;
  size_t unpacked_total = 0;
  for (unsigned left = Little(zip->data + end + 10, 2); left; left--) {
    if (zip->size < kEntrySize || at > zip->size - kEntrySize || Little(zip->data + at, 4) != kEntry) return none;
    const uint8_t *entry = zip->data + at;
    const unsigned method = Little(entry + 10, 2);
    const uint32_t expected_crc = (uint32_t)Little(entry + 16, 4);
    const size_t packed = Little(entry + 20, 4), size = Little(entry + 24, 4), local = Little(entry + 42, 4);
    const size_t step = kEntrySize + Little(entry + 28, 2) + Little(entry + 30, 2) + Little(entry + 32, 2);
    if (step > zip->size - at) return none;
    at += step;
    if (zip->size < kLocalSize || local > zip->size - kLocalSize || Little(zip->data + local, 4) != kLocal ||
        !size || size > limit || size > 0x7FFFFFFFu || packed > 0x7FFFFFFFu) continue;
    if (size > total_limit - unpacked_total) return none;
    const size_t extra = Little(zip->data + local + 26, 2) + Little(zip->data + local + 28, 2);
    if (extra > zip->size - local - kLocalSize) continue;
    const size_t start = local + kLocalSize + extra;
    if (packed > zip->size - start) continue;
    unpacked_total += size;
    PascalPlayerFile file = {malloc(size), size};
    if (!file.data) return none;
    bool good = false;
    if (method == 0 && packed == size) memcpy(file.data, zip->data + start, size), good = true;
    if (method == 8) good = stbi_zlib_decode_noheader_buffer((char *)file.data, (int)size,
                                                             (const char *)zip->data + start,
                                                             (int)packed) == (int)size;
    if (good && crc32_compute(file.data, size) == expected_crc && wanted(file.data, size)) return file;
    free(file.data);
  }
  return none;
}

static char s_refused[64];

void PascalPlayerFile_Refuse(const char *whose, const char *why) {
  char line[sizeof(s_refused)];
  snprintf(line, sizeof(line), "%s file: %s", whose, why);
  fprintf(stderr, "[pascal] %s\n", line);
  if (!*s_refused) memcpy(s_refused, line, sizeof(line));
}

const char *PascalPlayerFile_Refused(void) { return *s_refused ? s_refused : NULL; }
