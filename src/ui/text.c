#include "ui/text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/ppu.h"
#include "ui/name_hint.h"
#include "ui/script.h"
#include "ui/text_layer.h"

enum {
  kListLayer = 0, kBoxLayer = 2, kPartyLayer = 3, kLastText = 0xAA, kArrow = 0xAB,
  kBoxTop = 14, kBoxBottom = 27, kBoxLeft = 4, kBoxRight = 27, /* tiles; the message box, up to its cursor */
  kPitch = 14, kTextSize = 13, kTightSize = 9, /* native pixels */
  kClosePitch = 10, /* for a message with more lines than the box */
  kTightPitch = 9,  /* and in a box of two lines, where they also begin a little higher */
  kHigher = 2,
  kMaxWrapped = 16,
};

/* Whether the message box hides this pixel of the party list. */
static bool Covered(const PascalTextLayer *box, int x, int y) {
  const int row = box->source[y];
  const uint16_t entry = box->map[(row >> 3) * 32 + x / 8];
  const int line = entry & 0x8000 ? 7 - (row & 7) : row & 7;
  return g_ppu->vram[(box->tiles + (entry & 0x3FF) * 8 + line) & 0x7FFF] != 0;
}

static unsigned Luma(uint32_t p) {
  return (p >> 16 & 255) + (p >> 8 & 255) * 2 + (p & 255);
}

static uint32_t Darkest(const uint32_t *line, int first, int last, int scale) {
  uint32_t found = line[first * 8 * scale];
  for (int x = first * 8; x < (last + 1) * 8; x++)
    if (Luma(line[x * scale]) < Luma(found)) found = line[x * scale];
  return found;
}

/* The colour behind the text on a line: the one beside it, unless a cursor that
 * ends before that is there. The cursor also tints the text, so anything about
 * as bright as the text counts as text. */
static uint32_t Behind(const uint32_t *line, int first, int last, int scale, uint32_t ink, uint32_t beside) {
  const int end = (last + 1) * 8;
  int most = 0, matches = 0;
  uint32_t found = beside;
  for (int x = first * 8; x < end; x++) {
    int same = 0;
    matches += line[x * scale] == beside;
    if (Luma(line[x * scale]) * 4 >= Luma(ink) * 3) continue;
    for (int i = x; i < end; i++) same += line[i * scale] == line[x * scale];
    if (same > most) most = same, found = line[x * scale];
  }
  return matches >= last + 1 - first ? beside : found; /* an eighth of the line */
}

/* Paints out one row's Japanese with the colour beside it on every scanline.
 * Returns the text's colour, or 0 if there was nothing to see. */
static uint32_t Erase(PascalCanvas *c, int scale, const PascalTextLayer *l, int row, int first, int last,
                      const PascalTextLayer *box) {
  const PascalTextRow *text = &l->rows[row];
  const int height = c->height / scale, top = PascalTextLayer_RowTop(l, text->map_row, height);
  const int start = top > 8 ? top - 8 : 0, end = top + 8 < height ? top + 8 : height;
  const bool after = last + 1 < kPascalColumns && text->cells[last + 1] == kPascalBlank &&
                     (first == 0 || text->cells[first - 1] != kPascalBlank || last < kBoxRight);
  /* A line across the box has the border on one side and the wait arrow or the
   * border on the other. The arrow of a long list may also follow the text. */
  const int beyond = l->map && last + 1 < kPascalColumns ? l->map[text->map_row * 32 + last + 1] & 0x3FF : 0;
  const bool arrow = beyond == kArrow;
  const bool full = arrow || (first <= kBoxLeft && last >= kBoxRight - 1);
  const bool right = after || (first == 0 && last + 1 < kPascalColumns);
  const int clean = ((right ? last + 1 : first - 1) * 8 + 4) * scale;
  uint32_t ink = 0;
  unsigned best = 0, paper = 0;
  for (int y = start; y < end; y++) {
    if (l->source[y] >> 3 != text->map_row) continue;
    const uint32_t *p = c->pixels + (size_t)y * scale * c->width;
    const uint32_t beside = full ? Darkest(p, first, last, scale) : p[clean];
    if (box && Covered(box, clean / scale, y)) continue;
    if (Luma(beside) > paper) paper = Luma(beside);
    for (int x = first * 8; x < (last + 1) * 8; x++)
      if (!(box && Covered(box, x, y)) && Luma(p[x * scale]) >= best) best = Luma(p[x * scale]), ink = p[x * scale];
  }
  if (best < paper + 64) return 0;
  for (int y = start; y < end; y++) {
    const bool marks = l->source[y] >> 3 == text->map_row - 1;
    if (l->source[y] >> 3 != text->map_row && !marks) continue;
    for (int sy = y * scale; sy < (y + 1) * scale; sy++) {
      uint32_t *p = c->pixels + (size_t)sy * c->width;
      const uint32_t background = full ? Darkest(p, first, last, scale)
                                       : Behind(p, first, last, scale, ink, p[clean]);
      for (int x = first * 8 * scale; x < (last + 1) * 8 * scale; x++)
        if (!marks || text->cells[x / 8 / scale] >> 8) p[x] = background;
    }
  }
  return ink;
}

typedef struct Wrapped {
  int count;
  char *line[kMaxWrapped];
} Wrapped;

/* Breaks the text at spaces so that every line fits. Edits it in place. */
static void Wrap(char *text, int size, int width, Wrapped *w) {
  w->count = 0;
  while (*text && w->count < kMaxWrapped) {
    char *line = text, *space = NULL, *s = text;
    for (;; s++) {
      if (*s && *s != ' ' && *s != '\n') continue;
      const char end = *s;
      *s = 0;
      const bool fits = PascalCanvas_TextWidth(size, line) <= width;
      if (!fits && space) {
        *s = end;
        *space = 0;
        text = space + 1;
        break;
      }
      if (end != ' ') {
        text = end ? s + 1 : s;
        break;
      }
      *s = ' ';
      space = s;
    }
    w->line[w->count++] = line;
  }
}

static void EraseLabel(PascalCanvas *c, int scale, PascalTextLayer *l, int index, const PascalTextLayer *box) {
  const PascalLabel *label = &l->label[index];
  const int top = PascalTextLayer_RowTop(l, l->rows[label->row].map_row, c->height / scale);
  l->ink[index] = 0;
  if (top < 0 || top + 7 >= c->height / scale) return;
  for (int i = 0; i < label->rows; i++) {
    int last = kPascalColumns - 1;
    while (last > label->first && (last > label->last || l->rows[label->row + i].cells[last] == kPascalBlank)) last--;
    /* A later row may start further left than the first one. */
    int first = kBoxLeft;
    while (first < label->first && l->rows[label->row + i].cells[first] == kPascalBlank) first++;
    if (!i || first > label->first) first = label->first;
    const uint32_t ink = Erase(c, scale, l, label->row + i, first, last < first ? first : last, box);
    if (ink) l->ink[index] = ink;
  }
}

/* Whether the frame of a box runs through this cell. */
static bool IsFrame(const PascalTextLayer *l, int row, int column) {
  const int tile = l->map ? l->map[row * 32 + column] & 0x3FF : 0;
  return tile && tile != kPascalBlank && tile > kLastText && tile != kArrow;
}

static void DrawDialogue(PascalCanvas *c, int scale, const PascalTextLayer *l, const PascalLabel *label, uint32_t ink) {
  const PascalTextRow *rows = &l->rows[label->row];
  const int top = PascalTextLayer_RowTop(l, rows[0].map_row, c->height / scale);
  /* The text may use the box down to its last line or to the next text. */
  int lines = label->rows;
  if (rows[0].map_row >= kBoxTop)
    while (rows[0].map_row + 2 * lines < kBoxBottom && !IsFrame(l, rows[0].map_row + 2 * lines - 1, label->first) &&
           PascalTextLayer_RowTop(l, rows[0].map_row + 2 * lines, c->height / scale) >= 0) lines++;
  if (label->row + label->rows < l->count) {
    const int next = (rows[label->rows].map_row - rows[0].map_row) / 2;
    if (next < lines) lines = next;
  }
  const int left = label->first * 8 * scale, width = kBoxRight * 8 * scale - left;
  char text[kPascalMaxEnglish];
  Wrapped w;
  int size = kTextSize * scale, pitch = kPitch * scale, above = scale;
  if (PascalFont_IsMenus()) {
    memcpy(text, label->english, sizeof(text));
    Wrap(text, size, width, &w);
    const bool close = w.count > lines, tight = close && lines == 2;
    above = tight ? kHigher * scale : 0;
    pitch = (tight ? kTightPitch : close ? kClosePitch : kPitch) * scale;
  } else for (;; size -= 2) {
    memcpy(text, label->english, sizeof(text));
    Wrap(text, size, width, &w);
    pitch = w.count > lines ? kPitch * scale * lines / w.count : kPitch * scale;
    if (size <= pitch * kTextSize / kPitch || size <= 7 * scale) break;
  }
  int bottom = c->height; /* the box may shrink while its text is taken away */
  for (int i = label->row + label->rows - 1; l->wiped && i >= label->row && l->gone[i]; i--)
    bottom = top * scale + (l->rows[i].map_row - rows[0].map_row) / 2 * kPitch * scale;
  for (int i = 0; i < w.count; i++) {
    if (top * scale + i * pitch >= bottom) break;
    if (i * pitch >= lines * kPitch * scale) break; /* the box is still growing */
    const int start = (int)(w.line[i] - text);
    if (start >= label->shown) break;
    if (start + (int)strlen(w.line[i]) > label->shown) {
      int cut = label->shown - start;
      while (cut > 0 && ((unsigned char)w.line[i][cut] & 0xC0) == 0x80) cut--;
      w.line[i][cut] = 0;
    }
    PascalCanvas_Text(c, left, top * scale - above - (size - 8 * scale) / 2 + i * pitch, size, ink, w.line[i]);
  }
}

/* Whether a picture fills this cell: every line of it stands out from the line
 * behind the name. A cursor's bar does not, because its edges are dark. */
static bool IsPicture(const PascalCanvas *c, int scale, int top, int column, int name) {
  for (int y = top < 0 ? 0 : top; y < top + 8 && y < c->height / scale; y++) {
    const uint32_t *p = c->pixels + (size_t)y * scale * c->width;
    const int difference = (int)Luma(p[(column * 8 + 4) * scale]) - (int)Luma(p[name * 8 * scale]);
    if (abs(difference) < 64) return false;
  }
  return true;
}

/* Whether another row of names touches this one: a table such as the statistics. */
static bool IsTight(const PascalTextLayer *l, const PascalLabel *label) {
  const PascalTextRow *row = &l->rows[label->row];
  return (label->row && row[-1].map_row == row->map_row - 1) ||
         (label->row + 1 < l->count && row[1].map_row == row->map_row + 1);
}

/* The width a name may take: up to the next text, picture or frame, less a small gap. */
static int NameRoom(const PascalCanvas *c, int scale, const PascalTextLayer *l, const PascalLabel *label) {
  enum { kGap = 3, kEdge = 30 };
  const PascalTextRow *row = &l->rows[label->row];
  const int top = PascalTextLayer_RowTop(l, row->map_row, c->height / scale);
  int next = label->last + 1;
  while (next < kPascalColumns && row->cells[next] == kPascalBlank && next < kEdge && !IsFrame(l, row->map_row, next) &&
         !IsPicture(c, scale, top, next, label->first)) next++;
  return ((next - label->first) * 8 - kGap) * scale;
}

static bool IsTooWide(int size, const char *text, int width, PascalLetters letters) {
  PascalFont_Tighten(letters);
  const bool wide = PascalCanvas_TextWidth(size, text) > width;
  PascalFont_Tighten(kPascalLetters_Usual);
  return wide;
}

static void MeasureName(const PascalCanvas *c, int scale, PascalTextLayer *l, int index) {
  const PascalLabel *label = &l->label[index];
  const int width = NameRoom(c, scale, l, label);
  const bool menus = PascalFont_IsMenus();
  int size = (IsTight(l, label) && !menus ? kTightSize : kTextSize) * scale;
  l->brief[index] = label->brief && IsTooWide(size, label->english, width, kPascalLetters_Close);
  const char *text = l->brief[index] ? label->brief : label->english;
  while (!menus && size > 6 * scale && PascalCanvas_TextWidth(size, text) > width) size--;
  l->size[index] = size;
}

/* Names below each other get one size, and in a table all or none are short. */
static void DrawName(PascalCanvas *c, int scale, const PascalTextLayer *l, int index) {
  const PascalLabel *label = &l->label[index];
  const int top = PascalTextLayer_RowTop(l, l->rows[label->row].map_row, c->height / scale);
  const bool menus = PascalFont_IsMenus(), tight = IsTight(l, label);
  bool brief = l->brief[index];
  int size = l->size[index];
  for (int i = 0; i < l->labels; i++) {
    if (!l->ink[i] || l->label[i].dialogue || l->label[i].first != label->first) continue;
    if (l->size[i] < size) size = l->size[i];
    if (tight && label->brief && IsTight(l, &l->label[i])) brief |= l->brief[i];
  }
  const char *text = brief ? label->brief : label->english;
  const int room = NameRoom(c, scale, l, label);
  PascalLetters letters = kPascalLetters_Usual;
  while (letters < kPascalLetters_Narrow && IsTooWide(size, text, room, letters)) letters++;
  PascalFont_Tighten(letters);
  PascalCanvas_Text(c, label->first * 8 * scale, (menus ? top : top - 1) * scale - (size - 8 * scale) / 2, size,
                    l->ink[index], text);
  PascalFont_Tighten(kPascalLetters_Usual);
}

/* Keeps the lines where the message box and the party list meet, and puts back
 * the box's pixels once the names are drawn. */
static void Keep(PascalCanvas *c, int scale, const PascalTextLayer *box, bool restore) {
  static uint32_t *kept;
  static size_t room;
  const size_t size = (size_t)c->width * c->height;
  if (size > room) {
    free(kept);
    kept = malloc(size * sizeof(*kept));
    room = kept ? size : 0;
  }
  if (!kept) return;
  if (!restore) {
    memcpy(kept, c->pixels, size * sizeof(*kept));
    return;
  }
  for (int y = 0; y < c->height; y++)
    for (int x = 0; x < c->width && x < 256 * scale; x += scale)
      if (Covered(box, x / scale, y / scale))
        memcpy(c->pixels + (size_t)y * c->width + x, kept + (size_t)y * c->width + x, scale * sizeof(*kept));
}

static void DrawLayer(PascalCanvas *c, int scale, PascalTextLayer *l, const PascalTextLayer *box) {
  if (box && l->labels) Keep(c, scale, box, false);
  for (int i = 0; i < l->labels; i++) EraseLabel(c, scale, l, i, box);
  for (int i = 0; i < l->labels; i++)
    if (l->ink[i] && !l->label[i].dialogue) MeasureName(c, scale, l, i);
  for (int i = 0; i < l->labels; i++) {
    if (!l->ink[i]) continue;
    if (l->label[i].dialogue) DrawDialogue(c, scale, l, &l->label[i], l->ink[i]);
    else DrawName(c, scale, l, i);
  }
  if (box && l->labels) Keep(c, scale, box, true);
}

/* Whether the box that follows a lost battle is up: sprites are on, and their
 * tiles hold its text, whose first two letters are the same. */
static bool IsGameOver(void) {
  enum { kLayers = 0x0F74, kWithSprites = 0x11, kFirstLetter = 0x5320, kTileWords = 16 };
  const uint16_t *letter = g_ppu->vram + kFirstLetter;
  uint16_t any = 0;
  for (int i = 0; i < 8; i++) {
    any |= letter[i];
    if (letter[i] != letter[i + kTileWords]) return false;
  }
  return any && g_ram[kLayers] == kWithSprites;
}

/* Two scenes in mode 7 write with sprites, on whole tiles. */
static void DrawSprites(PascalCanvas *c, int scale) {
  static PascalTextLayer l;
  l.count = PascalScript_SpriteRows(l.rows, 4);
  const bool typed = l.count != 0;
  if (!typed && IsGameOver()) l.count = PascalScript_GameOverRows(l.rows);
  for (int y = 0; y < c->height / scale; y++) l.source[y] = (uint8_t)y;
  l.labels = PascalScript_Translate(l.rows, l.count, typed, false, l.label, kPascalMaxLabels);
  DrawLayer(c, scale, &l, NULL);
}

/* The title and the card before it are pictures on background 1. A row of one is
 * kept as its place in the map and 32 tile numbers. */
static bool ShowsPicture(uint32_t address) {
  enum { kPalette = 0x2000 };
  const int at = (PPU_bgTilemapAdr(g_ppu, 0) & 0x7C00) + (*RomPtr(address) | *RomPtr(address + 1) << 8);
  for (int i = 0; i < 32; i++)
    if (g_ppu->vram[(at + i) & 0x7FFF] != (kPalette | *RomPtr(address + 2 + i))) return false;
  return true;
}

static void DrawCentered(PascalCanvas *c, int scale, int top, uint32_t ink, const char *text) {
  const int size = kTextSize * scale;
  PascalCanvas_Text(c, (c->width - PascalCanvas_TextWidth(size, text)) / 2, top * scale, size, ink, text);
}

static void DrawPictures(PascalCanvas *c, int scale) {
  enum {
    kCard = 0x0FD624, kCardTop = 12 * 8, kCardBottom = 14 * 8,
    kTitle = 0x0FD66A, kTitleTop = 4 * 8, kTitleBottom = 88, kVisible = 128,
  };
  const char *card = PascalScript_Picture(kCard), *title = PascalScript_Picture(kTitle);
  if (card && ShowsPicture(kCard)) {
    uint32_t ink = 0xFF000000;
    for (int y = kCardTop * scale; y < kCardBottom * scale; y++) {
      uint32_t *line = c->pixels + (size_t)y * c->width;
      for (int x = 0; x < c->width; x++) {
        if (Luma(line[x]) > Luma(ink)) ink = line[x];
        line[x] = line[0];
      }
    }
    DrawCentered(c, scale, kCardTop, ink, card);
  } else if (title && ShowsPicture(kTitle)) {
    /* The logo is wiped in upwards: its first row comes last. */
    uint32_t ink = 0;
    for (int y = kTitleTop * scale; y < (kTitleTop + 8) * scale; y += scale)
      for (int x = 0; x < c->width; x += scale) {
        const uint32_t p = c->pixels[(size_t)y * c->width + x];
        if ((p >> 16 & 255) > (ink >> 16 & 255)) ink = p;
      }
    if ((int)(ink >> 16 & 255) * 15 >= kVisible * PPU_brightness(g_ppu) && PPU_brightness(g_ppu))
      DrawCentered(c, scale, kTitleBottom, ink, title);
  }
}

/* The light blue of the game's cursors, as dark as the ink is while the picture fades. */
static uint32_t HintInk(uint32_t ink) {
  enum { kRed = 0x70, kGreen = 0xD0, kBlue = 0xF8 };
  return 0xFF000000u | (ink >> 16 & 255) * kRed / 255 << 16 | (ink >> 8 & 255) * kGreen / 255 << 8 | (ink & 255) * kBlue / 255;
}

/* Beside the letters for a name, where none of their pages has any. */
static void DrawNameHint(PascalCanvas *c, int scale, const PascalTextLayer *l) {
  enum { kLeft = 195, kRoom = 51, kLines = 2, kBelow = 2 }; /* pixels, and rows */
  PascalNameHint hint;
  uint32_t ink = 0;
  for (int i = 0; i < l->labels && !ink; i++) ink = l->ink[i];
  if (!ink || l->count <= kBelow + 1 || !PascalNameHint_Read(&hint)) return;
  char press[32];
  snprintf(press, sizeof(press), "Press %s", hint.button);
  PascalLetters letters = kPascalLetters_Usual;
  int size = kTextSize * scale;
  const int room = kRoom * scale;
  /* "Triangle" leaves no room for more. */
  const bool brief = IsTooWide(size, press, room, kPascalLetters_Narrow);
  const char *const line[kLines] = {brief ? hint.button : press, hint.to_letters ? "for A-Z" : "for KA KI"};
  while (letters < kPascalLetters_Narrow && (IsTooWide(size, line[0], room, letters) ||
                                             IsTooWide(size, line[1], room, letters))) letters++;
  while (!PascalFont_IsMenus() && size > 6 * scale && (IsTooWide(size, line[0], room, letters) ||
                                                      IsTooWide(size, line[1], room, letters))) size--;
  PascalFont_Tighten(letters);
  for (int i = 0; i < kLines; i++) {
    const int top = PascalTextLayer_RowTop(l, l->rows[kBelow + i].map_row, c->height / scale);
    if (top >= 0) PascalCanvas_Text(c, kLeft * scale, top * scale - (size - 8 * scale) / 2, size, HintInk(ink),
                                    line[i]);
  }
  PascalFont_Tighten(kPascalLetters_Usual);
}

/* Whether there is English at all. */
static bool Loaded(void) {
  static int loaded = -1;
  if (loaded < 0) loaded = PascalScript_Load();
  return loaded;
}

void PascalText_DrawParty(PascalCanvas *c, int scale) {
  static PascalTextLayer party;
  if (!Loaded() || PPU_forcedBlank(g_ppu) || PPU_mode(g_ppu)) return;
  PascalTextLayer_Read(&party, kPartyLayer, c->height / scale, false, true, true);
  DrawLayer(c, scale, &party, NULL);
  DrawNameHint(c, scale, &party);
}

void PascalText_DrawWindows(PascalCanvas *c, int scale) {
  static PascalTextLayer box;
  const int height = c->height / scale;
  if (!Loaded() || height > 256 || PPU_forcedBlank(g_ppu) || PPU_mode(g_ppu) > 1) return;
  PascalTextLayer_Read(&box, kBoxLayer, height, true, true, true);
  DrawLayer(c, scale, &box, NULL);
}

void PascalText_Draw(PascalCanvas *c, int scale) {
  static PascalTextLayer list, box, party;
  const int height = c->height / scale;
  if (!Loaded() || height > 256 || PPU_forcedBlank(g_ppu) || (PPU_mode(g_ppu) > 1 && PPU_mode(g_ppu) != 7)) return;
  if (PPU_mode(g_ppu) == 7) {
    DrawSprites(c, scale);
    return;
  }
  if (PPU_mode(g_ppu) == 1) DrawPictures(c, scale);
  PascalTextLayer_Read(&box, kBoxLayer, height, true, true, true);
  if (!PPU_mode(g_ppu)) {
    PascalTextLayer_Read(&party, kPartyLayer, height, false, true, true);
    DrawLayer(c, scale, &party, &box);
    DrawNameHint(c, scale, &party);
  } else { /* the item list of the status screen */
    PascalTextLayer_Read(&list, kListLayer, height, false, false, true);
    DrawLayer(c, scale, &list, NULL);
  }
  DrawLayer(c, scale, &box, NULL);
}
