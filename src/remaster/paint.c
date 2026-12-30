#include "remaster/paint.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* canvas.c has a copy of its own as well; both are static. */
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
#include "ui/cells.h"
#include "ui/menufont.h"

/* ---- Pixels ---- */

static inline void Blend(uint32_t *dst, uint32_t argb, unsigned alpha) {
  if (alpha >= 255) {
    *dst = argb | 0xFF000000u;
    return;
  }
  const unsigned a = alpha + (alpha >> 7), rest = 256 - a;
  const uint32_t d = *dst;
  const uint32_t rb = ((argb & 0xFF00FF) * a + (d & 0xFF00FF) * rest) >> 8 & 0xFF00FF;
  const uint32_t g = ((argb & 0x00FF00) * a + (d & 0x00FF00) * rest) >> 8 & 0x00FF00;
  *dst = 0xFF000000u | rb | g;
}

/* The same for many pixels in a row, in a shape that compilers turn into vector code. */
static void BlendSpan(uint32_t *restrict dst, int count, uint32_t argb, unsigned alpha) {
  enum { kBlock = 8 };
  if (alpha >= 255) {
    for (int i = 0; i < count; i++) dst[i] = argb | 0xFF000000u;
    return;
  }
  const uint32_t a = alpha + (alpha >> 7), rest = 256 - a;
  const uint32_t rb = (argb & 0xFF00FF) * a, g = (argb >> 8 & 0xFF) * a;
  int i = 0;
  for (; i + kBlock <= count; i += kBlock)
    for (int k = 0; k < kBlock; k++) {
      const uint32_t d = dst[i + k];
      dst[i + k] = 0xFF000000u | ((rb + (d & 0xFF00FF) * rest) >> 8 & 0xFF00FF)
          | ((g + (d >> 8 & 0xFF) * rest) & 0xFF00);
    }
  for (; i < count; i++) Blend(&dst[i], argb, alpha);
}

static unsigned Alpha(const PascalPaint *p, uint32_t argb) { return (unsigned)((float)(argb >> 24) * p->fade + 0.5f); }

static int Pixels(const PascalPaint *p, float units) { return (int)lroundf(units * p->scale); }
static int Clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

bool PascalPaint_Begin(PascalPaint *p, int pixel_width, int pixel_height) {
  enum { kMaxSide = 8192 };
  static uint32_t *pixels;
  static size_t room;
  if (pixel_width <= 0 || pixel_height <= 0 || pixel_width > kMaxSide || pixel_height > kMaxSide) return false;
  const size_t size = (size_t)pixel_width * (size_t)pixel_height;
  if (size > room) {
    free(pixels);
    pixels = calloc(size, sizeof(*pixels));
    room = pixels ? size : 0;
  }
  if (!pixels) return false;
  PascalPaint_On(p, pixels, pixel_width, pixel_height);
  return true;
}

void PascalPaint_On(PascalPaint *p, uint32_t *pixels, int pixel_width, int pixel_height) {
  enum { kUnits = 1080 };
  if (pixel_width <= 0) pixel_width = 1;
  if (pixel_height <= 0) pixel_height = 1;
  p->pixels = pixels;
  p->pixel_width = pixel_width, p->pixel_height = pixel_height;
  p->scale = (float)pixel_height / kUnits;
  p->width = (float)pixel_width / p->scale, p->height = kUnits;
  p->fade = 1;
  p->smooth = false;
}

/* ---- Shapes ---- */

static void FillPixels(PascalPaint *p, int x0, int y0, int x1, int y1, uint32_t argb) {
  x0 = Clamp(x0, 0, p->pixel_width), x1 = Clamp(x1, 0, p->pixel_width);
  y0 = Clamp(y0, 0, p->pixel_height), y1 = Clamp(y1, 0, p->pixel_height);
  const unsigned alpha = Alpha(p, argb);
  if (!alpha || x1 <= x0) return;
  for (int y = y0; y < y1; y++) BlendSpan(p->pixels + (size_t)y * p->pixel_width + x0, x1 - x0, argb, alpha);
}

/* At least one pixel thick, so that thin lines do not vanish in small windows. */
void PascalPaint_Fill(PascalPaint *p, float x, float y, float w, float h, uint32_t argb) {
  if (w <= 0 || h <= 0) return;
  const int x0 = Pixels(p, x), y0 = Pixels(p, y);
  int x1 = Pixels(p, x + w), y1 = Pixels(p, y + h);
  if (x1 == x0) x1++;
  if (y1 == y0) y1++;
  FillPixels(p, x0, y0, x1, y1, argb);
}

void PascalPaint_Ground(PascalPaint *p, float x, float y, float w, float h, uint32_t argb) {
  const float fade = p->fade;
  if (fade < 1) {
    p->fade = 1;
    PascalPaint_Fill(p, x, y, w, h, 0xFF000000);
    p->fade = fade;
  }
  PascalPaint_Fill(p, x, y, w, h, argb);
}

enum { kDot = 3 }; /* units in a dot of a frame */
static int DotPixels(const PascalPaint *p, float units) {
  const int pixels = Pixels(p, units);
  return pixels < 1 ? 1 : pixels;
}
float PascalPaint_Dot(const PascalPaint *p, float count) { return count * (float)DotPixels(p, kDot) / p->scale; }

/* The same shape in dots: each is there if its middle is inside. */
static void DottedShape(PascalPaint *p, const PascalPoint *corners, int count, uint32_t argb) {
  enum { kMaxCrossings = 16 };
  float top = 1e9f, bottom = -1e9f;
  for (int i = 0; i < count; i++) top = fminf(top, corners[i].y), bottom = fmaxf(bottom, corners[i].y);
  const int dot = DotPixels(p, bottom - top < 10 * kDot ? 2 : kDot);
  for (int row = (int)floorf(top * p->scale) / dot; (float)(row * dot) < bottom * p->scale; row++) {
    const float at = ((float)row + 0.5f) * (float)dot / p->scale;
    float cross[kMaxCrossings];
    int n = 0;
    for (int i = 0; i < count && n < kMaxCrossings; i++) {
      const PascalPoint a = corners[i], b = corners[(i + 1) % count];
      if ((a.y <= at) == (b.y <= at)) continue;
      float x = (a.x + (b.x - a.x) * (at - a.y) / (b.y - a.y)) * p->scale / (float)dot;
      int k = n++;
      for (; k > 0 && cross[k - 1] > x; k--) cross[k] = cross[k - 1];
      cross[k] = x;
    }
    for (int i = 0; i + 1 < n; i += 2)
      FillPixels(p, (int)lroundf(cross[i]) * dot, row * dot, (int)lroundf(cross[i + 1]) * dot, (row + 1) * dot, argb);
  }
}

/* For a smooth one, how much of each pixel it covers is found from four thin lines through it. */
void PascalPaint_Shape(PascalPaint *p, const PascalPoint *corners, int count, uint32_t argb) {
  enum { kThin = 4, kMaxCrossings = 16, kMaxWidth = 8192 };
  static float cover[kMaxWidth + 2];
  if (!p->smooth) {
    DottedShape(p, corners, count, argb);
    return;
  }
  float top = 1e9f, bottom = -1e9f, left = 1e9f, right = -1e9f;
  for (int i = 0; i < count; i++) {
    const float x = corners[i].x * p->scale, y = corners[i].y * p->scale;
    if (y < top) top = y;
    if (y > bottom) bottom = y;
    if (x < left) left = x;
    if (x > right) right = x;
  }
  const int width = p->pixel_width < kMaxWidth ? p->pixel_width : kMaxWidth;
  const int x0 = Clamp((int)floorf(left), 0, width), x1 = Clamp((int)ceilf(right), 0, width);
  const int y0 = Clamp((int)floorf(top), 0, p->pixel_height), y1 = Clamp((int)ceilf(bottom), 0, p->pixel_height);
  const unsigned alpha = Alpha(p, argb);
  if (!alpha || x1 <= x0) return;
  for (int y = y0; y < y1; y++) {
    memset(cover + x0, 0, (size_t)(x1 - x0 + 2) * sizeof(*cover));
    int whole_from = x0, whole_to = x1; /* the pixels that all four lines cover, if each has one stretch */
    for (int s = 0; s < kThin; s++) {
      const float at = (float)y + ((float)s + 0.5f) / kThin;
      float cross[kMaxCrossings];
      int n = 0;
      for (int i = 0; i < count && n < kMaxCrossings; i++) {
        const PascalPoint a = corners[i], b = corners[(i + 1) % count];
        const float ay = a.y * p->scale, by = b.y * p->scale;
        if ((ay <= at) == (by <= at)) continue;
        cross[n++] = (a.x + (b.x - a.x) * (at - ay) / (by - ay)) * p->scale;
      }
      for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && cross[j] < cross[j - 1]; j--) {
          const float t = cross[j];
          cross[j] = cross[j - 1], cross[j - 1] = t;
        }
      if (n != 2) whole_to = x0;
      else whole_from = Clamp((int)ceilf(cross[0]) + 1, whole_from, x1),
          whole_to = Clamp((int)floorf(cross[1]), x0, whole_to);
      for (int i = 0; i + 1 < n; i += 2) { /* differences; summed up below */
        const float from = fmaxf(cross[i], (float)x0), to = fminf(cross[i + 1], (float)x1);
        if (to <= from) continue;
        const int fx = (int)from, tx = (int)to;
        cover[fx] += (float)(fx + 1) - from, cover[fx + 1] += from - (float)fx;
        cover[tx] -= (float)(tx + 1) - to, cover[tx + 1] -= to - (float)tx;
      }
    }
    uint32_t *line = p->pixels + (size_t)y * p->pixel_width;
    float sum = 0;
    for (int x = x0; x < x1; x++) {
      if (x == whole_from && whole_to > x) {
        BlendSpan(&line[x], whole_to - x, argb, alpha);
        x = whole_to, sum = kThin;
        if (x >= x1) break;
      }
      sum += cover[x];
      if (sum > 0.01f) Blend(&line[x], argb, (unsigned)((float)alpha * fminf(sum / kThin, 1) + 0.5f));
    }
  }
}

static const float kTurn = 6.2831853f;

void PascalPaint_Disc(PascalPaint *p, float x, float y, float radius, uint32_t argb) {
  enum { kCorners = 48 };
  PascalPoint c[kCorners];
  for (int i = 0; i < kCorners; i++)
    c[i] = (PascalPoint){x + radius * cosf(kTurn * i / kCorners), y + radius * sinf(kTurn * i / kCorners)};
  PascalPaint_Shape(p, c, kCorners, argb);
}

/* A disc between two dots would look a little different at every place. */
void PascalPaint_Spot(PascalPaint *p, float x, float y, float radius, uint32_t argb) {
  const float step = (float)DotPixels(p, 2) / p->scale;
  radius = (fmaxf(floorf(radius / step), 1) + 0.5f) * step;
  PascalPaint_Disc(p, (floorf(x / step) + 0.5f) * step, (floorf(y / step) + 0.5f) * step, radius, argb);
}

void PascalPaint_Ring(PascalPaint *p, float x, float y, float radius, float thickness, uint32_t argb) {
  enum { kCorners = 48 };
  PascalPoint c[2 * kCorners + 2]; /* out along one circle and back along the other */
  if (thickness * p->scale < 1) thickness = 1 / p->scale;
  if (!p->smooth) thickness = fmaxf(thickness, 1.2f * (float)DotPixels(p, radius < 5 * kDot ? 2 : kDot) / p->scale);
  for (int i = 0; i <= kCorners; i++) {
    const float cx = cosf(kTurn * i / kCorners), cy = sinf(kTurn * i / kCorners);
    c[i] = (PascalPoint){x + radius * cx, y + radius * cy};
    c[2 * kCorners + 1 - i] = (PascalPoint){x + (radius - thickness) * cx, y + (radius - thickness) * cy};
  }
  PascalPaint_Shape(p, c, 2 * kCorners + 2, argb);
}

/* ---- Text ---- */

typedef struct Font {
  const char *path;
  unsigned char *data;
  stbtt_fontinfo info;
  int state; /* 0 not tried, 1 ready, -1 missing */
} Font;
static Font s_fonts[kPascalFaceCount] = { /* the readable letters */
  {.path = "fonts/AtkinsonHyperlegible-Regular.ttf"},
  {.path = "fonts/AtkinsonHyperlegible-Bold.ttf"},
};
static bool s_readable;

static bool LoadFont(Font *f) {
  if (f->state) return f->state > 0;
  f->state = -1;
  FILE *file = fopen(f->path, "rb");
  if (!file) {
    fprintf(stderr, "[pascal] %s is missing\n", f->path);
    return false;
  }
  const long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
  f->data = size > 0 ? malloc((size_t)size) : NULL;
  if (f->data && fseek(file, 0, SEEK_SET) == 0 && fread(f->data, 1, (size_t)size, file) == (size_t)size &&
      stbtt_InitFont(&f->info, f->data, stbtt_GetFontOffsetForIndex(f->data, 0)))
    f->state = 1;
  fclose(file);
  return f->state > 0;
}

void PascalPaint_UseReadable(bool readable) { s_readable = readable && LoadFont(&s_fonts[kPascalFace_Text]) &&
                                             LoadFont(&s_fonts[kPascalFace_Strong]); }

/* A tenth taller than the usual letters, and as high up in the line. */
static const float kReadableSize = 1.17f, kReadableLift = 0.03f;

typedef struct Glyph {
  int codepoint, index, pixels; /* pixels: the size it was made for */
  short font, w, h, dx, dy;
  float advance;
  unsigned char *cover;
} Glyph;
enum { kGlyphs = 4096 };
static Glyph s_glyphs[kGlyphs];
static int s_glyph_count;

static const Glyph *FindGlyph(int font, int pixels, int codepoint) {
  unsigned at = ((unsigned)codepoint * 31u + (unsigned)pixels * 131u + (unsigned)font * 1031u) % kGlyphs;
  for (; s_glyphs[at].pixels; at = (at + 1) % kGlyphs)
    if (s_glyphs[at].codepoint == codepoint && s_glyphs[at].pixels == pixels && s_glyphs[at].font == font)
      return &s_glyphs[at];
  if (s_glyph_count > kGlyphs * 3 / 4) { /* many window sizes later: start afresh */
    for (int i = 0; i < kGlyphs; i++) free(s_glyphs[i].cover);
    memset(s_glyphs, 0, sizeof(s_glyphs));
    s_glyph_count = 0;
    return FindGlyph(font, pixels, codepoint);
  }
  const stbtt_fontinfo *info = &s_fonts[font].info;
  const float scale = stbtt_ScaleForPixelHeight(info, (float)pixels);
  Glyph *g = &s_glyphs[at];
  int w = 0, h = 0, dx = 0, dy = 0, advance;
  g->index = stbtt_FindGlyphIndex(info, codepoint);
  unsigned char *bitmap = stbtt_GetGlyphBitmap(info, scale, scale, g->index, &w, &h, &dx, &dy);
  if (bitmap && w > 0 && h > 0 && (g->cover = malloc((size_t)w * h))) memcpy(g->cover, bitmap, (size_t)w * h);
  stbtt_FreeBitmap(bitmap, NULL);
  stbtt_GetGlyphHMetrics(info, g->index, &advance, NULL);
  g->codepoint = codepoint, g->pixels = pixels, g->font = (short)font;
  g->w = (short)w, g->h = (short)h, g->dx = (short)dx, g->dy = (short)dy;
  g->advance = (float)advance * scale;
  s_glyph_count++;
  return g;
}

static int NextCodepoint(const char **text) {
  const unsigned char *s = (const unsigned char *)*text;
  int extra = *s >= 0xF0 ? 3 : *s >= 0xE0 ? 2 : *s >= 0xC0 ? 1 : 0;
  int c = extra == 3 ? *s & 7 : extra == 2 ? *s & 15 : extra == 1 ? *s & 31 : *s;
  for (s++; extra-- > 0 && (*s & 0xC0) == 0x80; s++) c = c << 6 | (*s & 0x3F);
  *text = (const char *)s;
  return c;
}

/* Looking a pair up in the font takes long, so the last ones are kept. */
static int Kerning(int font, int previous, int next) {
  enum { kPairs = 4096 };
  static struct { int font, previous, next, advance; } pairs[kPairs];
  const unsigned at = ((unsigned)previous * 613u + (unsigned)next * 7u + (unsigned)font * 2053u) % kPairs;
  if (pairs[at].previous != previous || pairs[at].next != next || pairs[at].font != font) {
    pairs[at].advance = stbtt_GetGlyphKernAdvance(&s_fonts[font].info, previous, next);
    pairs[at].font = font, pairs[at].previous = previous, pairs[at].next = next;
  }
  return pairs[at].advance;
}

/* ---- Text in dots ---- */

/* How a text is written: with a font, or in dots with one of the game's two letterings. */
typedef struct Hand {
  int font, pixels; /* the font is -1 for dots */
  bool wide;        /* the game's own letters, and not the narrow ones */
  int gap;          /* dots between letters */
  float dot;        /* pixels in a dot */
  float middle;     /* pixels from the top of the line to the middle of a capital */
} Hand;

/* Whole pixels if that is not too far off; soft edges otherwise. */
static float TextDot(const PascalPaint *p, int units) {
  const float exact = (float)units * p->scale, whole = roundf(exact);
  return whole >= 1 && fabsf(whole - exact) <= 0.15f * exact ? whole : exact;
}

static const PascalMenuGlyph *DotGlyph(const Hand *hand, int codepoint) {
  return hand->wide && PascalMenuFont_Has(codepoint) ? PascalMenuFont_Glyph(codepoint)
      : PascalMenuFont_Narrow(codepoint);
}

static const PascalTint *s_tints;
static int s_tint_count;
void PascalPaint_Tint(const PascalTint *tints, int count) { s_tints = tints, s_tint_count = count; }

static uint32_t Tinted(const char *at, uint32_t argb) {
  for (int i = 0; i < s_tint_count; i++)
    if (at >= s_tints[i].from && at < s_tints[i].to) return s_tints[i].color;
  return argb;
}

/* A box that need not begin or end where a pixel does. */
static void FillPart(PascalPaint *p, float x0, float y0, float x1, float y1, uint32_t argb, unsigned alpha) {
  for (int y = (int)floorf(y0); (float)y < y1; y++) {
    if (y < 0 || y >= p->pixel_height) continue;
    uint32_t *line = p->pixels + (size_t)y * p->pixel_width;
    const float down = fminf(y1, (float)(y + 1)) - fmaxf(y0, (float)y);
    for (int x = (int)floorf(x0); (float)x < x1; x++) {
      const float across = fminf(x1, (float)(x + 1)) - fmaxf(x0, (float)x);
      if (x >= 0 && x < p->pixel_width) Blend(&line[x], argb, (unsigned)((float)alpha * across * down + 0.5f));
    }
  }
}

static void DrawDotGlyph(PascalPaint *p, const PascalMenuGlyph *g, float dot, float left, float top, uint32_t argb,
                         unsigned alpha) {
  for (int row = 0; row < kMenuFontRows; row++)
    for (int i = 0, end; i < g->width; i = end) {
      const unsigned ink = g->row[row][i];
      for (end = i + 1; end < g->width && g->row[row][end] == ink; end++) {}
      if (ink) FillPart(p, left + (float)i * dot, top + (float)row * dot, left + (float)end * dot,
                        top + (float)(row + 1) * dot, argb, alpha * ink / 255);
    }
}

enum { kCellWidth = 8 };
/* One of the game's own characters, with its voicing mark in the line above, where the game has it. */
static void DrawCell(PascalPaint *p, int codepoint, float dot, float left, float top, uint32_t argb, unsigned alpha) {
  enum { kLines = 8, kBlank = 0xCF };
  const int tile = PascalCell_Tile(codepoint), mark = PascalCell_Mark(codepoint);
  if (tile == kBlank) return;
  for (int shadow = 1; shadow >= 0; shadow--) {
    const float by = (float)shadow * dot;
    const uint32_t ink = shadow ? 0xFF000000 : argb;
    const unsigned strength = shadow ? alpha / 2 : alpha;
    DrawDotGlyph(p, PascalMenuFont_Tile(tile), dot, left + by, top + by, ink, strength);
    if (mark) DrawDotGlyph(p, PascalMenuFont_Tile(mark), dot, left + by, top - kLines * dot + by, ink, strength);
  }
}

static float LayoutDots(PascalPaint *p, const Hand *hand, float x, float y, uint32_t argb, const char *text,
                        const char *end) {
  enum { kCapital = 7 };
  const float start = x, top = roundf(y + hand->middle - (kCapital / 2.0f + 1) * hand->dot);
  const unsigned alpha = p ? Alpha(p, argb) : 0;
  float spare = 0; /* what the last letter keeps free behind it */
  for (const char *next = text; *text && (!end || text < end); text = next) {
    const int codepoint = NextCodepoint(&next);
    if (PascalCell_Is(codepoint)) {
      if (alpha) DrawCell(p, codepoint, hand->dot, x, top, Tinted(text, argb), alpha);
      x += kCellWidth * hand->dot, spare = 0;
      continue;
    }
    const PascalMenuGlyph *g = DotGlyph(hand, codepoint);
    if (alpha && *text != ' ') {
      DrawDotGlyph(p, g, hand->dot, x + hand->dot, top + hand->dot, 0xFF000000, alpha / 2);
      DrawDotGlyph(p, g, hand->dot, x, top, Tinted(text, argb), alpha);
    }
    x += (float)(g->width + hand->gap) * hand->dot, spare = (float)(hand->gap - 1) * hand->dot;
  }
  return x > start ? x - start - spare : 0;
}

/* Lays out the text up to `end` (or its end) from x in pixels; draws it if p is given. */
static float Layout(PascalPaint *p, const Hand *hand, float x, float y, uint32_t argb, const char *text,
                    const char *end) {
  if (hand->font < 0) return LayoutDots(p, hand, x, y, argb, text, end);
  const int font = hand->font, pixels = hand->pixels;
  const stbtt_fontinfo *info = &s_fonts[font].info;
  const float scale = stbtt_ScaleForPixelHeight(info, (float)pixels), start = x;
  int ascent, previous = 0;
  stbtt_GetFontVMetrics(info, &ascent, NULL, NULL);
  const int baseline = (int)lroundf(y + (float)ascent * scale - kReadableLift * (float)pixels);
  const unsigned alpha = p ? Alpha(p, argb) : 0;
  while (*text && (!end || text < end)) {
    const uint32_t ink = Tinted(text, argb);
    const Glyph *g = FindGlyph(font, pixels, NextCodepoint(&text));
    if (previous) x += scale * (float)Kerning(font, previous, g->index);
    previous = g->index;
    const int left = (int)lroundf(x) + g->dx, top = baseline + g->dy;
    for (int j = 0; alpha && g->cover && j < g->h; j++) {
      if (top + j < 0 || top + j >= p->pixel_height) continue;
      uint32_t *line = p->pixels + (size_t)(top + j) * p->pixel_width;
      for (int i = 0; i < g->w; i++) {
        const unsigned c = g->cover[j * g->w + i];
        if (c && left + i >= 0 && left + i < p->pixel_width) Blend(&line[left + i], ink, alpha * c / 255);
      }
    }
    x += g->advance;
  }
  return x - start;
}

static bool AllFigures(const char *text) { return *text && !text[strspn(text, "0123456789/+-% ")]; }

/* Headings, and figures that stand out, get the game's own letters; words and small print the narrow ones. */
static Hand HandInDots(const PascalPaint *p, PascalFace face, float size, const char *text) {
  enum { kSmall = 27, kLarge = 36, kLarger = 40, kLargest = 52 };
  const int units = size < kSmall ? 2 : size < kLarger ? 3 : size < kLargest ? 4 : 5;
  const bool wide = size >= kLarge || (face == kPascalFace_Strong && (size >= kSmall || AllFigures(text)));
  return (Hand){.font = -1, .wide = wide, .gap = wide && size >= kSmall ? kMenuFontGap : 1,
                .dot = TextDot(p, units), .middle = 0.54f * size * p->scale};
}

static Hand TakeUp(const PascalPaint *p, PascalFace face, float size, const char *text) {
  if (!s_readable || PascalCell_In(text)) return HandInDots(p, face, size, text); /* the fonts have no kana */
  const int pixels = Pixels(p, size * kReadableSize);
  return (Hand){.font = (int)face, .pixels = pixels < 6 ? 6 : pixels};
}

/* Smaller step by step: letters closer together, narrow letters, smaller dots. */
static bool Squeeze(const PascalPaint *p, Hand *hand) {
  if (hand->wide && hand->gap > 1) return hand->gap = 1, true;
  if (hand->wide) return hand->wide = false, true;
  const float least = TextDot(p, 2);
  if (hand->dot <= least) return false;
  hand->dot = fmaxf(hand->dot - p->scale, least);
  if (hand->dot > least + 0.5f) hand->dot = fmaxf(roundf(hand->dot), least);
  return true;
}

/* The text itself if it fits; else as much of it as does, and dots after it. */
static const char *Shorten(const Hand *hand, const char *text, float most, char *out, size_t size) {
  if (Layout(NULL, hand, 0, 0, 0, text, NULL) <= most) return text;
  size_t length = 0;
  for (const char *next = text; *next;) {
    NextCodepoint(&next);
    const size_t upto = (size_t)(next - text);
    if (upto + 4 > size) break;
    snprintf(out, size, "%.*s\xE2\x80\xA6", (int)upto, text);
    if (Layout(NULL, hand, 0, 0, 0, out, NULL) > most) break;
    length = upto;
  }
  snprintf(out, size, "%.*s\xE2\x80\xA6", (int)length, text);
  return out;
}

static float Write(PascalPaint *p, const Hand *hand, float x, float y, PascalAlign align, uint32_t argb,
                   const char *text) {
  const float width = Layout(NULL, hand, 0, 0, 0, text, NULL);
  float left = x * p->scale;
  if (align == kPascalAlign_Center) left -= width / 2;
  if (align == kPascalAlign_Right) left -= width;
  Layout(p, hand, roundf(left), y * p->scale, argb, text, NULL);
  return width / p->scale;
}

float PascalPaint_TextWidth(PascalPaint *p, PascalFace face, float size, const char *text) {
  const Hand hand = TakeUp(p, face, size, text);
  return Layout(NULL, &hand, 0, 0, 0, text, NULL) / p->scale;
}

float PascalPaint_Text(PascalPaint *p, PascalFace face, float size, float x, float y, PascalAlign align, uint32_t argb,
                       const char *text) {
  const Hand hand = TakeUp(p, face, size, text);
  return Write(p, &hand, x, y, align, argb, text);
}

float PascalPaint_TextFit(PascalPaint *p, PascalFace face, float size, float x, float y, float most, PascalAlign align,
                          uint32_t argb, const char *text) {
  if (most <= 0) return 0;
  Hand hand = TakeUp(p, face, size, text);
  const float limit = most * p->scale;
  const float width = Layout(NULL, &hand, 0, 0, 0, text, NULL);
  if (width <= limit || width <= 0) return Write(p, &hand, x, y, align, argb, text);
  char cut[256];
  if (hand.font < 0) {
    while (Squeeze(p, &hand) && Layout(NULL, &hand, 0, 0, 0, text, NULL) > limit) {}
    return Write(p, &hand, x, y, align, argb, Shorten(&hand, text, limit, cut, sizeof(cut)));
  }
  const float least_size = size * 0.6f;
  const float smaller = fmaxf(size * limit / width, least_size);
  const int least_pixels = Pixels(p, least_size * kReadableSize) < 6 ? 6 : Pixels(p, least_size * kReadableSize);
  hand = TakeUp(p, face, smaller, text);
  while (hand.pixels > least_pixels && Layout(NULL, &hand, 0, 0, 0, text, NULL) > limit) hand.pixels--;
  const float actual_size = (float)hand.pixels / (p->scale * kReadableSize);
  return Write(p, &hand, x, y + (size - actual_size) * 0.55f, align, argb,
               Shorten(&hand, text, limit, cut, sizeof(cut)));
}

float PascalPaint_Paragraph(PascalPaint *p, PascalFace face, float size, float x, float y, float w, uint32_t argb,
                            const char *text, int shown, bool draw) {
  enum { kCellBlank = 0xCF };
  const float pitch = size * 1.22f, limit = w * p->scale;
  Hand hand = TakeUp(p, face, size, text);
  const char *line = text, *last = shown < 0 ? NULL : text + shown;
  float height = 0;
  while (*line) {
    const char *end = line, *break_at = NULL, *resume_at = NULL;
    for (;;) {
      const char *at = end;
      if (!*at || *at == '\n') {
        if (break_at && Layout(NULL, &hand, 0, 0, 0, line, at) > limit) {
          end = break_at;
        } else {
          end = at;
          resume_at = *at == '\n' ? at + 1 : at;
        }
        break;
      }
      const char *after = at;
      const int cp = NextCodepoint(&after);
      const bool space = *at == ' ' || (PascalCell_Is(cp) && PascalCell_Tile(cp) == kCellBlank);
      if (space) {
        if (break_at && Layout(NULL, &hand, 0, 0, 0, line, at) > limit) {
          end = break_at;
          break;
        }
        break_at = at;
        resume_at = after;
        end = after;
        continue;
      }
      if (PascalCell_Is(cp) && at > line) {
        if (Layout(NULL, &hand, 0, 0, 0, line, after) > limit) {
          if (break_at && break_at > line) {
            end = break_at;
          } else {
            end = at;
            resume_at = at;
          }
          break;
        }
        break_at = after;
        resume_at = after;
      } else if (!break_at && at > line && limit > 0 && Layout(NULL, &hand, 0, 0, 0, line, after) > limit) {
        end = at;
        resume_at = at;
        break;
      }
      end = after;
    }
    if (draw && (!last || line < last))
      Layout(p, &hand, roundf(x * p->scale), (y + height) * p->scale, argb, line, last && last < end ? last : end);
    height += pitch;
    line = resume_at ? resume_at : (*end ? end + 1 : end);
  }
  return height;
}

/* ---- Pictures ---- */

/* For each pixel of the target, the source pixel under it, and how much of the next one shows
 * through: only where the edge between the two falls inside the target's pixel. */
typedef struct Step { int at; unsigned next; } Step;

static void FindSteps(Step *steps, int count, float start, float per_pixel, int first, int last) {
  for (int i = 0; i < count; i++) {
    const float from = start + (float)i * per_pixel, to = from + per_pixel;
    int at = (int)floorf(from);
    const float edge = (float)(at + 1);
    float next = to > edge ? (to - edge) / per_pixel : 0;
    if (at < first) at = first, next = 0;
    if (at >= last) at = last, next = 0;
    steps[i] = (Step){at, (unsigned)(fminf(next, 1) * 256)};
  }
}

static inline uint32_t Lerp(uint32_t a, uint32_t b, unsigned t) {
  const uint32_t rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8 & 0xFF00FF;
  const uint32_t g = ((a & 0x00FF00) * (256 - t) + (b & 0x00FF00) * t) >> 8 & 0x00FF00;
  return 0xFF000000u | rb | g;
}

enum { kMaxTarget = 8192 };

static void Enlarge(const uint32_t *from, const Step *steps, int count, uint32_t *to) {
  for (int i = 0; i < count; i++) {
    const uint32_t *s = &from[steps[i].at];
    to[i] = steps[i].next ? Lerp(s[0], s[1], steps[i].next) : s[0] | 0xFF000000u;
  }
}

void PascalPaint_Picture(PascalPaint *p, const uint32_t *source, int stride, int sx, int sy, int sw, int sh, float x,
                         float y, float w, float h) {
  static Step across[kMaxTarget];
  static uint32_t lines[2][kMaxTarget];
  int kept[2] = {-2, -2}; /* none, and none that comes before the first */
  bool repeats = false; /* the later of the two lines is the same as the one before */
  const int full_left = Pixels(p, x), full_top = Pixels(p, y), full_right = Pixels(p, x + w),
      full_bottom = Pixels(p, y + h);
  const int left = Clamp(full_left, 0, p->pixel_width), right = Clamp(full_right, 0, p->pixel_width);
  const int top = Clamp(full_top, 0, p->pixel_height), bottom = Clamp(full_bottom, 0, p->pixel_height);
  const int count = right - left < kMaxTarget ? right - left : kMaxTarget;
  if (count <= 0 || bottom <= top) return;
  const float per_x = (float)sw / (float)(full_right - full_left), per_y = (float)sh / (float)(full_bottom - full_top);
  FindSteps(across, count, (float)sx + (float)(left - full_left) * per_x, per_x, sx, sx + sw - 1);
  for (int i = top; i < bottom; i++) {
    Step down;
    FindSteps(&down, 1, (float)sy + (float)(i - full_top) * per_y, per_y, sy, sy + sh - 1);
    for (int k = 0; k < (down.next ? 2 : 1); k++) {
      const int row = down.at + k;
      if (kept[row & 1] == row) continue;
      const uint32_t *from = source + (size_t)row * stride;
      repeats = kept[~row & 1] == row - 1 && !memcmp(from + sx, from - stride + sx, (size_t)sw * sizeof(*from));
      if (repeats) memcpy(lines[row & 1], lines[~row & 1], (size_t)count * sizeof(**lines));
      else Enlarge(from, across, count, lines[row & 1]);
      kept[row & 1] = row;
    }
    uint32_t *to = p->pixels + (size_t)i * p->pixel_width + left;
    const uint32_t *a = lines[down.at & 1], *b = lines[(down.at + 1) & 1];
    if (!down.next || repeats) memcpy(to, a, (size_t)count * sizeof(*to));
    else
      for (int k = 0; k < count; k++) to[k] = Lerp(a[k], b[k], down.next);
  }
}

void PascalPaint_Cutout(PascalPaint *p, const uint32_t *source, int stride, int sx, int sy, int sw, int sh, float x,
                        float y, float w, float h, float strength) {
  static Step across[kMaxTarget];
  const int full_left = Pixels(p, x), full_top = Pixels(p, y), full_right = Pixels(p, x + w),
      full_bottom = Pixels(p, y + h);
  const int left = Clamp(full_left, 0, p->pixel_width), right = Clamp(full_right, 0, p->pixel_width);
  const int top = Clamp(full_top, 0, p->pixel_height), bottom = Clamp(full_bottom, 0, p->pixel_height);
  const int count = right - left < kMaxTarget ? right - left : kMaxTarget;
  if (count <= 0 || bottom <= top) return;
  const float per_x = (float)sw / (float)(full_right - full_left), per_y = (float)sh / (float)(full_bottom - full_top);
  FindSteps(across, count, (float)sx + (float)(left - full_left) * per_x, per_x, sx, sx + sw - 1);
  for (int i = top; i < bottom; i++) {
    Step down;
    FindSteps(&down, 1, (float)sy + (float)(i - full_top) * per_y, per_y, sy, sy + sh - 1);
    const uint32_t *a = source + (size_t)down.at * stride, *b = down.next ? a + stride : a;
    uint32_t *to = p->pixels + (size_t)i * p->pixel_width + left;
    for (int k = 0; k < count; k++) {
      const int at = across[k].at, next = across[k].next ? at + 1 : at;
      if (next == at && a == b) { /* one pixel of the source, as nearly everywhere */
        if (a[at] >> 24) Blend(&to[k], a[at], (unsigned)(255 * strength * p->fade));
        continue;
      }
      const uint32_t from[4] = {a[at], a[next], b[at], b[next]};
      if (!((from[0] | from[1] | from[2] | from[3]) >> 24)) continue;
      const unsigned u = across[k].next, v = down.next;
      const unsigned part[4] = {(256 - u) * (256 - v), u * (256 - v), (256 - u) * v, u * v};
      uint32_t seen = 0, red = 0, green = 0, blue = 0; /* of 65536 */
      for (int n = 0; n < 4; n++) {
        if (!(from[n] >> 24)) continue;
        seen += part[n];
        red += (from[n] >> 16 & 255) * part[n], green += (from[n] >> 8 & 255) * part[n];
        blue += (from[n] & 255) * part[n];
      }
      if (seen) Blend(&to[k], red / seen << 16 | green / seen << 8 | blue / seen,
                      (unsigned)((float)seen / 65536 * 255 * strength * p->fade));
    }
  }
}

void PascalPaint_Sprite(PascalPaint *p, const uint32_t *source, int stride, int sw, int sh, float x, float y, float w,
                        float h, float strength) {
  const int left = Pixels(p, x), top = Pixels(p, y), right = Pixels(p, x + w), bottom = Pixels(p, y + h);
  for (int i = Clamp(top, 0, p->pixel_height); i < Clamp(bottom, 0, p->pixel_height); i++) {
    const uint32_t *from = source + (size_t)((i - top) * sh / (bottom - top)) * stride;
    uint32_t *to = p->pixels + (size_t)i * p->pixel_width;
    for (int k = Clamp(left, 0, p->pixel_width); k < Clamp(right, 0, p->pixel_width); k++) {
      const uint32_t s = from[(k - left) * sw / (right - left)];
      if (s >> 24) Blend(&to[k], s, (unsigned)((float)(s >> 24) * strength * p->fade));
    }
  }
}

void PascalPaint_Resize(const uint32_t *source, int stride, int sw, int sh, uint32_t *out, int tw, int th) {
  for (int y = 0; y < th; y++) {
    const int y0 = y * sh / th, y1 = (y + 1) * sh / th;
    for (int x = 0; x < tw; x++) {
      const int x0 = x * sw / tw, x1 = (x + 1) * sw / tw;
      unsigned red = 0, green = 0, blue = 0, count = 0;
      for (int j = y0; j < (y1 > y0 ? y1 : y0 + 1); j++)
        for (int i = x0; i < (x1 > x0 ? x1 : x0 + 1); i++, count++) {
          const uint32_t s = source[(size_t)j * stride + i];
          red += s >> 16 & 0xFF, green += s >> 8 & 0xFF, blue += s & 0xFF;
        }
      out[(size_t)y * tw + x] = 0xFF000000u | red / count << 16 | green / count << 8 | blue / count;
    }
  }
}
