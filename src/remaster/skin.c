#include <math.h>

#include "config/runtime_config.h"
#include "remaster/ui.h"

/* The look of the remaster layout, put together from what the game's own menus are made of: the stone
 * frame, black windows with a white and a grey line, navy buttons that turn red, the glowing bar and the
 * meters in small blocks. */

static uint32_t Pick(uint32_t usual, uint32_t contrast) {
  return g_pascal_config.high_contrast && contrast ? contrast : usual;
}
uint32_t PascalTheme_Edge(void) { return Pick(0xFF636363, 0xFFFFFFFF); }
uint32_t PascalTheme_Text(void) { return Pick(0xFFE7E7E7, 0xFFFFFFFF); }
uint32_t PascalTheme_Dim(void) { return Pick(0xFF84B5C6, 0xFFFFFFFF); }
uint32_t PascalTheme_Gold(void) { return Pick(0xFFFFD642, 0); }
uint32_t PascalTheme_Good(void) { return Pick(0xFF7BE75A, 0); }
uint32_t PascalTheme_Bad(void) { return Pick(0xFFFF5A42, 0); }
uint32_t PascalTheme_Law(void) { return Pick(0xFF5AADFF, 0); }
uint32_t PascalTheme_Neutral(void) { return Pick(0xFFD6D6C6, 0); }
uint32_t PascalTheme_Chaos(void) { return Pick(0xFFFF6352, 0); }

uint32_t PascalTheme_RowInk(bool chosen, uint32_t color) {
  return chosen && color != PascalTheme_Gold() ? 0xFFFFFFFF : color;
}

uint32_t PascalTheme_Alignment(PascalAlignment alignment) {
  return alignment == kPascalAlignment_Law ? PascalTheme_Law() : alignment == kPascalAlignment_Chaos
      ? PascalTheme_Chaos() : PascalTheme_Neutral();
}

/* ---- The game's own parts, in its own colours ---- */

static const uint32_t kStone = 0xFF394239, kStoneLight = 0xFF637B73, kBlack = 0xFF000000, kLine = 0xFFE7E7E7,
                      kLineShade = 0xFF636363, kNavy = 0xFF000031, kRed = 0xFFD60000, kGlass = 0xC8101839,
                      kGlassEdge = 0xFF184A6B, kGlassLight = 0xFF3984AD;

static uint32_t Shade(uint32_t color, uint32_t toward, float t) {
  uint32_t out = 0xFF000000u;
  for (int shift = 0; shift < 24; shift += 8) {
    const float from = (float)(color >> shift & 255), to = (float)(toward >> shift & 255);
    out |= (uint32_t)(from + (to - from) * t + 0.5f) << shift;
  }
  return out;
}

/* A frame `dots` thick just inside the box; the right and the lower side may have a colour of their own. */
static void Frame(PascalPaint *p, float x, float y, float w, float h, float dots, uint32_t color, uint32_t far) {
  const float d = PascalPaint_Dot(p, dots);
  PascalPaint_Fill(p, x, y, w, d, color);
  PascalPaint_Fill(p, x, y + d, d, h - d, color);
  PascalPaint_Fill(p, x + w - d, y + d, d, h - d, far);
  PascalPaint_Fill(p, x + d, y + h - d, w - 2 * d, d, far);
}

static void Window(PascalPaint *p, float x, float y, float w, float h, uint32_t line) {
  const float d = PascalPaint_Dot(p, 1);
  Frame(p, x - d, y - d, w + 2 * d, h + 2 * d, 1, kBlack, kBlack);
  Frame(p, x, y, w, h, 1, line, line);
  Frame(p, x + d, y + d, w - 2 * d, h - 2 * d, 1, kLineShade, kLineShade);
  PascalPaint_Fill(p, x + 2 * d, y + 2 * d, w - 4 * d, h - 4 * d, kBlack);
}

/* Let into the stone: dark at the upper left, light at the lower right. */
static void Inset(PascalPaint *p, float x, float y, float w, float h) {
  const float d = PascalPaint_Dot(p, 1);
  Frame(p, x - d, y - d, w + 2 * d, h + 2 * d, 1, kBlack, kBlack);
  Frame(p, x, y, w, h, 1, kStone, kStoneLight);
  PascalPaint_Fill(p, x + d, y + d, w - 2 * d, h - 2 * d, kBlack);
}

static void Glass(PascalPaint *p, float x, float y, float w, float h) {
  const float d = PascalPaint_Dot(p, 1);
  PascalPaint_Fill(p, x, y, w, h, g_pascal_config.high_contrast ? kBlack : kGlass);
  Frame(p, x, y, w, h, 1, kGlassEdge, kGlassLight);
  Frame(p, x + d, y + d, w - 2 * d, h - 2 * d, 1, 0, kGlassEdge);
}

/* A bar with a white line above and below that bends in at the ends. */
static void Button(PascalPaint *p, float x, float y, float w, float h, bool chosen) {
  const float d = PascalPaint_Dot(p, 1);
  PascalPaint_Fill(p, x, y, w, h, kNavy);
  if (chosen) PascalPaint_Fill(p, x, y + 3 * d, w, h - 6 * d, kRed);
  for (int lower = 0; lower < 2; lower++) {
    const float line = lower ? y + h - 2 * d : y + d, end = lower ? line - d : line + d;
    PascalPaint_Fill(p, x + 2 * d, line, w - 4 * d, d, kLine);
    PascalPaint_Fill(p, x + d, end, d, d, kLine);
    PascalPaint_Fill(p, x + w - 2 * d, end, d, d, kLine);
  }
}

void PascalUi_Box(PascalPaint *p, PascalBox kind, float x, float y, float w, float h, uint32_t edge) {
  const bool marked = edge && edge != PascalTheme_Edge();
  switch (kind) {
    case kPascalBox_Glass: Glass(p, x, y, w, h); break;
    case kPascalBox_Button: Button(p, x, y, w, h, false); break;
    case kPascalBox_Chosen: Button(p, x, y, w, h, true); break;
    case kPascalBox_Inset:
      Inset(p, x, y, w, h);
      if (marked) Frame(p, x, y, w, h, 1, edge, edge);
      break;
    case kPascalBox_Tag: {
      const float d = PascalPaint_Dot(p, 1);
      PascalPaint_Fill(p, x, y, w, h, kBlack);
      if (edge) Frame(p, x, y, w, h, 1, marked ? edge : kGlassEdge, marked ? edge : kGlassLight);
      else PascalPaint_Fill(p, x + d, y + d, w - 2 * d, h - 2 * d, kBlack);
      break;
    }
    default: Window(p, x, y, w, h, marked ? edge : kLine); break;
  }
}

/* The bar under the cursor. The game's is eight dots high and glows toward the middle. */
void PascalUi_Cursor(PascalPaint *p, float x, float y, float w, float h) {
  static const uint32_t kGlow[] = {0xFF001863, 0xFF00428C, 0xFF005AA5, 0xFF1073BD, 0xFF1884CE, 0xFF2194DE};
  enum { kSteps = sizeof(kGlow) / sizeof(*kGlow), kRound = 3 };
  const float d = PascalPaint_Dot(p, 1);
  for (int i = 0; i < kSteps; i++) {
    /* Rounded at the ends, where the glow stops sooner than above and below. */
    const float in = (float)i * d, side = fminf((float)i, kRound) * d, tall = h - 2 * in;
    if (tall <= 2 * d) break;
    PascalPaint_Fill(p, x + side + d, y + in, w - 2 * side - 2 * d, tall, kGlow[i]);
    PascalPaint_Fill(p, x + side, y + in + d, w - 2 * side, tall - 2 * d, kGlow[i]);
  }
}

/* One block of a meter: lit from the upper left. */
static void Block(PascalPaint *p, float x, float y, float w, float h, uint32_t deep, uint32_t light) {
  const float d = PascalPaint_Dot(p, 1);
  PascalPaint_Fill(p, x, y, w, h, Shade(deep, kBlack, 0.45f));
  PascalPaint_Fill(p, x, y, w - d, h - d, Shade(deep, light, 0.25f));
  PascalPaint_Fill(p, x, y, w, d, light);
  PascalPaint_Fill(p, x, y, d, h - d, light);
}

/* The blocks need some height to look like that; a thin meter grows both ways. */
static void Grow(const PascalPaint *p, float *y, float *h) {
  const float least = PascalPaint_Dot(p, 4);
  if (*h < least) *y -= (least - *h) / 2, *h = least;
}

/* How wide a block is with the gap after it, so that a whole number of them fills the meter. */
static float Blocks(const PascalPaint *p, float w, int *count) {
  const float d = PascalPaint_Dot(p, 1), pitch = w < 120 ? 3 * d : 4 * d;
  *count = (int)((w + d) / pitch);
  if (*count < 1) *count = 1;
  return pitch;
}

void PascalUi_Gauge(PascalPaint *p, float x, float y, float w, float h, float part, uint32_t from, uint32_t to) {
  part = part < 0 ? 0 : part > 1 ? 1 : part;
  static const uint32_t kEmpty = 0xFF101831, kEmptyLight = 0xFF394A73;
  int count;
  Grow(p, &y, &h);
  const float pitch = Blocks(p, w, &count), block = pitch - PascalPaint_Dot(p, 1);
  int lit = (int)lroundf(part * (float)count);
  if (part > 0 && !lit) lit = 1;
  if (part < 1 && lit == count) lit = count - 1;
  for (int i = 0; i < count; i++) Block(p, x + (float)i * pitch, y, block, h, i < lit ? from : kEmpty, i < lit ? to
                                        : kEmptyLight);
}

/* Law on the left, chaos on the right; `neutral` and `chaos` are where the sides begin. */
void PascalUi_AlignmentScale(PascalPaint *p, float x, float y, float w, float h, float neutral, float chaos) {
  int count;
  Grow(p, &y, &h);
  const float pitch = Blocks(p, w, &count), block = pitch - PascalPaint_Dot(p, 1);
  for (int i = 0; i < count; i++) {
    const float at = (float)i * pitch, middle = at + block / 2;
    const float inward = middle < neutral ? middle / neutral : middle < chaos ? 0 : (w - middle) / (w - chaos);
    const uint32_t color = Shade(middle < neutral ? 0xFF2173DE : middle < chaos ? 0xFF8C8C84 : 0xFFD62118, kBlack,
                                 0.6f * inward);
    Block(p, x + at, y, block, h, Shade(color, kBlack, 0.35f), color);
  }
}

/* ---- What a page stands on ---- */

void PascalUi_Ground(PascalPaint *p, float x, float y, float w, float h) {
  PascalPaint_Ground(p, x, y, w, h, g_pascal_config.high_contrast ? kBlack : kStone);
}

void PascalUi_Header(PascalPaint *p, float h) {
  const float d = PascalPaint_Dot(p, 1);
  PascalPaint_Fill(p, 0, 0, p->width, h - 2 * d, kBlack);
  PascalPaint_Fill(p, 0, h - 2 * d, p->width, d, kStoneLight);
  PascalPaint_Fill(p, 0, h - d, p->width, d, kStone);
  PascalPaint_Fill(p, 0, h, p->width, d, kBlack);
}

/* Where the game's picture ends and the page below it begins. */
void PascalUi_Sill(PascalPaint *p, float x, float y, float w, float h) {
  const float d = PascalPaint_Dot(p, 1);
  const bool flat = w > h;
  PascalPaint_Fill(p, x, y, flat ? w : d, flat ? d : h, kStoneLight);
  PascalPaint_Fill(p, flat ? x : x + d, flat ? y + d : y, flat ? w : 2 * d, flat ? 2 * d : h, kStone);
  PascalPaint_Fill(p, flat ? x : x + 3 * d, flat ? y + 3 * d : y, flat ? w : d, flat ? d : h, kBlack);
}
