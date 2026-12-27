#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Drawing for the remaster layout: shapes in coarse dots, the lettering of the game's own menus and the
 * enlarged game picture on a canvas of the window's own size. Places and sizes are in units of a 1080th of the
 * canvas height, so a layout looks the same in every window. Colours are ARGB. */

typedef enum PascalFace { kPascalFace_Text, kPascalFace_Strong, kPascalFaceCount } PascalFace;
typedef enum PascalAlign { kPascalAlign_Left, kPascalAlign_Center, kPascalAlign_Right } PascalAlign;
typedef struct PascalPoint { float x, y; } PascalPoint;

typedef struct PascalPaint {
  uint32_t *pixels;
  int pixel_width, pixel_height;
  float scale;          /* pixels per unit */
  float width, height;  /* in units */
  float fade;           /* 0 to 1; everything but the game picture is drawn this strongly */
  bool smooth;          /* shapes with soft edges instead of dots, for very small pictures */
} PascalPaint;

/* False if the canvas cannot be had. */
bool PascalPaint_Begin(PascalPaint *p, int pixel_width, int pixel_height);
/* The same over a picture that is there already. */
void PascalPaint_On(PascalPaint *p, uint32_t *pixels, int pixel_width, int pixel_height);
/* Parts of a text that have a color of their own, until the next call. The pointers are into that very text. */
typedef struct PascalTint { const char *from, *to; uint32_t color; } PascalTint;
void PascalPaint_Tint(const PascalTint *tints, int count);
/* Letters that are larger and hard to mistake for each other, in place of the usual ones. */
void PascalPaint_UseReadable(bool readable);
/* `count` dots of a frame, in units: a whole number of pixels. */
float PascalPaint_Dot(const PascalPaint *p, float count);

void PascalPaint_Fill(PascalPaint *p, float x, float y, float w, float h, uint32_t argb);
/* The same as the ground of a page: it goes dark with the game instead of showing what was there before. */
void PascalPaint_Ground(PascalPaint *p, float x, float y, float w, float h, uint32_t argb);
/* Any shape without holes, given by its corners. */
void PascalPaint_Shape(PascalPaint *p, const PascalPoint *corners, int count, uint32_t argb);
void PascalPaint_Disc(PascalPaint *p, float x, float y, float radius, uint32_t argb);
/* A small disc for a mark that is there many times: the same everywhere. */
void PascalPaint_Spot(PascalPaint *p, float x, float y, float radius, uint32_t argb);
void PascalPaint_Ring(PascalPaint *p, float x, float y, float radius, float thickness, uint32_t argb);

/* One line of UTF-8 text with the top of its line at y. Returns its width. */
float PascalPaint_Text(PascalPaint *p, PascalFace face, float size, float x, float y, PascalAlign align, uint32_t argb,
                       const char *text);
float PascalPaint_TextWidth(PascalPaint *p, PascalFace face, float size, const char *text);
/* The same, made smaller when it is wider than `most`. */
float PascalPaint_TextFit(PascalPaint *p, PascalFace face, float size, float x, float y, float most, PascalAlign align,
                          uint32_t argb, const char *text);
/* Text broken into lines no wider than `w`; also at '\n'. Only the first `shown` bytes are
 * drawn (-1: all), without moving the rest. Returns the height of all lines; p->pixels may
 * be left alone with `draw` false, to measure. */
float PascalPaint_Paragraph(PascalPaint *p, PascalFace face, float size, float x, float y, float w, uint32_t argb,
                            const char *text, int shown, bool draw);

/* Enlarges a part of a picture with sharp, evenly wide pixels. The target is in units. */
void PascalPaint_Picture(PascalPaint *p, const uint32_t *source, int stride, int sx, int sy, int sw, int sh, float x,
                         float y, float w, float h);
/* The same with alpha, for pictures of any size over what is there. */
void PascalPaint_Sprite(PascalPaint *p, const uint32_t *source, int stride, int sw, int sh, float x, float y, float w,
                        float h, float strength);
/* The same for a part of a picture of one color per pixel or none, with pixels as even as PascalPaint_Picture's. */
void PascalPaint_Cutout(PascalPaint *p, const uint32_t *source, int stride, int sx, int sy, int sw, int sh, float x,
                        float y, float w, float h, float strength);
/* Averages a picture down, or repeats its pixels, to fill `tw` by `th` pixels of `out`. */
void PascalPaint_Resize(const uint32_t *source, int stride, int sw, int sh, uint32_t *out, int tw, int th);
