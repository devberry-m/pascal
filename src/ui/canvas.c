#include "ui/canvas.h"
#include "ui/cells.h"
#include "ui/menufont.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static struct {
  char path[256];
  unsigned char *data;
  stbtt_fontinfo info;
  float grow; /* makes fonts with small letters as large as the others */
} s_fonts[4];
static const stbtt_fontinfo *s_font;
static float s_grow;
static bool s_menus;
static PascalLetters s_letters;

static float GrowthFor(const stbtt_fontinfo *font) {
  const float usual = 0.42f; /* height of an x, as a part of the line */
  int x0, y0, x1, y1;
  if (!stbtt_GetCodepointBox(font, 'x', &x0, &y0, &x1, &y1)) return 1;
  const float height = stbtt_ScaleForPixelHeight(font, 1) * (float)y1;
  return height > 0 && height < usual ? usual / height : 1;
}

static void Select(int slot) {
  s_font = &s_fonts[slot].info;
  s_grow = s_fonts[slot].grow;
  s_menus = false;
}

bool PascalFont_Use(const char *path) {
  if (!path || strlen(path) >= sizeof(s_fonts[0].path)) return false;
  int slot = 0;
  while (slot < 4 && *s_fonts[slot].path && strcmp(s_fonts[slot].path, path)) slot++;
  if (slot == 4) return false;
  if (*s_fonts[slot].path) {
    if (s_fonts[slot].data) Select(slot);
    return s_fonts[slot].data != NULL;
  }
  snprintf(s_fonts[slot].path, sizeof(s_fonts[slot].path), "%s", path);
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  unsigned char *data = size > 0 ? malloc((size_t)size) : NULL;
  bool ok = data && fseek(f, 0, SEEK_SET) == 0 &&
            fread(data, 1, (size_t)size, f) == (size_t)size &&
            stbtt_InitFont(&s_fonts[slot].info, data, stbtt_GetFontOffsetForIndex(data, 0));
  fclose(f);
  if (!ok) {
    free(data);
    return false;
  }
  s_fonts[slot].data = data;
  s_fonts[slot].grow = GrowthFor(&s_fonts[slot].info);
  Select(slot);
  return true;
}

void PascalFont_UseMenus(void) { s_menus = true; }
void PascalFont_Tighten(PascalLetters letters) { s_letters = letters; }
bool PascalFont_IsMenus(void) { return s_menus; }

static void Blend(uint32_t *dst, uint32_t argb, unsigned coverage) {
  unsigned a = (argb >> 24) * coverage / 255, rest = 255 - a;
  uint32_t d = *dst;
  unsigned r = ((argb >> 16 & 255) * a + (d >> 16 & 255) * rest) / 255;
  unsigned g = ((argb >> 8 & 255) * a + (d >> 8 & 255) * rest) / 255;
  unsigned b = ((argb & 255) * a + (d & 255) * rest) / 255;
  *dst = 0xFF000000u | r << 16 | g << 8 | b;
}

void PascalCanvas_Fill(PascalCanvas *c, int x, int y, int w, int h, uint32_t argb) {
  int x1 = x + w < c->width ? x + w : c->width;
  int y1 = y + h < c->height ? y + h : c->height;
  for (int py = y > 0 ? y : 0; py < y1; py++)
    for (int px = x > 0 ? x : 0; px < x1; px++)
      Blend(&c->pixels[py * c->width + px], argb, 255);
}

static int NextCodepoint(const char **text) {
  const unsigned char *s = (const unsigned char *)*text;
  int extra = *s >= 0xF0 ? 3 : *s >= 0xE0 ? 2 : *s >= 0xC0 ? 1 : 0;
  int cp = extra == 3 ? *s & 7 : extra == 2 ? *s & 15 : extra == 1 ? *s & 31 : *s;
  s++;
  while (extra-- > 0 && (*s & 0xC0) == 0x80) cp = cp << 6 | (*s++ & 0x3F);
  *text = (const char *)s;
  return cp;
}

/* The same for the menus' lettering: every pixel of it is a whole square. */
static int LayoutMenus(PascalCanvas *c, int x, int y, int size, uint32_t argb, const char *text) {
  const int dot = size > kMenuFontSize ? (size + kMenuFontSize - 1) / kMenuFontSize : 1;
  const int top = y + (size - 8 * dot) / 2;
  while (*text) {
    const int code = NextCodepoint(&text);
    const bool cell = PascalCell_Is(code); /* one of the game's own, which bring their gaps; without its voicing mark */
    const PascalMenuGlyph *g = cell ? PascalMenuFont_Tile(PascalCell_Tile(code))
        : s_letters == kPascalLetters_Narrow ? PascalMenuFont_Narrow(code) : PascalMenuFont_Glyph(code);
    for (int j = 0; c && j < kMenuFontRows; j++)
      for (int i = 0; i < g->width; i++)
        if (g->row[j][i])
          PascalCanvas_Fill(c, x + i * dot, top + j * dot, dot, dot,
                            (argb & 0xFFFFFF) | (argb >> 24) * g->row[j][i] / 255 << 24);
    x += (g->width + (cell ? 0 : kMenuFontGap - (s_letters != kPascalLetters_Usual))) * dot;
  }
  return x;
}

/* Lays the text out; draws it as well when c is not NULL. */
static int Layout(PascalCanvas *c, int x, int y, int size, uint32_t argb,
                  const char *text) {
  if (s_menus || PascalCell_In(text)) return LayoutMenus(c, x, y, size, argb, text);
  if (!s_font) return x;
  float scale = stbtt_ScaleForPixelHeight(s_font, (float)size) * s_grow, pen = (float)x;
  int ascent;
  stbtt_GetFontVMetrics(s_font, &ascent, NULL, NULL);
  int baseline = y + (int)lroundf(ascent * scale / s_grow), previous = 0;
  while (*text) {
    int glyph = stbtt_FindGlyphIndex(s_font, NextCodepoint(&text));
    if (previous) pen += scale * stbtt_GetGlyphKernAdvance(s_font, previous, glyph);
    previous = glyph;
    if (c) {
      int w, h, dx, dy;
      unsigned char *bitmap =
          stbtt_GetGlyphBitmap(s_font, scale, scale, glyph, &w, &h, &dx, &dy);
      int left = (int)lroundf(pen) + dx, top = baseline + dy;
      for (int j = 0; bitmap && j < h; j++)
        for (int i = 0; i < w; i++)
          if (left + i >= 0 && left + i < c->width && top + j >= 0 && top + j < c->height)
            Blend(&c->pixels[(top + j) * c->width + left + i], argb, bitmap[j * w + i]);
      stbtt_FreeBitmap(bitmap, NULL);
    }
    int advance;
    stbtt_GetGlyphHMetrics(s_font, glyph, &advance, NULL);
    pen += scale * advance;
  }
  return (int)lroundf(pen);
}

int PascalCanvas_Text(PascalCanvas *c, int x, int y, int size, uint32_t argb,
                      const char *text) {
  return Layout(c, x, y, size, argb, text);
}

int PascalCanvas_TextWidth(int size, const char *text) {
  return Layout(NULL, 0, 0, size, 0, text);
}
