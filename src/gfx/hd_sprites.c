#include "gfx/hd_sprites.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "snes/ppu.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

enum { kSprites = 128, kMaxSide = 64, kCacheSets = 1024, kCacheWays = 8 };

typedef struct Sprite {
  int x, y, w, h;
  bool flip_x, flip_y;
  uint16_t palette[16];
  uint8_t pixels[kMaxSide * kMaxSide]; /* palette index, before flipping */
} Sprite;

typedef struct Picture {
  uint32_t hash, last_used, frame;
  int scale;
  uint8_t *rgba; /* NULL: no replacement */
  bool used;
} Picture;

static Picture s_cache[kCacheSets][kCacheWays];
static uint32_t s_tick, s_frame;
static uint8_t *s_frame_overflow[kSprites];
static int s_frame_overflow_count;

static bool ReadSprite(int slot, Sprite *s) {
  static const uint8_t kWidth[2][8] = {{8, 8, 8, 16, 16, 32, 16, 16}, {16, 32, 64, 32, 64, 64, 32, 32}};
  static const uint8_t kHeight[2][8] = {{8, 8, 8, 16, 16, 32, 32, 32}, {16, 32, 64, 32, 64, 64, 64, 32}};
  const int high = g_ppu->highOam[slot >> 2] >> ((slot & 3) * 2);
  const int attributes = g_ppu->oam[slot * 2 + 1], large = high >> 1 & 1;
  s->w = kWidth[large][PPU_objSize(g_ppu)];
  s->h = kHeight[large][PPU_objSize(g_ppu)];
  s->x = (g_ppu->oam[slot * 2] & 0xFF) - (high & 1 ? 256 : 0);
  s->y = g_ppu->oam[slot * 2] >> 8;
  if (s->x + s->w <= 0) return false;
  s->flip_x = attributes >> 14 & 1;
  s->flip_y = attributes >> 15 & 1;
  for (int i = 0; i < 16; i++)
    s->palette[i] = g_ppu->cgram[PpuObjPaletteBase((uint16_t)attributes) + i];
  const int base = attributes & 0x100 ? PPU_objTileAdr2(g_ppu) : PPU_objTileAdr1(g_ppu);
  bool any = false;
  for (int y = 0; y < s->h; y++)
    for (int x = 0; x < s->w; x++) {
      const int tile = ((attributes + (y >> 3) * 16) & 0xF0) | ((attributes + (x >> 3)) & 0x0F);
      const int at = base + tile * 16 + (y & 7), bit = 7 - (x & 7);
      const uint16_t low = g_ppu->vram[at & 0x7FFF], up = g_ppu->vram[(at + 8) & 0x7FFF];
      const int index = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (up >> bit & 1) << 2 |
                        (up >> (bit + 8) & 1) << 3;
      s->pixels[y * s->w + x] = (uint8_t)index;
      any |= index != 0;
    }
  return any;
}

static uint32_t Hash(const Sprite *s) {
  uint32_t h = 2166136261u;
  h = (h ^ (uint32_t)s->w) * 16777619u;
  for (int i = 0; i < s->w * s->h; i++) h = (h ^ s->pixels[i]) * 16777619u;
  for (int i = 1; i < 16; i++) {
    h = (h ^ (s->palette[i] & 0xFF)) * 16777619u;
    h = (h ^ (s->palette[i] >> 8 & 0x7F)) * 16777619u;
  }
  return h;
}

static void Dump(const char *folder, uint32_t hash, const Sprite *s) {
  static uint8_t rgba[kMaxSide * kMaxSide * 4];
  for (int i = 0; i < s->w * s->h; i++) {
    const int index = s->pixels[i], color = s->palette[index];
    for (int k = 0; k < 3; k++) rgba[i * 4 + k] = (uint8_t)((color >> (k * 5) & 31) * 255 / 31);
    rgba[i * 4 + 3] = index ? 255 : 0;
  }
  char path[512];
  snprintf(path, sizeof(path), "%s/%08x.png", folder, hash);
  if (!stbi_write_png(path, s->w, s->h, 4, rgba, s->w * 4))
    fprintf(stderr, "[pascal] cannot write %s\n", path);
}

static const uint8_t *Find(uint32_t hash, const Sprite *s, int scale) {
  if (scale <= 0) return NULL;
  Picture *set = s_cache[(hash ^ (hash >> 16)) & (kCacheSets - 1)];
  for (int i = 0; i < kCacheWays; i++) {
    if (set[i].used && set[i].hash == hash && set[i].scale == scale) {
      set[i].last_used = ++s_tick;
      set[i].frame = s_frame;
      return set[i].rgba;
    }
  }
  const char *folder = getenv("PASCAL_DUMP_SPRITES");
  if (folder) Dump(folder, hash, s);
  char path[64];
  snprintf(path, sizeof(path), "hd/sprites/%08x.png", hash);
  int w = 0, h = 0, channels = 0;
  uint8_t *rgba = NULL;
  if (stbi_info(path, &w, &h, &channels)) {
    if (w != s->w * scale || h != s->h * scale) {
      fprintf(stderr, "[pascal] %s is %dx%d, expected %dx%d\n", path, w, h, s->w * scale, s->h * scale);
    } else {
      rgba = stbi_load(path, &w, &h, &channels, 4);
      if (rgba && (w != s->w * scale || h != s->h * scale)) {
        stbi_image_free(rgba);
        rgba = NULL;
      }
    }
  }
  /* Prefer an empty slot, then the oldest negative entry, then the oldest entry not in use this frame. */
  int victim = -1;
  for (int i = 0; i < kCacheWays; i++) {
    if (!set[i].used) {
      victim = i;
      break;
    }
  }
  if (victim < 0) {
    uint32_t best_age = 0;
    for (int i = 0; i < kCacheWays; i++) {
      if (set[i].rgba) continue;
      const uint32_t age = s_tick - set[i].last_used;
      if (victim < 0 || age >= best_age) victim = i, best_age = age;
    }
  }
  if (victim < 0) {
    uint32_t best_age = 0;
    for (int i = 0; i < kCacheWays; i++) {
      if (set[i].frame == s_frame) continue;
      const uint32_t age = s_tick - set[i].last_used;
      if (victim < 0 || age >= best_age) victim = i, best_age = age;
    }
  }
  if (victim < 0) {
    if (!rgba) return NULL;
    if (s_frame_overflow_count < kSprites) return s_frame_overflow[s_frame_overflow_count++] = rgba;
    stbi_image_free(rgba);
    return NULL;
  }
  if (set[victim].rgba) stbi_image_free(set[victim].rgba);
  set[victim] = (Picture){.hash = hash, .last_used = ++s_tick, .frame = s_frame, .scale = scale,
                          .rgba = rgba, .used = true};
  return rgba;
}

static unsigned Shade(unsigned value) { /* the screen's current brightness */
  const unsigned full = g_ppu->brightnessMult[31];
  return value * full / 255;
}

/* A pixel of the original counts as visible if the picture shows exactly its
 * colour there. Where something covers part of the sprite, only the visible
 * part is replaced; blended or faded sprites are left alone. Returns 0 if
 * nothing is visible, 1 for part of the sprite and 2 for all of it. */
static int FindVisible(const uint32_t *field, int width, int height, const Sprite *s,
                       bool *visible) {
  int opaque = 0, seen = 0;
  for (int y = 0; y < s->h; y++)
    for (int x = 0; x < s->w; x++) {
      const int sx = s->flip_x ? s->w - 1 - x : x, sy = s->flip_y ? s->h - 1 - y : y;
      const int index = s->pixels[sy * s->w + sx], fx = s->x + x, fy = (s->y + y) & 0xFF;
      visible[y * s->w + x] = false;
      if (!index || fx < 0 || fx >= width || fy >= height) continue;
      const uint16_t c = s->palette[index];
      const uint32_t expected = (uint32_t)g_ppu->brightnessMult[c & 31] << 16 |
                                (uint32_t)g_ppu->brightnessMult[c >> 5 & 31] << 8 |
                                g_ppu->brightnessMult[c >> 10 & 31];
      opaque++;
      if ((field[fy * width + fx] & 0xFFFFFF) == expected) visible[y * s->w + x] = true, seen++;
    }
  return seen == 0 ? 0 : seen < opaque ? 1 : 2;
}

/* Paints over the originals with the nearest background colour in their row,
 * so they do not show past the edges of the new pictures. */
static void Erase(uint32_t *pixels, const uint32_t *field, int width, int height, int scale,
                  const bool *covered) {
  for (int y = 0; y < height; y++)
    for (int x = 0; x < width; x++) {
      if (!covered[y * width + x]) continue;
      int left = x, right = x;
      while (left >= 0 && covered[y * width + left]) left--;
      while (right < width && covered[y * width + right]) right++;
      if (left < 0 && right >= width) continue;
      const int from = right >= width || (left >= 0 && x - left <= right - x) ? left : right;
      const uint32_t color = field[y * width + from] | 0xFF000000u;
      for (int i = 0; i < scale * scale; i++)
        pixels[(y * scale + i / scale) * width * scale + x * scale + i % scale] = color;
    }
}

static void DrawSprite(uint32_t *pixels, int width, int height, int scale, const Sprite *s,
                       const uint8_t *rgba, const bool *visible, bool whole) {
  for (int y = 0; y < s->h * scale; y++)
    for (int x = 0; x < s->w * scale; x++) {
      const int cell = y / scale * s->w + x / scale;
      const int px = s->x * scale + x, py = ((s->y + y / scale) & 0xFF) * scale + y % scale;
      if ((!whole && !visible[cell]) || px < 0 || px >= width * scale ||
          py >= height * scale)
        continue;
      const int sx = s->flip_x ? s->w * scale - 1 - x : x;
      const int sy = s->flip_y ? s->h * scale - 1 - y : y;
      const uint8_t *from = rgba + (sy * s->w * scale + sx) * 4;
      const unsigned a = from[3], rest = 255 - a;
      uint32_t *to = &pixels[py * width * scale + px];
      const unsigned r = (Shade(from[0]) * a + (*to >> 16 & 255) * rest) / 255;
      const unsigned g = (Shade(from[1]) * a + (*to >> 8 & 255) * rest) / 255;
      const unsigned b = (Shade(from[2]) * a + (*to & 255) * rest) / 255;
      *to = 0xFF000000u | r << 16 | g << 8 | b;
    }
}

void PascalHdSprites_Draw(uint32_t *pixels, const uint32_t *field, int width, int height,
                          int scale) {
  static Sprite sprites[kSprites];
  static bool visible[kMaxSide * kMaxSide], covered[256 * 256];
  const uint8_t *pictures[kSprites];
  int slots[kSprites], count = 0;
  if (scale <= 0 || width <= 0 || height <= 0 || width > 256 || height > 256 || PPU_forcedBlank(g_ppu) ||
      !(g_ppu->screenEnabled[0] & 0x10))
    return;
  s_frame++;
  memset(covered, 0, sizeof(covered));
  for (int slot = kSprites - 1; slot >= 0; slot--) { /* lower slots are in front */
    Sprite *s = &sprites[slot];
    if (!ReadSprite(slot, s) || (s->y >= height && s->y + s->h <= 256)) continue;
    pictures[slot] = Find(Hash(s), s, scale);
    if (!pictures[slot] || !FindVisible(field, width, height, s, visible)) continue;
    slots[count++] = slot;
    for (int i = 0; i < s->w * s->h; i++)
      if (visible[i]) covered[((s->y + i / s->w) & 0xFF) * width + s->x + i % s->w] = true;
  }
  if (count) {
    Erase(pixels, field, width, height, scale, covered);
    for (int i = 0; i < count; i++) {
      const Sprite *s = &sprites[slots[i]];
      const int seen = FindVisible(field, width, height, s, visible);
      DrawSprite(pixels, width, height, scale, s, pictures[slots[i]], visible, seen == 2);
    }
  }
  while (s_frame_overflow_count > 0) stbi_image_free(s_frame_overflow[--s_frame_overflow_count]);
}
