#include "script/patch_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "mod_runtime.h"
#include "rom_patch.h"
#include "script/file.h"
#include "sha256.h"

enum {
  kStockSize = 0x180000,
  kImageSize = 0x200000, /* both translations add half a megabyte */
  kCopierHeader = 512,   /* some patches of the time expect one before the ROM */
  kLargestFile = 0x400000,
};

/* The files that are known, by checksum: a damaged or a different one could be read as nonsense. */
static const struct { const char *resource, *whose,
                     *name; uint8_t sha256[32]; bool header; } kKnown[kPascalPatchCount] = {
  {"aeon-genesis", "Aeon Genesis", "Aeon Genesis's translation, version 1.00",
   {0x34, 0x55, 0x59, 0xa7, 0x12, 0xf8, 0xd0, 0x29, 0xd6, 0x96, 0x07, 0x4f, 0xbb, 0x93, 0x14, 0xa7,
    0x4f, 0x89, 0x76, 0x2b, 0x19, 0x75, 0xe7, 0xbf, 0x56, 0x5b, 0xe0, 0xd8, 0x27, 0xc0, 0x58, 0x52}, true},
  {"orden", "Orden", "Orden's bug fix patch, version 1.0",
   {0xc3, 0xd2, 0xb7, 0xc7, 0x3a, 0x8e, 0xd2, 0x07, 0x49, 0x9e, 0xce, 0xa9, 0xe0, 0x09, 0x2f, 0x93,
    0xbb, 0x8c, 0xb9, 0xb1, 0x42, 0x85, 0x83, 0xfd, 0x76, 0xe7, 0xa8, 0x8f, 0x1e, 0xf9, 0x2e, 0x6c}, false}};

/* Which of them it is, or -1. */
static int Identify(const uint8_t *data, size_t size) {
  uint8_t digest[32];
  sha256_compute(data, size, digest);
  for (int i = 0; i < kPascalPatchCount; i++)
    if (!memcmp(digest, kKnown[i].sha256, sizeof(digest))) return i;
  return -1;
}

static bool IsKnown(const uint8_t *data, size_t size) { return Identify(data, size) >= 0; }

static uint8_t *Apply(const PascalPlayerFile *patch, const uint8_t *stock, size_t header) {
  uint8_t *source = calloc(1, header + kStockSize), *out = NULL, *image = NULL;
  size_t size = 0;
  if (!source) return NULL;
  memcpy(source + header, stock, kStockSize);
  if (snes_rom_patch_apply(source, header + kStockSize, patch->data, patch->size, header + kImageSize, &out, &size) ==
      kRomPatch_Ok && size == header + kImageSize && (image = malloc(kImageSize)) != NULL)
    memcpy(image, out + header, kImageSize);
  free(out);
  free(source);
  return image;
}

const uint8_t *PascalPatch_Stock(void) {
  static uint8_t *stock;
  if (stock) return stock;
  stock = malloc(kStockSize);
  for (uint32_t bank = 0; stock && bank < kStockSize / 0x8000; bank++)
    memcpy(stock + bank * 0x8000, RomPtr(bank << 16 | 0x8000), 0x8000);
  return stock;
}

static uint8_t *s_image[kPascalPatchCount];

/* The file chosen for either may turn out to be the other one. */
static void Load(int slot) {
  char path[1024];
  if (!snes_mod_runtime_resource_path_c("pascal.scripts", "scripts", kKnown[slot].resource, path, sizeof(path))) return;
  PascalPlayerFile file = PascalPlayerFile_Read(path, kLargestFile);
  const bool there = file.data != NULL;
  const bool rar = file.size > 4 && !memcmp(file.data, "Rar!", 4);
  int which = file.data ? Identify(file.data, file.size) : -1;
  if (which < 0 && file.data) {
    /* It may still be in the zip it came in. */
    const PascalPlayerFile inside = PascalPlayerFile_Unzip(&file, kLargestFile, IsKnown);
    free(file.data);
    file = inside;
    which = file.data ? Identify(file.data, file.size) : -1;
  }
  const uint8_t *stock = PascalPatch_Stock();
  if (which >= 0 && !s_image[which] && stock)
    s_image[which] = Apply(&file, stock, kKnown[which].header ? kCopierHeader : 0);
  free(file.data);
  if (which >= 0 && s_image[which]) fprintf(stderr, "[pascal] script found: %s\n", kKnown[which].name);
  else PascalPlayerFile_Refuse(kKnown[slot].whose, rar ? "unpack the RAR first" : there ? "not the one needed"
                               : "not found");
}

const uint8_t *PascalPatch_Image(PascalPatch patch) {
  static bool s_loaded;
  for (int slot = 0; !s_loaded && slot < kPascalPatchCount; slot++) Load(slot);
  s_loaded = true;
  return s_image[patch];
}
