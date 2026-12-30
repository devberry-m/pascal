#include "remaster/lower.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/battle.h"
#include "patches/auto_walk.h"
#include "remaster/book.h"
#include "remaster/map.h"
#include "remaster/remaster.h"
#include "ui/second_window.h"
#include "ui/settings_menu.h"
#include "ui/sounds.h"

/* In units. A handheld is held closer than a monitor stands, but its lower screen is small: letters are half as large
 * again as on the upper one. There is always room for this much. */
enum { kWidth = 827, kHeight = 720, kPad = 14, kGap = 10, kSide = 236, kBar = 58, kMostAreas = 64 };

typedef enum Mode { kMode_Title, kMode_Walk, kMode_Battle, kMode_Menu, kMode_List } Mode;
typedef enum Own { kOwn_Heal, kOwn_Database, kOwn_Maps, kOwn_Settings } Own;

/* What the picture was drawn from, as far as a change has to show at once. */
typedef struct Key {
  int mode, page[8], state[6];
  PascalRuntimeConfig config;
} Key;

static struct {
  PascalFrame frame;
  PascalPage page;
  PascalTextLayer layers[3];
  bool there, idle, stale; /* there: a frame to draw from */
  Mode mode;
  int waited, age;
  Key key;
  uint32_t *pixels;
  int width, height;
  unsigned drawn;
  float units_x, units_y; /* the frame is replaced before the picture is */
  PascalTapArea area[kMostAreas];
  int areas;
  PascalMapView map; /* w is 0 where none is shown */
} s_low;

bool PascalLower_IsOn(void) {
  return g_pascal_config.second_screen && PascalConfig_IsWide() && PascalRemaster_FillsWindow() &&
         PascalSecond_IsThere();
}

void PascalLower_Forget(void) {
  s_low.there = s_low.idle = false;
  s_low.waited = s_low.age = 0;
  s_low.areas = 0;
  s_low.map.w = 0;
  s_low.stale = true;
}

/* ---- When to draw ---- */

static Mode ModeOf(PascalFrame *f, bool ready) {
  PascalBattle battle;
  float w, h;
  if (!ready) return kMode_Title;
  if (PascalUi_OpenList(f, &w, &h)) return kMode_List;
  if (f->page->buttons) return kMode_Menu;
  return PascalBattle_Read(&battle) ? kMode_Battle : kMode_Walk;
}

void PascalLower_Update(const PascalFrame *f, bool ready, bool idle) {
  enum { kSettle = 8, kOften = 10 };
  const PascalPage *page = f->page;
  if (!PascalLower_IsOn()) {
    PascalLower_Forget();
    return;
  }
  if (!PascalLayers_IsSpeculativePresent()) PascalTap_See(page);
  s_low.idle = idle;
  /* Between two pages, and while the game takes a list away, the last picture stays. */
  if (s_low.there && (page->screen == kPascalScreen_None || page->coming == kPascalComing_Rest)) return;
  PascalFrame next = *f;
  const Mode mode = ModeOf(&next, ready);
  /* A menu often goes only to make room for the next one. */
  if (s_low.there && mode < s_low.mode && ++s_low.waited < kSettle) return;
  s_low.frame = next;
  PascalPage_Copy(&s_low.page, s_low.layers, page); /* only finds its way out of what PascalPage_Read gave */
  s_low.frame.page = &s_low.page;
  s_low.waited = 0, s_low.mode = mode, s_low.there = true;
  static Key key;
  key = (Key){.mode = (int)mode,
              .page = {page->lines, page->buttons, page->chosen, page->cursor_line, page->cursor_first,
                       page->cursor_last, (int)page->coming,
                       page->waiting | page->more_above << 1 | page->more_below << 2},
              .state = {f->state.x, f->state.y, f->state.facing, f->state.outdoors, f->state.moon,
                        f->state.alignment_value},
              .config = g_pascal_config};
  if (++s_low.age < kOften && !memcmp(&key, &s_low.key, sizeof(key))) return;
  s_low.key = key, s_low.age = 0, s_low.stale = true;
}

/* ---- Parts ---- */

static void Add(float x, float y, float w, float h, PascalTapKind kind, int index) {
  if (s_low.areas < kMostAreas)
    s_low.area[s_low.areas++] = (PascalTapArea){x, y, w, h, {kind, index, -1, -1}, true};
}

static void Knob(PascalPaint *p, float x, float w, const char *name, PascalTapKind kind, int index) {
  const float h = kBar - 4, y = p->height - kPad - h;
  PascalUi_Box(p, kPascalBox_Button, x, y, w, h, PascalTheme_Edge());
  PascalPaint_TextFit(p, kPascalFace_Strong, 28, x + w / 2, y + 10, w - 16, kPascalAlign_Center, PascalTheme_Text(),
                      name);
  Add(x, y, w, h, kind, index);
}

/* What has a key or a button of its own otherwise. */
static void Bar(PascalPaint *p) {
  const struct { bool offered; const char *name; PascalTapKind kind; int index; } keys[] = {
    {true, "Menu", kPascalTap_Press, kPascalPress_A},
    {g_pascal_config.quick_heal, "Heal", kPascalTap_Own, kOwn_Heal},
    {true, "Database", kPascalTap_Own, kOwn_Database},
    {g_pascal_config.area_map, "Maps", kPascalTap_Own, kOwn_Maps},
    {true, "Settings", kPascalTap_Own, kOwn_Settings}};
  enum { kKeys = sizeof(keys) / sizeof(*keys) };
  int count = 0;
  for (int i = 0; i < kKeys; i++) count += keys[i].offered;
  const float w = (p->width - 2 * kPad - (float)(count - 1) * kGap) / (float)count;
  for (int i = 0, k = 0; i < kKeys; i++)
    if (keys[i].offered) Knob(p, kPad + (float)k++ * (w + kGap), w, keys[i].name, keys[i].kind, keys[i].index);
}

/* All of what is known of the floor if it fits, or else what lies around the party. */
static void Fit(PascalMapView *v) {
  enum { kLeast = 26, kMost = 58, kNear = 40 };
  int left, top, right, bottom;
  v->cell = kNear, v->center_x = (float)v->here_x + 0.5f, v->center_y = (float)v->here_y + 0.5f;
  if (!PascalMap_KnownBounds(v->area, &left, &top, &right, &bottom)) return;
  const float cell = fminf(fminf(v->w / (float)(right - left + 3), v->h / (float)(bottom - top + 3)), kMost);
  if (cell < kLeast) return;
  v->cell = cell, v->center_x = (float)(left + right + 1) / 2, v->center_y = (float)(top + bottom + 1) / 2;
}

/* The map in a box. The column at its right has the key, unless something else goes there. */
static void Map(PascalFrame *f, float x, float y, float w, float h, bool key) {
  PascalPaint *p = &f->paint;
  int hx, hy;
  const bool city = f->state.outdoors, inside = PascalPlaces_Here(&hx, &hy);
  PascalMapView view = {.x = x + 10, .y = y + 10, .w = w - 20 - (key && !city ? kSide : 0), .h = h - 20};
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  if (!g_pascal_config.area_map || (!city && (!inside || !PascalPlaces_Visited(hx, hy)))) {
    PascalPaint_Text(p, kPascalFace_Text, 28, x + w / 2, y + h / 2 - 16, kPascalAlign_Center, PascalTheme_Dim(),
                     g_pascal_config.area_map ? "No map for this area" : "The map is turned off");
    return;
  }
  if (city) {
    PascalCity_Here(&view.here_x, &view.here_y);
    PascalMap_DrawCity(p, &view);
  } else {
    view.area = PascalPlaces_Area(hx, hy), view.here_x = hx, view.here_y = hy, view.facing = f->state.facing;
    Fit(&view);
    PascalMap_DrawFloor(p, &view);
    if (key) {
      const float at = x + w - kSide;
      PascalUi_Sill(p, at, y + 10, 2, h - 20);
      PascalMap_DrawLegend(p, view.area, at + 14, y + 16, y + h - 40);
    }
  }
  s_low.map = view;
}

/* The game's buttons in the order it has them, one below the other, so that the control pad goes the way it looks. */
static void Buttons(PascalFrame *f, float x, float top, float bottom) {
  enum { kTallest = 92 };
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const float tall = fminf((bottom - top + kGap) / (float)page->buttons - kGap, kTallest);
  float y = bottom - (float)page->buttons * (tall + kGap) + kGap;
  for (int i = 0; i < page->buttons; i++, y += tall + kGap) {
    const int effect = PascalUi_ButtonEffect(page, i);
    PascalUi_Box(p, i == page->chosen ? kPascalBox_Chosen : kPascalBox_Button, x, y, kSide, tall, PascalTheme_Edge());
    PascalUi_Piece(p, &page->button[i], kPascalFace_Strong, 38, x + kSide / 2, y + tall / 2 - (effect ? 34 : 22),
                   kSide - 30, kPascalAlign_Center, PascalTheme_Text());
    Add(x, y, kSide, tall, kPascalTap_Button, i);
    if (!effect) continue;
    char text[48];
    PascalUi_ChangeText(effect, true, text, sizeof(text));
    PascalPaint_Text(p, kPascalFace_Strong, 22, x + kSide / 2, y + tall / 2 + 8, kPascalAlign_Center,
                     PascalUi_ChangeColor(effect), text);
  }
}

/* ---- Pages. Each returns the height it needs; what is too tall is drawn again, smaller. ---- */

static float MenuPage(PascalFrame *f) {
  PascalPaint *p = &f->paint;
  const bool menu = f->page->buttons > 0;
  const float bottom = p->height - kPad - (menu || s_low.mode == kMode_Walk ? kBar + 6 : 0), w = p->width - 2 * kPad;
  const float left = w - kSide - kGap;
  const float foes = PascalUi_FoesPage(f, kPad, kPad, left, false, true);
  float used = kPad + foes, top = kPad;
  if (foes > 0) {
    used += kGap;
    used += PascalUi_CommandBox(f, kPad, used, left, true);
  } else {
    top += PascalUi_PlaceBand(f, kPad, kPad, w) + kGap;
    Map(f, kPad, top, menu ? left : w, bottom - top, !menu);
  }
  if (menu) Buttons(f, kPad + left + kGap, top, bottom);
  if (menu) Knob(p, kPad, 180, "Back", kPascalTap_Press, kPascalPress_B);
  else if (s_low.mode == kMode_Walk) Bar(p);
  return foes > 0 ? used + p->height - bottom : p->height;
}

/* What is told above the list. It gets smaller where there is little room, for the list has to stay where it is while
 * the cursor moves on it. Returns whether there was anything. */
static bool Above(PascalFrame *f, float room) {
  enum { kTries = 4 };
  PascalPaint *p = &f->paint;
  const PascalPaint whole = *p;
  bool any = false;
  for (int i = 0; i < kTries; i++) {
    const float shrunk = p->scale / whole.scale, w = p->width - 2 * kPad, half = (w - kGap) / 2;
    const bool foes = PascalUi_FoesPage(f, kPad, kPad, half, true, false) > 0;
    const float x = foes ? kPad + half + kGap : kPad, each = foes ? half : w;
    const float left = PascalUi_FoesPage(f, kPad, kPad, half, true, false),
        right = PascalUi_OpenListDetails(f, 0, 0, each, false), needed = fmaxf(left, right) + kPad;
    any = foes || right > 0;
    if (any && needed > room / shrunk + 1) {
      p->scale *= room / shrunk / needed;
      p->width = (float)p->pixel_width / p->scale, p->height = (float)p->pixel_height / p->scale;
      continue;
    }
    PascalUi_FoesPage(f, kPad, kPad, half, true, true);
    PascalUi_OpenListDetails(f, x, foes ? kPad : room / shrunk - right, each, true);
    break;
  }
  p->scale = whole.scale, p->width = whole.width, p->height = whole.height;
  return any;
}

static float ListPage(PascalFrame *f, bool last_try) {
  enum { kLeastAbove = 200, kLeastMap = 240 };
  PascalPaint *p = &f->paint;
  float list_w, list_h;
  if (!PascalUi_OpenList(f, &list_w, &list_h)) return p->height;
  const float w = p->width - 2 * kPad, bottom = p->height - kPad - kBar - 6, room = bottom - list_h - kGap;
  if (!last_try && (room < kLeastAbove - 1 || list_w > w + 1))
    return fmaxf(p->height + kLeastAbove - room, w > 1 ? p->height * list_w / w : p->height * 2);
  s_low.areas = PascalUi_DrawOpenList(f, kPad + (w - list_w) / 2, bottom, s_low.area, kMostAreas - 1);
  Knob(p, kPad, 180, "Back", kPascalTap_Press, kPascalPress_B);
  if (room > 0 && Above(f, room)) return p->height;
  const float top = kPad + PascalUi_PlaceBand(f, kPad, kPad, w) + kGap;
  if (room - top >= kLeastMap) Map(f, kPad, top, w, room - top, true);
  s_low.map.w = 0; /* the list is what is asked for */
  return p->height;
}

static float TitlePage(PascalFrame *f) {
  PascalPaint *p = &f->paint;
  PascalPaint_Text(p, kPascalFace_Strong, 60, p->width / 2, p->height / 2 - 40, kPascalAlign_Center, PascalTheme_Dim(),
                   "Pascal");
  return 0;
}

const uint32_t *PascalLower_Picture(int pixel_width, int pixel_height) {
  enum { kTries = 4, kMostSide = 8192 };
  if (pixel_width <= 0 || pixel_height <= 0 || pixel_width > kMostSide || pixel_height > kMostSide) return NULL;
  if (!s_low.pixels || s_low.width != pixel_width || s_low.height != pixel_height) {
    free(s_low.pixels);
    s_low.pixels = calloc((size_t)pixel_width * (size_t)pixel_height, sizeof(*s_low.pixels));
    s_low.width = pixel_width, s_low.height = pixel_height, s_low.stale = true;
  }
  if (!s_low.pixels || !PascalLower_IsOn()) return s_low.pixels;
  if (!s_low.stale || !s_low.there) return s_low.pixels;
  s_low.stale = false;
  PascalFrame *f = &s_low.frame;
  PascalPaint *p = &f->paint;
  float scale = fminf((float)pixel_width / kWidth, (float)pixel_height / kHeight);
  for (int i = 0; i < kTries; i++) {
    PascalPaint_On(p, s_low.pixels, pixel_width, pixel_height);
    p->scale = scale, p->width = (float)pixel_width / scale, p->height = (float)pixel_height / scale;
    s_low.areas = 0, s_low.map.w = 0;
    PascalUi_Ground(p, 0, 0, p->width, p->height);
    const float needed = s_low.mode == kMode_Title ? TitlePage(f) : s_low.mode == kMode_List
        ? ListPage(f, i + 1 == kTries) : MenuPage(f);
    if (needed <= p->height + 1) break;
    scale *= p->height / needed;
  }
  s_low.units_x = p->width, s_low.units_y = p->height;
  s_low.drawn++;
  return s_low.pixels;
}

unsigned PascalLower_Drawn(void) { return s_low.drawn; }

/* ---- Taps ---- */

static void Do(Own what) {
  if (what == kOwn_Settings) {
    if (PascalMenu_IsOpen()) PascalMenu_Close();
    else PascalBook_Close(), PascalMenu_Open();
  } else if (PascalMenu_IsOpen()) {
    return;
  } else if (PascalBook_IsOpen()) {
    PascalSounds_Play(kPascalSound_Cancel);
    PascalBook_Close();
  } else if (what == kOwn_Heal) {
    PascalRemaster_Heal();
  } else if (what == kOwn_Maps) {
    PascalBook_ShowMap();
  } else {
    PascalBook_Show();
  }
}

void PascalLower_Tap(float x, float y) {
  int square_x, square_y;
  if (!s_low.there || !PascalLower_IsOn()) return;
  x *= s_low.units_x, y *= s_low.units_y;
  const bool stands_still = PascalMenu_IsOpen() || PascalBook_IsOpen();
  for (int i = 0; i < s_low.areas; i++) {
    const PascalTapArea *t = &s_low.area[i];
    if (x < t->x || y < t->y || x >= t->x + t->w || y >= t->y + t->h) continue;
    if (t->tap.kind == kPascalTap_Own) Do((Own)t->tap.index);
    /* The first tap on a row shows what there is to know about it, the second takes it. */
    else if (!stands_still) PascalTap_Start(t->tap, t->at_once || PascalTap_IsChosen(t->tap));
    return;
  }
  if (stands_still || !s_low.idle || !g_pascal_config.auto_walk || s_low.map.w <= 0 ||
      !PascalMap_SquareAt(&s_low.map, x, y, &square_x, &square_y)) return;
  if (!PascalWalk_Start(square_x, square_y)) PascalUi_Notify("No known route", PascalTheme_Dim());
}
