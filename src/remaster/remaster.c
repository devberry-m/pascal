#include "remaster/remaster.h"

#include <math.h>
#include <string.h>

#include "common_rtl.h"
#include "config.h"
#include "config/runtime_config.h"
#include "display_aspect.h"
#include "game/battle.h"
#include "gfx/layers.h"
#include "gfx/soften.h"
#include "remaster/book.h"
#include "remaster/log.h"
#include "patches/auto_walk.h"
#include "patches/quick_heal.h"
#include "patches/roster.h"
#include "remaster/ui.h"
#include "ui/overlay.h"
#include "ui/settings_menu.h"

/* The part of the game's picture that its frame leaves open for the view. */
enum { kOpenLeft = 16, kOpenTop = 11, kOpenWidth = 224, kOpenHeight = 104, kSpare = 3 };

static const PascalPage *s_page;
static bool s_fills, s_ready, s_idle; /* s_idle: the party stands or walks, and nothing else is on the screen */

void PascalRemaster_Reset(void) { s_fills = s_ready = s_idle = false; }
bool PascalRemaster_FillsWindow(void) { return s_fills; }
bool PascalRemaster_Ready(void) { return s_fills && s_ready; }

bool PascalRemaster_Heal(void) {
  PascalHealing healing;
  char text[96];
  if (!g_pascal_config.quick_heal || !s_fills || !s_idle) return false;
  if (!PascalQuickHeal(&healing, true)) {
    PascalUi_Notify(healing.short_of_mp ? "Not enough MP to heal"
                    : healing.held_back ? "Too lightly hurt to spend MP on"
                    : healing.hurt || healing.ailing ? "Nobody can heal this now"
                    : healing.fallen ? "Quick healing does not revive anybody" : "Everyone is well", PascalTheme_Dim());
    return true;
  }
  PascalUi_PartyHealed(s_page);
  size_t used = 0;
  if (healing.healed) used += (size_t)snprintf(text + used, sizeof(text) - used, "%d HP healed", healing.healed);
  if (healing.cured) used += (size_t)snprintf(text + used, sizeof(text) - used, "%s%d cured", healing.healed ? ", "
                                              : "", healing.cured);
  used += (size_t)snprintf(text + used, sizeof(text) - used, " for %d MP", healing.cost);
  if (healing.more) snprintf(text + used, sizeof(text) - used, "  \xC2\xB7  again for more");
  else if (healing.short_of_mp) snprintf(text + used, sizeof(text) - used, "  \xC2\xB7  MP ran out");
  PascalUi_Notify(text, PascalTheme_Good());
  return true;
}

/* ---- Writing in the game's own characters ---- */

static float Cells(PascalPaint *p, const PascalPiece *piece, float size, float x, float y, PascalAlign align,
                   uint32_t color) {
  enum { kLines = 8 };
  /* In whole pixels beside the other letters in dots. */
  const float dot = fmaxf(roundf(size * 0.8f / kLines * p->scale), 1) / p->scale,
      width = (float)(piece->last + 1 - piece->first) * kLines * dot;
  if (align == kPascalAlign_Center) x -= width / 2;
  if (align == kPascalAlign_Right) x -= width;
  y += size * 0.2f;
  for (int i = piece->first; i <= piece->last; i++, x += kLines * dot)
    for (int mark = 0; mark < 2; mark++) {
      const int tile = mark ? piece->cells[i] >> 8 : piece->cells[i] & 0xFF;
      if (!tile || tile == kPascalBlank) continue;
      for (int line = 0; line < kLines; line++) {
        const int bits = PascalPage_FontLine(tile, line);
        for (int k = 0; k < kLines; k++)
          if (bits >> (7 - k) & 1)
            PascalPaint_Fill(p, x + (float)k * dot, y + (float)(line - (mark ? kLines : 0)) * dot, dot, dot, color);
      }
    }
  return width;
}

float PascalUi_Piece(PascalPaint *p, const PascalPiece *piece, PascalFace face, float size, float x, float y,
                     float most,
                     PascalAlign align, uint32_t color) {
  if (!piece->text) return piece->cells ? Cells(p, piece, size, x, y, align, color) : 0;
  const char *text = piece->text;
  if (piece->brief && PascalPaint_TextWidth(p, face, size, text) > most * 1.25f) text = piece->brief;
  return PascalPaint_TextFit(p, face, size, x, y, most, align, color, text);
}

/* ---- Screens ---- */

static float PixelAspect(void) {
  int across, down;
  SnesDisplayAspect_GetPixelAspect(SnesDisplayAspect_Clamp(g_config.display_aspect), &across, &down);
  return (float)across / (float)down;
}

static void PlaceParts(PascalFrame *f) {
  enum { kLeastBar = 252, kStrip = 46 };
  const PascalPaint *p = &f->paint;
  const float shape = (float)kOpenWidth * PixelAspect() / kOpenHeight;
  f->margin = 24;
  f->pixel_aspect = PixelAspect();
  f->view_w = p->width, f->view_h = p->width / shape;
  if (f->view_h > p->height - kLeastBar) f->view_h = p->height - kLeastBar, f->view_w = f->view_h * shape;
  f->view_x = (p->width - f->view_w) / 2, f->view_y = 0;
  f->strip_h = kStrip, f->strip_y = p->height - kStrip;
  f->bar_y = f->view_h;
}

static void DrawView(PascalFrame *f, const PascalLayers *layers, const uint32_t *field) {
  static uint32_t view[kPascalFieldWidth * kPascalFieldHeight];
  PascalPaint *p = &f->paint;
  PascalLayers_ComposeView(layers, field, view);
  /* What stands at the very top gets some room: a few more rows of the ceiling. */
  for (int y = kOpenTop - kSpare; y < kOpenTop; y++)
    for (int x = 0; x < kPascalFieldWidth; x++)
      view[y * kPascalFieldWidth + x] = layers->pixels[kPascalView][kOpenTop][x] | 0xFF000000u;
  PascalSoften_Apply(kPascalSoften_View, view + (kOpenTop - kSpare) * kPascalFieldWidth + kOpenLeft, kOpenWidth,
                     kOpenHeight, kPascalFieldWidth);
  PascalUi_Ground(p, 0, f->bar_y, p->width, p->height - f->bar_y);
  if (f->view_x > 0) {
    PascalUi_Ground(p, 0, 0, f->view_x + 1, f->view_h);
    PascalUi_Ground(p, f->view_x + f->view_w - 1, 0, p->width, f->view_h);
  }
  const float fade = p->fade;
  p->fade = 1;
  PascalPaint_Picture(p, view, kPascalFieldWidth, kOpenLeft, kOpenTop - kSpare, kOpenWidth, kOpenHeight, f->view_x,
                      f->view_y, f->view_w, f->view_h);
  p->fade = fade;
  PascalUi_Sill(p, 0, f->bar_y, p->width, 2);
}

/* Pages of their own keep the game's picture for now, whole and in the middle. */
static bool DrawWhole(PascalFrame *f, const uint32_t *field) {
  PascalPaint *p = &f->paint;
  int width, height;
  const uint32_t *picture = PascalOverlay_Compose(field, &width, &height);
  if (!picture) return false;
  const float shape = (float)kPascalFieldWidth * PixelAspect() / kPascalFieldHeight;
  float w = p->height * shape, h = p->height;
  if (w > p->width) w = p->width, h = w / shape;
  p->fade = 1;
  PascalPaint_Fill(p, 0, 0, p->width, p->height, 0xFF000000);
  PascalPaint_Picture(p, picture, width, 0, 0, width, height, (p->width - w) / 2, (p->height - h) / 2, w, h);
  return true;
}

static bool Hand(const PascalFrame *f, SnesDesktopPresentSurface *out) {
  out->pixels = f->paint.pixels;
  out->width = f->paint.pixel_width, out->height = f->paint.pixel_height;
  out->pitch = (size_t)f->paint.pixel_width * sizeof(uint32_t);
  return s_fills = true;
}

/* The game writes a list before the eyes of the player and takes it away line by line. Here the picture stays as it
 * was meanwhile, and the next one has the whole list. If that takes long, the list is shown as far as it is there. */
static int s_list_since;
static bool s_list_coming;
static bool WaitsForList(const PascalPage *page, bool plain) {
  enum { kLongest = 24 };
  if (!page->coming || !s_list_coming || snes_frame_counter < s_list_since) s_list_since = snes_frame_counter;
  s_list_coming = page->coming != kPascalComing_Nothing;
  return s_list_coming && plain && snes_frame_counter - s_list_since < kLongest;
}

/* Between the list of the party and somebody's page the game only draws. */
static int s_ready_since;
static bool GetsReady(bool plain) {
  enum { kLongest = 60 };
  if (!PascalRoster_Busy() || snes_frame_counter < s_ready_since) s_ready_since = snes_frame_counter;
  return plain && PascalRoster_Busy() && snes_frame_counter - s_ready_since < kLongest;
}

enum { kWideGap = 6 };
static int s_wide_at = -kWideGap - 1; /* the last frame that was drawn anew */
static bool s_plain;                  /* and nothing lay over it */

void PascalRemaster_Forget(bool session_reset) {
  s_fills = s_ready = s_idle = false;
  s_list_since = s_ready_since = 0;
  s_list_coming = false;
  s_wide_at = -kWideGap - 1;
  s_plain = false;
  if (session_reset) PascalBook_Close();
}

bool PascalRemaster_Present(const uint32_t *field, int drawable_width, int drawable_height,
                            SnesDesktopPresentSurface *out) {
  enum { kLeast = 540, kMost = 1440 };
  static PascalFrame frame;
  bool whole = false;
  PascalFrame *f = &frame;
  s_fills = false;
  if (drawable_width <= 0 || drawable_height <= 0) return false;
  const PascalLayers *layers = PascalLayers_Get();
  PascalLayers_Want(true);
  if (!layers) return false; /* the first frame after switching on */
  int height = drawable_height < kLeast ? kLeast : drawable_height > kMost ? kMost : drawable_height;
  const int width = (int)lroundf((float)drawable_width * (float)height / (float)drawable_height);
  if (width < height) {
    PascalBook_Close();
    return false;
  }
  const bool same_size = f->paint.pixel_width == width && f->paint.pixel_height == height;
  if (!PascalPaint_Begin(&f->paint, width, height)) return false;
  PascalPaint_UseReadable(g_pascal_config.readable_font);
  PlaceParts(f);
  PascalGameState_Read(&f->state);
  if (!f->state.in_game) PascalWalk_Forget();
  PascalBattle battle;
  if (PascalBattle_Read(&battle)) f->state.exploring = false;
  f->page = PascalPage_Read(layers, g_pascal_config.english);
  f->paint.fade = (float)layers->brightness / 15;
  s_ready = f->state.in_game && f->page->screen != kPascalScreen_Files && f->page->screen != kPascalScreen_Other &&
      f->page->screen != kPascalScreen_None;
  s_page = f->page;
  s_idle = s_ready && (f->state.exploring || f->page->screen == kPascalScreen_City) && !f->page->windows &&
      !f->page->buttons;
  PascalLog_Note(f->page);
  const bool open = PascalBook_IsOpen() || PascalMenu_IsOpen();
  if (GetsReady(same_size && s_plain && !open)) return Hand(f, out);
  if (WaitsForList(f->page, same_size && s_plain && !open && f->paint.fade == 1)) return Hand(f, out);
  s_plain = !open;
  const bool list = f->page->screen == kPascalScreen_Other ||
      (f->page->screen == kPascalScreen_View && !f->page->party);
  if (list && f->state.in_game && PascalUi_Fusion(f)) {
    /* all done */
  } else if (f->page->screen == kPascalScreen_View) {
    DrawView(f, layers, field);
    PascalUi_Signs(f);
    if (f->page->sheet_lines && !f->page->party_covered) PascalUi_Sheet(f);
    else PascalUi_Party(f), PascalUi_Strip(f);
    PascalUi_Place(f, f->margin, f->margin, 380);
    PascalUi_Foes(f, f->margin + 148);
    if (f->page->buttons) PascalUi_Buttons(f), PascalUi_Command(f);
    else PascalUi_Minimap(f);
    PascalUi_Windows(f);
  } else if (f->page->screen == kPascalScreen_City) {
    PascalUi_City(f, layers);
  } else if (f->page->screen == kPascalScreen_Status) {
    PascalUi_Status(f);
  } else if (f->page->screen == kPascalScreen_Files) {
    PascalUi_Files(f);
  } else if (same_size && f->page->framed && f->paint.fade == 1 && snes_frame_counter - s_wide_at <= kWideGap &&
             snes_frame_counter >= s_wide_at) {
    return Hand(f, out); /* as it was: the game only clears its screen for the next page */
  } else if (!DrawWhole(f, field)) {
    return false;
  } else {
    whole = true;
  }
  if (!whole) s_wide_at = snes_frame_counter;
  static const char *const kEnds[] = {NULL, "You have arrived", NULL, "Stopped  \xC2\xB7  G: go on", "No known way on"};
  if (f->page->waiting || f->page->buttons || f->page->cursor_line >= 0) PascalWalk_Interrupt();
  const PascalWalkEnd end = PascalWalk_TakeEnd();
  if (kEnds[end]) PascalUi_Notify(end == kPascalWalkEnd_Interrupted && PascalBook_PadThere() ? "Stopped"
                                  : kEnds[end], end == kPascalWalkEnd_Arrived ? PascalTheme_Good()
                                      : PascalTheme_Gold());
  if (PascalWalk_Active()) PascalUi_NotifyWhile("On the way  \xC2\xB7  any button stops", PascalTheme_Dim());
  PascalUi_Notices(f);
  f->paint.fade = 1;
  PascalBook_Draw(f);
  /* The panels too: they darken and light up with the game. */
  PascalSoften_Apply(kPascalSoften_Wide, f->paint.pixels, width, height, width);
  return Hand(f, out);
}
