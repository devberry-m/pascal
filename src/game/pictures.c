#include "game/pictures.h"

#include <stdbool.h>
#include <string.h>

#include "common_rtl.h"
#include "game/demons.h"

/* ROM. */
enum {
  kLooks = 0x07C14F, kLookSize = 8, /* four words: sheets, palette, animation in front, animation behind */
  kPalettes = 0x078000, kFirstPalette = 0x28,
  kSheets = 0x288000, kSheetSize = 0x800, kSheetsPerBank = 16, /* 64 tiles each */
  kLayoutBank = 0x060000, kAnimations = 0x068000, kFirstAnimation = 0xB0,
  /* What stands in scenes: a word for the animation, a byte for each sheet, a word for the palette. */
  kFigures = 0x02EB6A, kFigureSize = 10, kFigurePalettes = 0x1CB000, kFirstFigurePalette = 0x60,
  kFigureSheets = 0x248000, kFirstFigureAnimation = 0x2C, kFigureSheetCount = 6, kNoSheet = 0xFF,
};
enum {
  kMore = 0x8000,        /* in the word of the sheets: two others follow, 2 further on */
  kFirstTile = 0x80,     /* what a layout calls the first tile of the first sheet */
  kTiles = 384, kTileSize = 32, kTilesAcross = 16,
  kLeft = 96, kTop = 24, /* where the picture begins, as layouts count */
  kMixed = 4,
};

typedef struct Look {
  uint8_t tiles[kTiles * kTileSize];
  uint32_t color[16];
  int animation[2]; /* in front, behind; -1 for none */
  int left, top;
} Look;

typedef uint8_t Dots[kPascalPictureHeight][kPascalPictureWidth]; /* colors; 0 is see-through */

static int Word(uint32_t at) { return RomPtr(at)[0] | RomPtr(at)[1] << 8; }

static void ReadColors(uint32_t from, Look *look) {
  for (int i = 0; i < 16; i++) {
    const int c = Word(from + 2 * (uint32_t)i);
    look->color[i] = 0;
    for (int k = 0; k < 3; k++) {
      const uint32_t part = c >> 5 * k & 31;
      look->color[i] |= (part << 3 | part >> 2) << (16 - 8 * k);
    }
  }
}

static void CopySheet(uint32_t first, int sheet, uint8_t *to) {
  memcpy(to, RomPtr(first + ((uint32_t)(sheet / kSheetsPerBank) << 16) + sheet % kSheetsPerBank * kSheetSize),
         kSheetSize);
}

static void CopySheets(int two, uint8_t *to) {
  for (int i = 0; i < 2; i++, to += kSheetSize) {
    const int sheet = two >> 8 * i & 0xFF;
    if (i && !sheet) return;
    CopySheet(kSheets, sheet, to);
  }
}

static void ReadLook(int demon, Look *look) {
  const uint32_t at = kLooks + (uint32_t)(demon * kLookSize);
  const int sheets = Word(at), palette = (Word(at + 2) & 0xFF) + kFirstPalette;
  memset(look, 0, sizeof(*look));
  look->left = kLeft, look->top = kTop;
  CopySheets(sheets & ~kMore, look->tiles);
  if (sheets & kMore) {
    const int low = ((sheets & 0xFF) + 2) & 0xFF;
    const int high = (((sheets >> 8) & 0x7F) + 2) & 0x7F;
    CopySheets(low | high << 8, look->tiles + 2 * kSheetSize);
  }
  ReadColors(kPalettes + (uint32_t)palette * 32, look);
  /* The top bit of an animation lets it glide in. */
  for (int i = 0; i < 2; i++) {
    const int animation = Word(at + 4 + 2 * (uint32_t)i) & 0x7FFF;
    look->animation[i] = i && !animation ? -1 : animation + kFirstAnimation;
  }
}

/* Someone in a scene, whose layouts are `wide` across. They count from the left and the top of the figure. */
static void ReadFigure(int figure, int wide, Look *look) {
  const uint32_t at = kFigures + (uint32_t)(figure - 1) * kFigureSize;
  memset(look, 0, sizeof(*look));
  for (int i = 0; i < kFigureSheetCount; i++) {
    const int sheet = RomPtr(at + 2 + (uint32_t)i)[0];
    if (sheet != kNoSheet) CopySheet(kFigureSheets, sheet, look->tiles + i * kSheetSize);
  }
  ReadColors(kFigurePalettes + (uint32_t)((Word(at + 8) & 0xFFF) + kFirstFigurePalette) * 32, look);
  look->animation[0] = Word(at) + kFirstFigureAnimation, look->animation[1] = -1;
  look->left = (wide - kPascalPictureWidth) / 2, look->top = 64 - kPascalPictureHeight;
}

/* The layout that is up at that time. An animation is a list of layouts and how long each stays; one without end stays
 * until something happens in the fight, and 0 leads back to the start. */
static uint32_t LayoutAt(int animation, uint32_t time) {
  const uint32_t first = kLayoutBank | (uint32_t)Word(kAnimations + 2 * (uint32_t)animation);
  uint32_t length = 0;
  int steps = 0;
  for (uint32_t at = first; steps < 256 && (at & 0xFFFF) <= 0xFFFC && Word(at); at += 4, steps++) {
    if (!Word(at + 2)) return kLayoutBank | (uint32_t)Word(at);
    length += (uint32_t)Word(at + 2);
  }
  uint32_t at = first;
  steps = 0;
  for (time = length ? time % length : 0;
       length && steps < 256 && (at & 0xFFFF) <= 0xFFFC && time >= (uint32_t)Word(at + 2); at += 4, steps++)
    time -= (uint32_t)Word(at + 2);
  return kLayoutBank | (uint32_t)Word(at);
}

static void DrawTile(const Look *look, int tile, int left, int top, bool flip_x, bool flip_y, Dots out) {
  if (tile < 0 || tile >= kTiles) return;
  const uint8_t *from = look->tiles + tile * kTileSize;
  for (int j = 0; j < 8; j++) {
    const int y = top + (flip_y ? 7 - j : j);
    for (int i = 0; i < 8 && y >= 0 && y < kPascalPictureHeight; i++) {
      const int x = left + (flip_x ? 7 - i : i), bit = 7 - i;
      const int color = (from[2 * j] >> bit & 1) | (from[2 * j + 1] >> bit & 1) << 1 |
          (from[2 * j + 16] >> bit & 1) << 2 | (from[2 * j + 17] >> bit & 1) << 3;
      if (color && x >= 0 && x < kPascalPictureWidth && !out[y][x]) out[y][x] = (uint8_t)color;
    }
  }
}

/* A grid of sprites, row by row. What is there already stays in front. */
static void DrawLayout(const Look *look, uint32_t at, Dots out) {
  enum { kLeftward = 1, kUpward = 2, kInOrder = 0x40, kLarge = 0x80 }; /* the first byte */
  enum { kFlipX = 0x4000, kFlipY = 0x8000 };                          /* a sprite */
  const uint8_t *head = RomPtr(at);
  const int size = head[0] & kLarge ? 32 : 16, columns = head[1] + 1, count = columns * (head[2] + 1);
  const int left = head[3] - (head[0] & kLeftward ? 256 : 0) - look->left;
  const int top = head[4] - (head[0] & kUpward ? 256 : 0) - look->top;
  at += 5;
  int sprite = 0;
  for (int i = 0, steps = 0; i < count; steps++) {
    if (steps && head[0] & kInOrder) sprite++;
    else {
      sprite = Word(at), at += 2;
      if (!(sprite & 0x1FF)) { /* so many places stay empty */
        if (!(sprite >> 9)) return;
        i += sprite >> 9;
        continue;
      }
    }
    const int x = left + i % columns * size, y = top + i / columns * size, tiles = size / 8;
    const bool flip_x = sprite & kFlipX, flip_y = sprite & kFlipY;
    for (int k = 0; k < tiles * tiles; k++) {
      const int across = k % tiles, down = k / tiles;
      DrawTile(look, (sprite & 0x1FF) - kFirstTile + down * kTilesAcross + across,
               x + 8 * (flip_x ? tiles - 1 - across : across), y + 8 * (flip_y ? tiles - 1 - down : down), flip_x,
               flip_y, out);
    }
    i++;
  }
}

static void DrawDemon(const Look *look, uint32_t time, Dots out) {
  memset(out, 0, sizeof(Dots));
  for (int i = 0; i < 2; i++)
    if (look->animation[i] >= 0) DrawLayout(look, LayoutAt(look->animation[i], time), out);
}

const uint32_t *PascalPicture_Demon(int demon, uint32_t time) {
  static uint32_t picture[kPascalPictureHeight * kPascalPictureWidth];
  static Look look;
  static int shown = -1;
  static uint32_t shown_time;
  if (demon < 0 || demon == PASCAL_DEMON_COUNT || demon >= 0x100 + PASCAL_BOSS_COUNT) return NULL;
  time -= time % kMixed;
  if (demon == shown && time == shown_time) return picture;
  if (demon != shown) ReadLook(demon, &look);
  shown = demon, shown_time = time;

  static Dots dots[kMixed];
  for (int i = 0; i < kMixed; i++) DrawDemon(&look, time + (uint32_t)i, dots[i]);
  for (int at = 0; at < kPascalPictureHeight * kPascalPictureWidth; at++) {
    const int x = at % kPascalPictureWidth, y = at / kPascalPictureWidth;
    uint32_t red = 0, green = 0, blue = 0, count = 0;
    for (int i = 0; i < kMixed; i++) {
      const int color = dots[i][y][x];
      if (!color) continue;
      red += look.color[color] >> 16, green += look.color[color] >> 8 & 0xFF, blue += look.color[color] & 0xFF;
      count++;
    }
    picture[at] = !count ? 0 : count * 255 / kMixed << 24 | red / count << 16 | green / count << 8 | blue / count;
  }
  return picture;
}

const uint32_t *PascalPicture_Person(int person) {
  /* The game shows the hero nowhere. His picture is a young man of the town who appears in one scene. The friend on the
   * side of Chaos is in the table of the demons, because he is fought. */
  enum { kFlagMemory = 0x07C0, kReturned = 0x54, kFused = 0x49 }; /* the heroine after the war; he and a demon */
  enum { kHero = 0x37, kHeroine = 0x4C, kHeroineLater = 0xA9, kLawFriend = 0x2E, kChaosFriend = 0x135,
         kChaosHero = 0x11C };
  static uint32_t picture[kPascalPictureHeight * kPascalPictureWidth];
  static int shown = -1;
  const bool later = g_ram[kFlagMemory + (kReturned >> 3)] >> (kReturned & 7) & 1;
  const bool fused = g_ram[kFlagMemory + (kFused >> 3)] >> (kFused & 7) & 1;
  int which, wide = 32;
  switch (person) {
    case 0: which = kHero; break;
    case 1: which = later ? kHeroineLater : kHeroine, wide = later ? 32 : 16; break;
    case 2: which = kLawFriend; break;
    case 3: which = fused ? kChaosHero : kChaosFriend; break;
    default: return NULL;
  }
  if (which == shown) return picture;
  static Look look;
  static Dots dots;
  if (which < 0x100) ReadFigure(which, wide, &look);
  else ReadLook(which, &look);
  DrawDemon(&look, 0, dots);
  for (int y = 0; y < kPascalPictureHeight; y++)
    for (int x = 0; x < kPascalPictureWidth; x++)
      picture[y * kPascalPictureWidth + x] = dots[y][x] ? 0xFF000000 | look.color[dots[y][x]] : 0;
  shown = which;
  return picture;
}
