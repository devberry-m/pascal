#include <stdlib.h>
#include "remaster/options.h"

/* The pictures on the cards of the presets: a hall and the screens around it, in a few shapes. Nothing in them comes
 * from the game. */

enum { kW = kPascalCardWidth, kH = kPascalCardHeight };
static const uint32_t kStone = 0xFF394239, kEdge = 0xFF637B73, kLine = 0xFFE7E7E7, kShade = 0xFF636363,
    kGold = 0xFFFFD642, kGood = 0xFF7BE75A, kBlue = 0xFF5282E6, kDim = 0xFF84B5C6, kRed = 0xFFD60000,
    kNavy = 0xFF000031, kPanel = 0xFF101839, kPanelEdge = 0xFF184A6B, kBlack = 0xFF000000;

/* A rectangle by its first and last pixels, and one with a line around it. */
static void Rect(PascalPaint *p, int x0, int y0, int x1, int y1, uint32_t color) {
  PascalPaint_Fill(p, (float)x0, (float)y0, (float)(x1 - x0 + 1), (float)(y1 - y0 + 1), color);
}

static void Framed(PascalPaint *p, int x0, int y0, int x1, int y1, uint32_t fill, uint32_t line) {
  Rect(p, x0, y0, x1, y1, line);
  Rect(p, x0 + 1, y0 + 1, x1 - 1, y1 - 1, fill);
}

static void Box(PascalPaint *p, int x0, int y0, int x1, int y1, uint32_t fill, uint32_t line) {
  Rect(p, x0 - 1, y0 - 1, x1 + 1, y1 + 1, kBlack);
  Framed(p, x0, y0, x1, y1, fill, line);
}

/* A line of writing seen from afar: the lengths of its words, up to a 0. */
static void Words(PascalPaint *p, int x, int y, const int *lengths, uint32_t color) {
  for (; *lengths; x += *lengths++ + 2) Rect(p, x, y, x + *lengths - 1, y + 1, color);
}
#define WORDS(x, y, color, ...) Words(p, x, y, (const int[]){__VA_ARGS__, 0}, color)

/* A hall with a door at its end. */
static void Hall(PascalPaint *p, int left, int top, int w, int h) {
  enum { kDepth = 4 };
  static const float kFar[kDepth + 1] = {0, .22f, .42f, .58f, .70f};
  static const uint32_t kColors[kDepth][4] = { /* left wall, right wall, floor, ceiling */
    {0xFF565048, 0xFF423E3A, 0xFF601A14, 0xFF262222}, {0xFF4A443E, 0xFF363230, 0xFF521410, 0xFF201D1D},
    {0xFF3C3834, 0xFF2C2928, 0xFF42100D, 0xFF1B1818}, {0xFF2E2B29, 0xFF22201F, 0xFF320C0A, 0xFF161414}};
  float x0 = (float)left, y0 = (float)top, x1 = (float)(left + w), y1 = (float)(top + h);
  Rect(p, left, top, left + w - 1, top + h - 1, kBlack);
  for (int i = 0; i < kDepth; i++) {
    const float t = kFar[i + 1], nx0 = (float)left + (float)w / 2 * t, nx1 = (float)(left + w) - (float)w / 2 * t;
    const float ny0 = (float)top + (float)h * .42f * t, ny1 = (float)(top + h) - (float)h * .36f * t;
    const PascalPoint sides[4][4] = {{{x0, y0}, {nx0, ny0}, {nx0, ny1}, {x0, y1}},
                                     {{x1, y0}, {nx1, ny0}, {nx1, ny1}, {x1, y1}},
                                     {{x0, y1}, {nx0, ny1}, {nx1, ny1}, {x1, y1}},
                                     {{x0, y0}, {nx0, ny0}, {nx1, ny0}, {x1, y0}}};
    for (int k = 0; k < 4; k++) PascalPaint_Shape(p, sides[k], 4, kColors[i][k]);
    x0 = nx0, y0 = ny0, x1 = nx1, y1 = ny1;
  }
  Framed(p, (int)x0, (int)y0, (int)x1 - 1, (int)y1 - 1, 0xFF1E1C1E, 0xFF782216);
  const int middle = (int)((x0 + x1) / 2);
  Framed(p, middle - 6, (int)y0 + 4, middle + 6, (int)y1 - 1, 0xFF0C0A0E, 0xFF967E46);
  Rect(p, middle + 3, (int)((y0 + y1) / 2) + 2, middle + 3, (int)((y0 + y1) / 2) + 2, kGold);
}

static void Original(PascalPaint *p) {
  enum { kLeft = 25 };
  static const int kNames[] = {18, 14, 22, 12};
  Rect(p, 0, 0, kW - 1, kH - 1, kBlack);
  Framed(p, kLeft, 0, kLeft + 145, kH - 1, kStone, kEdge);
  Rect(p, kLeft + 9, 4, kLeft + 136, 57, kBlack);
  Hall(p, kLeft + 10, 5, 126, 52);
  Rect(p, kLeft + 13, 8, kLeft + 41, 28, 0xFF182864);
  WORDS(kLeft + 16, 12, kLine, 9, 8);
  WORDS(kLeft + 16, 20, kLine, 7, 10);
  Box(p, kLeft + 6, 64, kLeft + 139, kH - 6, kBlack, kLine);
  WORDS(kLeft + 12, 69, kLine, 4);
  WORDS(kLeft + 24, 69, kLine, 16);
  WORDS(kLeft + 66, 69, kLine, 26);
  WORDS(kLeft + 108, 69, kLine, 22);
  for (int i = 0; i < 4; i++) {
    const int y = 76 + i * 7;
    WORDS(kLeft + 12, y, kDim, 3);
    WORDS(kLeft + 24, y, kLine, kNames[i]);
    WORDS(kLeft + 66, y, kLine, 11, 11);
    WORDS(kLeft + 108, y, kShade, 2, 2, 2, 2, 2);
  }
}

/* The moon, a quest and the party as the game shows them, in as many dots as fit here. */
static void Moon(PascalPaint *p, int x, int y) {
  static const int kHalf[] = {4, 4, 3, 3, 1}, kDark[] = {5, 5, 4, 4, 1}; /* from the middle on */
  for (int row = -4; row <= 4; row++) {
    const int half = kHalf[abs(row)], dark = kDark[abs(row)];
    Rect(p, x - half, y + row, x + half, y + row, 0xFFF3E7B8);
    Rect(p, x - half, y + row, x - half + dark - 1, y + row, 0xFF464E72);
  }
}

static void Quest(PascalPaint *p, int x, int y) {
  for (int row = -2; row <= 2; row++) Rect(p, x - 2 + abs(row), y + row, x + 2 - abs(row), y + row, kGold);
}

static void Party(PascalPaint *p, int x, int y) {
  for (int row = 0; row < 6; row++) Rect(p, x - row / 2, y + row, x + row / 2, y + row, kLine);
}

static void Wide(PascalPaint *p, bool experimental) {
  static const int kWay[][2] = {{156, 34}, {156, 24}, {166, 24}, {166, 12}, {182, 12}, {182, 28}, {174, 28}};
  enum { kTurns = sizeof(kWay) / sizeof(*kWay) };
  static const int kNames[] = {15, 12, 18, 10}, kMagic[] = {27, 20, 27, 24};
  Rect(p, 0, 0, kW - 1, kH - 1, kStone);
  Hall(p, 0, 0, kW, 76);
  Rect(p, 0, 76, kW - 1, 76, kEdge);
  Box(p, 4, 4, 48, 19, kPanel, kPanelEdge);
  Moon(p, 11, 11);
  WORDS(19, 8, kGold, 14, 9);
  WORDS(19, 13, kLine, 7, 11);
  Box(p, 148, 4, 191, 41, kPanel, kPanelEdge);
  for (int pass = 0; pass < 1 + experimental; pass++)
    for (int i = 0; i + 1 < kTurns; i++) {
      const int *a = kWay[i], *b = kWay[i + 1];
      const int dx = (b[0] > a[0]) - (b[0] < a[0]), dy = (b[1] > a[1]) - (b[1] < a[1]);
      const int length = dx ? (b[0] - a[0]) * dx : (b[1] - a[1]) * dy;
      for (int k = 0; k <= length; k += pass ? 3 : 1) {
        const int x = a[0] + dx * k, y = a[1] + dy * k, wide = pass ? 0 : 2;
        Rect(p, x - wide, y - wide, x + wide, y + wide, pass ? kGold : 0xFF3E68AA);
      }
    }
  if (experimental) {
    Rect(p, 171, 25, 177, 31, kPanel);
    Quest(p, 174, 28);
    Box(p, 4, 24, 60, 33, kPanel, kPanelEdge);
    Quest(p, 8, 28);
    WORDS(13, 28, kLine, 10, 14, 16);
    Box(p, 4, 38, 48, 68, kPanel, kPanelEdge);
    WORDS(8, 42, kLine, 20);
    Rect(p, 8, 46, 43, 47, 0xFFD24637);
    for (int i = 0; i < 3; i++) {
      static const uint32_t kTakes[] = {0xFFFF5A42, 0xFF7BE75A, 0xFF5AADFF};
      WORDS(8, 51 + 5 * i, kTakes[i], 8);
      WORDS(19, 51 + 5 * i, kLine, 17 - 4 * i);
    }
  }
  Party(p, 156, 32);
  for (int i = 0; i < 6; i++) {
    const int x = 3 + i * 32;
    Framed(p, x, 80, x + 30, kH - 4, kBlack, kEdge);
    if (i >= 4) continue;
    WORDS(x + 3, 84, kLine, kNames[i]);
    Rect(p, x + 3, 92, x + 27, 93, kGood);
    Rect(p, x + 3, 99, x + kMagic[i], 100, kBlue);
  }
}

static void Custom(PascalPaint *p) {
  static const struct { int name[2], steps, at; bool off; } kRows[] = {
    {{22, 14}, 2, 1, false}, {{18}, 2, 0, true}, {{26, 10}, 3, 2, false}, {{16, 20}, 4, 1, false}, {{30}, 2, 1, false},
    {{14, 18}, 2, 0, true}};
  Rect(p, 0, 0, kW - 1, kH - 1, kStone);
  for (int i = 0; i < 5; i++) {
    const int x = 5 + i * 38;
    Framed(p, x, 5, x + 33, 15, i == 2 ? kRed : kNavy, kLine);
    WORDS(x + 7, 9, kLine, 20);
  }
  Box(p, 5, 21, 190, 104, kBlack, kEdge);
  for (int i = 0; i < 6; i++) {
    const int y = 27 + i * 13;
    if (i == 3) Framed(p, 8, y - 4, 187, y + 7, 0xFF1884CE, 0xFF00428C);
    Words(p, 14, y, (const int[]){kRows[i].name[0], kRows[i].name[1], 0}, kLine);
    for (int k = 0; k < kRows[i].steps; k++) {
      const int x = 182 - (kRows[i].steps - k) * 14;
      Framed(p, x, y - 2, x + 11, y + 4, k != kRows[i].at ? 0xFF282C2E : kRows[i].off ? kDim : kGood, kBlack);
    }
  }
}

const uint32_t *PascalUi_CardPicture(PascalPreset preset) {
  static uint32_t pixels[kPascalPresetCount][kW * kH];
  static bool drawn;
  if (!drawn) {
    drawn = true;
    for (int i = 0; i < kPascalPresetCount; i++) {
      PascalPaint p = {pixels[i], kW, kH, 1, kW, kH, 1, true};
      for (int k = 0; k < kW * kH; k++) pixels[i][k] = kBlack;
      if (i == kPascalPreset_Original) Original(&p);
      else if (i == kPascalPreset_Custom) Custom(&p);
      else Wide(&p, i == kPascalPreset_Experimental);
    }
  }
  return pixels[preset];
}
