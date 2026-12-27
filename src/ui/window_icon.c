#include "ui/window_icon.h"

#include <stdio.h>
#include <string.h>

#include "desktop/sdl_compat.h"

static const char *const kGrid[12] = {
    ".E........E.",
    ".EE......EE.",
    ".EIIB..BIIE.",
    ".IBBBBBBBBI.",
    "IIBWWBBWWBII",
    "BIBWWWWWWBIB",
    "BIICIIIICIIB",
    "RBISMMMMSIBR",
    "RBBMMMMMMBBR",
    ".RBMMKKMMBR.",
    "..RBBMMBBR..",
    "...RR..RR...",
};

static void ColorFor(char ch, uint8_t out[4]) {
  switch (ch) {
    case 'K': out[0] = 0x09; out[1] = 0x0D; out[2] = 0x1E; out[3] = 0xFF; break;
    case 'I': out[0] = 0x11; out[1] = 0x18; out[2] = 0x45; out[3] = 0xFF; break;
    case 'B': out[0] = 0x12; out[1] = 0x30; out[2] = 0xCC; out[3] = 0xFF; break;
    case 'R': out[0] = 0x0C; out[1] = 0x21; out[2] = 0x96; out[3] = 0xFF; break;
    case 'E': out[0] = 0x94; out[1] = 0xAA; out[2] = 0xD8; out[3] = 0xFF; break;
    case 'W': out[0] = 0xDF; out[1] = 0xF2; out[2] = 0xFF; out[3] = 0xFF; break;
    case 'M': out[0] = 0xF7; out[1] = 0xFC; out[2] = 0xFF; out[3] = 0xFF; break;
    case 'S': out[0] = 0xB6; out[1] = 0xCC; out[2] = 0xE8; out[3] = 0xFF; break;
    case 'C': out[0] = 0xE6; out[1] = 0x1C; out[2] = 0x28; out[3] = 0xFF; break;
    default:  out[0] = 0xDC; out[1] = 0xE7; out[2] = 0xF7; out[3] = 0xFF; break;
  }
}

static uint8_t CornerAlpha(int x, int y, int size, int radius) {
  int cx = x < radius ? radius - 1 - x : (x >= size - radius ? x - (size - radius) : 0);
  int cy = y < radius ? radius - 1 - y : (y >= size - radius ? y - (size - radius) : 0);
  if (cx == 0 || cy == 0) return 255;
  /* 4x4 supersampling on rounded squircle corners */
  int inside = 0;
  const int r2 = radius * radius * 16;
  for (int sy = 0; sy < 4; ++sy) {
    for (int sx = 0; sx < 4; ++sx) {
      int dx = cx * 4 + sx - 1;
      int dy = cy * 4 + sy - 1;
      if (dx * dx + dy * dy <= r2) ++inside;
    }
  }
  return (uint8_t)(inside * 255 / 16);
}

void PascalWindowIcon_Set(struct SDL_Window *window) {
#ifdef __ANDROID__
  (void)window;
#else
  enum { kSize = 64, kRadius = 14, kScale = 4, kMargin = 8 };
  if (!window) return;
  uint8_t pixels[kSize * kSize * 4];
  for (int y = 0; y < kSize; ++y) {
    for (int x = 0; x < kSize; ++x) {
      uint8_t *dst = &pixels[(y * kSize + x) * 4];
      uint8_t a = CornerAlpha(x, y, kSize, kRadius);
      if (!a) {
        dst[0] = dst[1] = dst[2] = dst[3] = 0;
        continue;
      }
      char ch = '.';
      if (x >= kMargin && x < kMargin + 12 * kScale && y >= kMargin && y < kMargin + 12 * kScale)
        ch = kGrid[(y - kMargin) / kScale][(x - kMargin) / kScale];
      ColorFor(ch, dst);
      dst[3] = a;
    }
  }
#if SNESRECOMP_SDL3
  SDL_Surface *surf = SDL_CreateSurfaceFrom(kSize, kSize, SDL_PIXELFORMAT_RGBA32, pixels, kSize * 4);
  if (surf) {
    SDL_SetWindowIcon(window, surf);
    SDL_DestroySurface(surf);
  }
#else
  SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormatFrom(pixels, kSize, kSize, 32, kSize * 4, SDL_PIXELFORMAT_RGBA32);
  if (surf) {
    SDL_SetWindowIcon(window, surf);
    SDL_FreeSurface(surf);
  }
#endif
#endif
}

const char *PascalWindowIcon_LauncherPath(void) {
#ifdef __ANDROID__
  return NULL;
#else
  static char path[1024];
  if (path[0]) return path;
  const char *base = SDL_GetBasePath();
  if (base && base[0]) {
    snprintf(path, sizeof(path), "%sassets/img/brand_game.tga", base);
#if !SNESRECOMP_SDL3
    SDL_free((void *)base);
#endif
    FILE *f = fopen(path, "rb");
    if (f) {
      fclose(f);
      return path;
    }
  }
  snprintf(path, sizeof(path), "assets/img/brand_game.tga");
  return path;
#endif
}
