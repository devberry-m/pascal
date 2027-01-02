#include "ui/capture.h"
#include "ui/overlay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "patches/auto_walk.h"
#include "patches/game_state.h"
#include "patches/save_file.h"
#include "patches/gameplay.h"
#include "game/places.h"
#include "gfx/hd_sprites.h"
#include "gfx/layers.h"
#include "gfx/soften.h"
#include "keybinds.h"
#include "remaster/book.h"
#include "remaster/classic.h"
#include "remaster/log.h"
#include "remaster/page.h"
#include "remaster/remaster.h"
#include "sdl_compat.h"
#include "snes/ppu.h"
#include "ui/achievements.h"
#include "ui/canvas.h"
#include "ui/narrate.h"
#include "ui/panels.h"
#include "ui/script_choice.h"
#include "ui/second_window.h"
#include "ui/settings_menu.h"
#include "ui/sign_in.h"
#include "ui/speed.h"
#include "ui/text.h"
#include "ui/text_layer.h"
#include "remaster/options.h"
#include "remaster/ui.h"

/* The game's 256-wide field is enlarged by a whole number so its pixels stay
 * square-edged while overlay text is drawn at the full resolution. */
enum { kScale = 4, kMaxHeight = 240 };

uint32_t PascalPanel_Back(void) { return g_pascal_config.high_contrast ? 0xFF000000 : 0xC0101018; }
uint32_t PascalPanel_Text(void) { return g_pascal_config.high_contrast ? 0xFFFFFFFF : 0xFFF2F2F2; }
uint32_t PascalPanel_Dim(void) { return g_pascal_config.high_contrast ? 0xFFFFFFFF : 0xFFA8B0C0; }

static uint32_t s_pixels[256 * kScale * kMaxHeight * kScale];

/* Text at x, or further right when what is already there reaches that far. */
static int Column(PascalCanvas *c, int end, int x, int y, int size, uint32_t color, const char *text) {
  enum { kGap = 20 };
  if (end + kGap > x) x = end + kGap;
  return PascalCanvas_Text(c, x, y, size, color, text);
}

/* The strip at the bottom of a picture that is `scale` times as high as the original one is here. */
static void DrawStatus(PascalCanvas *c, const PascalGameState *s, float scale) {
  static const char *const kFacing[] = {"N", "E", "S", "W"};
  static const uint32_t kAlignmentColor[] = {0xFF8CC8FF, 0xFFE8E8E8, 0xFFFF8C78};
  char moon[24], text[96];
  if (s->moon == 0) snprintf(moon, sizeof(moon), "New");
  else if (s->moon == 8) snprintf(moon, sizeof(moon), "Full");
  else snprintf(moon, sizeof(moon), "%d/8 %s", s->moon < 8 ? s->moon : 16 - s->moon,
                s->moon < 8 ? "waxing" : "waning");
  const float across = (float)c->width / (256 * kScale);
  const int size = (int)lroundf(26 * scale), height = (int)lroundf(36 * scale), top = c->height - height,
      line = top + (int)lroundf(5 * scale);
  PascalCanvas_Fill(c, 0, top, c->width, height, PascalPanel_Back());
  snprintf(text, sizeof(text), "X %d  Y %d  %s", s->x, s->y,
           s->outdoors ? "City" : kFacing[s->facing & 3]);
  int end = PascalCanvas_Text(c, (int)(16 * across), line, size, PascalPanel_Text(), text);
  snprintf(text, sizeof(text), "Moon %s", moon);
  end = Column(c, end, (int)(230 * across), line, size, PascalPanel_Dim(), text);
  snprintf(text, sizeof(text), "Money %u", (unsigned)s->money);
  end = Column(c, end, (int)(450 * across), line, size, PascalPanel_Text(), text);
  snprintf(text, sizeof(text), "MAG %u", (unsigned)s->magnetite);
  Column(c, end, (int)(660 * across), line, size, PascalPanel_Text(), text);
  const int align_index = s->alignment >= 0 && s->alignment < 3 ? s->alignment : 1;
  const char *alignment = PascalUi_SideName((PascalLeaning)align_index);
  PascalCanvas_Text(c, c->width - (int)(16 * across) - PascalCanvas_TextWidth(size, alignment), line, size,
                    kAlignmentColor[align_index], alignment);
}

enum { kMapRadius = 8, kMapCells = 2 * kMapRadius + 1 };
static void DrawMinimap(PascalCanvas *c, const PascalGameState *s, int left, int top, int cell) {
  enum { kUsual = 14 };
  const int area = PascalPlaces_Area(s->x, s->y), span = kMapCells * cell, dot = cell < kUsual ? 1 : cell / kUsual;
  PascalCanvas_Fill(c, left - 6 * dot, top - 6 * dot, span + 12 * dot, span + 12 * dot, PascalPanel_Back());
  for (int row = -kMapRadius; row <= kMapRadius; row++)
    for (int column = -kMapRadius; column <= kMapRadius; column++)
      if (PascalGameState_Visited(s->x + column, s->y + row) &&
          PascalPlaces_Area(s->x + column, s->y + row) == area)
        PascalCanvas_Fill(c, left + (column + kMapRadius) * cell + dot, top + (row + kMapRadius) * cell + dot,
                          cell - 2 * dot, cell - 2 * dot, 0xFF4878B0);
  static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  const int px = left + kMapRadius * cell, py = top + kMapRadius * cell, tip = cell / 2 - 2 * dot;
  const int facing = s->facing & 3;
  PascalCanvas_Fill(c, px + 2 * dot, py + 2 * dot, cell - 4 * dot, cell - 4 * dot, 0xFFFFD050);
  PascalCanvas_Fill(c, px + tip + kStep[facing][0] * 6 * dot, py + tip + kStep[facing][1] * 6 * dot, 4 * dot,
                    4 * dot, 0xFFFFFFFF);
}

/* The picture to show with "Less flashing". */
static const uint32_t *SoftenFlashes(const uint32_t *field, int width, int height) {
  static uint32_t softened[256 * kMaxHeight];
  if (g_pascal_config.less_flashing) memcpy(softened, field, (size_t)width * height * sizeof(*field));
  PascalSoften_Apply(kPascalSoften_Game, softened, width, height, width);
  return g_pascal_config.less_flashing ? softened : field;
}

/* The opening types its text in a mode with twice the columns. The PPU then keeps
 * the left half of every pixel apart. NULL on ordinary lines. */
static const uint32_t *LeftHalves(int y) {
  if (!g_ppu->hiresBuffer || !PpuHiresLine(g_ppu, y + 1)) return NULL;
  return (const uint32_t *)(g_ppu->hiresBuffer + (size_t)y * g_ppu->hiresPitch);
}

/* The game's picture enlarged, with the English text and the larger sprites in it. `field` is
 * the original one and `source` the one to show. */
static bool Compose(const uint32_t *field, const uint32_t *source, int width, int height, bool in_game,
                    PascalCanvas *canvas) {
  const PascalRuntimeConfig *config = &g_pascal_config;
  if (width != 256 || height <= 0 || height > kMaxHeight) return false;
  *canvas = (PascalCanvas){s_pixels, width * kScale, height * kScale};
  for (int y = 0; y < canvas->height; y++) {
    const uint32_t *row = source + y / kScale * width, *left = LeftHalves(y / kScale);
    /* A softened picture has no left halves: use its own columns whole. */
    if (!left || source != field) left = row;
    for (int x = 0; x < canvas->width; x++)
      s_pixels[y * canvas->width + x] = (x % kScale < kScale / 2 ? left : row)[x / kScale] | 0xFF000000u;
  }
  if (config->hd_sprites && in_game) PascalHdSprites_Draw(s_pixels, source, width, height, kScale);
  if (config->english) PascalText_Draw(canvas, kScale);
  return true;
}

static void ChooseFont(void) {
  static bool warned;
  const bool readable = g_pascal_config.readable_font && PascalFont_Use("fonts/AtkinsonHyperlegible-Bold.ttf");
  if (!readable) PascalFont_UseMenus();
  if (g_pascal_config.readable_font && !readable && !warned) {
    warned = true;
    fprintf(stderr, "[pascal] fonts/AtkinsonHyperlegible-Bold.ttf is missing\n");
  }
}

const uint32_t *PascalOverlay_Compose(const uint32_t *field, int *width, int *height) {
  PascalCanvas canvas;
  PascalGameState state;
  PascalGameState_Read(&state);
  ChooseFont();
  PascalScriptChoice_Apply();
  if (!Compose(field, SoftenFlashes(field, 256, 224), 256, 224, state.in_game, &canvas)) return NULL;
  if (g_pascal_config.stat_preview && state.in_game) PascalStatPreview_Draw(&canvas);
  *width = canvas.width, *height = canvas.height;
  return s_pixels;
}

static bool s_map_open; /* the large map of the original layout */
static bool s_menu_fills;

/* Whether the last picture fills the window, instead of lying in the middle of it. */
static bool Fills(void) { return PascalRemaster_FillsWindow() || PascalClassic_FillsWindow(); }

/* The look of 1992 on a wide window: the same picture, map and strip, put together anew. */
static bool PresentClassic(const uint32_t *field, const PascalCanvas *whole, const PascalGameState *state, bool map,
                           bool corner, int drawable_width, int drawable_height, SnesDesktopPresentSurface *out) {
  PascalClassicCorner room;
  if (!PascalClassic_Present(field, whole, map, drawable_width, drawable_height, &room, out)) return false;
  if (room.side < 0) return true;
  PascalCanvas canvas = {(uint32_t *)out->pixels, out->width, out->height}; /* its own */
  const float down = (float)out->height / (kPascalFieldHeight * kScale), across = (float)out->width / (256 * kScale);
  if (g_pascal_config.hud && state->in_game) DrawStatus(&canvas, state, fminf(down, across));
  if (corner && !map && room.side >= kMapCells * 4) {
    const int cell = room.side / kMapCells;
    DrawMinimap(&canvas, state, room.left + (room.side - cell * kMapCells) / 2, room.top, cell);
  }
  return true;
}

/* The game's picture with whatever this port adds. False if nothing is added. */
static bool PresentGame(const uint8_t *field, int field_width, int field_height, int drawable_width,
                        int drawable_height, SnesDesktopPresentSurface *out) {
  enum { kCell = 14 };
  const PascalRuntimeConfig *config = &g_pascal_config;
  PascalRemaster_Reset(); /* the player may just have switched to the original look */
  PascalClassic_Reset();
  if (!config->area_map) s_map_open = false;
  if (PascalGameplay_IsLeaving() && field_width <= 256 && field_height <= kMaxHeight) {
    static uint32_t black[256 * kMaxHeight];
    *out = (SnesDesktopPresentSurface){.pixels = (void *)black, .width = field_width, .height = field_height,
                                       .pitch = (size_t)field_width * sizeof(uint32_t)};
    return true;
  }
  if (PascalConfig_IsWide() && field_width == 256 && field_height >= kPascalFieldHeight &&
      PascalRemaster_Present((const uint32_t *)field, drawable_width, drawable_height, out))
    return true;
  const bool classic = PascalConfig_IsClassic() && field_width == 256 && field_height >= kPascalFieldHeight;
  if (!classic && !config->hud && !config->area_map && !config->hd_sprites &&
      !config->english && !config->stat_preview && !config->less_flashing)
    return false;
  if (field_width != 256 || field_height <= 0 || field_height > kMaxHeight) return false;
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!classic && !state.in_game && !config->english && !config->less_flashing) return false;
  ChooseFont();
  PascalCanvas canvas;
  Compose((const uint32_t *)field, SoftenFlashes((const uint32_t *)field, field_width, field_height), field_width,
          field_height,
          state.in_game, &canvas);
  const bool map = s_map_open && state.in_game && state.exploring;
  /* Menus open where the minimap sits. The game also records no squares early
   * on or in scripted places, and an empty map would only be clutter. */
  const bool corner = config->area_map == kPascalAreaMap_Corner && state.in_game && state.exploring &&
      PascalGameState_Visited(state.x, state.y);
  if (classic) {
    canvas.height = kPascalFieldHeight * kScale;
    if (map) PascalAutomap_Draw(&canvas, &state);
    if (config->stat_preview && state.in_game) PascalStatPreview_Draw(&canvas);
    if (PresentClassic((const uint32_t *)field, &canvas, &state, map, corner, drawable_width, drawable_height, out))
      return true;
  }
  if (config->hud && state.in_game) DrawStatus(&canvas, &state, 1);
  if (corner) DrawMinimap(&canvas, &state, canvas.width - kMapCells * kCell - 56, 56, kCell);
  if (map) PascalAutomap_Draw(&canvas, &state);
  if (config->stat_preview && state.in_game) PascalStatPreview_Draw(&canvas);
  out->pixels = s_pixels;
  out->width = canvas.width;
  out->height = canvas.height;
  out->pitch = (size_t)canvas.width * sizeof(uint32_t);
  return true;
}

/* A small picture of the game with the settings as they are. It is made anew now and then: the game stands still. */
static PascalPreview Preview(const uint8_t *field, int field_width, int field_height, int drawable_width,
                             int drawable_height, float scale) {
  enum { kEvery = 12, kMostScale = 2, kMostPixels = kPascalPreviewWidth * kPascalPreviewHeight * kMostScale
        * kMostScale };
  static uint32_t pixels[kMostPixels];
  static PascalPreview preview;
  static PascalRuntimeConfig shown;
  static float made_for;
  static int age;
  PascalGameState state;
  PascalGameState_Read(&state);
  if (!state.in_game) return preview = (PascalPreview){0};
  if (preview.pixels && ++age < kEvery && made_for == scale && !memcmp(&shown, &g_pascal_config, sizeof(shown)))
    return preview;
  SnesDesktopPresentSurface game = {0};
  if (!PresentGame(field, field_width, field_height, drawable_width, drawable_height, &game))
    game.pixels = (void *)field, game.width = field_width, game.height = field_height,
        game.pitch = (size_t)field_width * sizeof(uint32_t);
  const float shape = Fills() ? (float)game.width / (float)game.height : 4.0f / 3;
  float w = kPascalPreviewWidth, h = w / shape;
  if (h > kPascalPreviewHeight) h = kPascalPreviewHeight, w = h * shape;
  scale = fminf(scale, kMostScale);
  preview = (PascalPreview){pixels, (int)(w * scale), (int)(h * scale)};
  PascalPaint_Resize((const uint32_t *)game.pixels, (int)(game.pitch / sizeof(uint32_t)), game.width, game.height,
                     pixels, preview.width, preview.height);
  shown = g_pascal_config, made_for = scale, age = 0;
  return preview;
}

/* The settings take up the window in both layouts. */
static bool PresentMenu(const uint8_t *field, int field_width, int field_height, int drawable_width,
                        int drawable_height, SnesDesktopPresentSurface *out) {
  enum { kLeast = 480, kMost = 1440, kMostWide = 7680 };
  static PascalPaint paint;
  if (drawable_width <= 0 || drawable_height <= 0) return false;
  const int height = drawable_height < kLeast ? kLeast : drawable_height > kMost ? kMost : drawable_height;
  int width = (int)lroundf((float)drawable_width * (float)height / (float)drawable_height);
  if (width < 1) width = 1;
  if (width > kMostWide) width = kMostWide;
  PascalMenuView view;
  PascalMenu_View(&view);
  if (!PascalUi_BeginOptions(&paint, width, height)) return false;
  const float scale = paint.scale;
  PascalPreview preview = {0};
  if (!view.presets) preview = Preview(field, field_width, field_height, drawable_width, drawable_height, scale);
  if (!PascalUi_BeginOptions(&paint, width, height)) return false; /* the game was painted on the same canvas */
  PascalPaint_UseReadable(g_pascal_config.readable_font);
  PascalUi_Options(&paint, &preview);
  PascalMenu_Speak();
  out->pixels = paint.pixels;
  out->width = width, out->height = height;
  out->pitch = (size_t)width * sizeof(uint32_t);
  return true;
}

void PascalOverlay_ObserveFrame(void) {
  static PascalTextLayer box;
  PascalScriptChoice_Apply();
  const PascalLayers *layers = PascalLayers_Get();
  if (PascalConfig_IsWide() && layers) {
    const PascalPage *page = PascalPage_Read(layers, g_pascal_config.english);
    if (!RtlSpeculativeFrame()) PascalLog_Note(page);
    if (page->waiting || page->buttons || page->cursor_line >= 0) PascalWalk_Interrupt();
    return;
  }
  if (g_pascal_config.english && g_ppu && !PPU_forcedBlank(g_ppu) && PPU_mode(g_ppu) <= 1)
    PascalTextLayer_Read(&box, 2, kPascalFieldHeight, true, true, true);
}

/* On a copy: the picture can be one that is kept and shown again. */
static void AddToast(SnesDesktopPresentSurface *picture, const PascalToast *toast, float over) {
  static uint32_t *shown;
  static size_t room;
  const size_t width = (size_t)picture->width, size = width * (size_t)picture->height;
  if (size > room) {
    uint32_t *more = realloc(shown, size * sizeof(*more));
    if (!more) return;
    shown = more, room = size;
  }
  for (size_t y = 0; y < (size_t)picture->height; y++)
    memcpy(shown + y * width, (const uint8_t *)picture->pixels + y * picture->pitch, width * sizeof(*shown));
  picture->pixels = (void *)shown, picture->pitch = width * sizeof(*shown);
  PascalPaint paint;
  PascalPaint_On(&paint, shown, picture->width, picture->height);
  PascalUi_Toast(&paint, toast, over);
}

/* For the first seconds, or the logos would be over before anybody has read it. */
static void TellSaveTrouble(void) {
  enum { kPictures = 900 };
  static int told;
  const char *trouble = PascalSaveFile_Trouble();
  if (trouble && told < kPictures) told++, PascalUi_NotifyWhile(trouble, PascalTheme_Bad());
}

int PascalOverlay_Present(const uint8_t *field, int field_width, int field_height,
                          int drawable_width, int drawable_height,
                          SnesDesktopPresentSurface *out) {
  const bool menu = PascalMenu_IsOpen(), book = PascalBook_IsOpen();
  TellSaveTrouble();
  PascalScriptChoice_Apply();
  if (!menu && !book) PascalNarrate_Update(); /* the database speaks for itself */
  /* The menu can switch to the wide layout while the game stands still. */
  PascalLayers_Want(menu || g_pascal_config.remaster);
  const bool spec = !menu && !book && PascalLayers_EnterSpeculativePresent();
  s_menu_fills = menu && PresentMenu(field, field_width, field_height, drawable_width, drawable_height, out);
  bool drawn = s_menu_fills || PresentGame(field, field_width, field_height, drawable_width, drawable_height, out);
  float over = 0;
  const PascalToast *toast = menu || book ? NULL : PascalAchievements_Toast(&over);
  if (!PascalCapture_Busy() && !toast) {
    if (spec) PascalLayers_LeaveSpeculativePresent();
    return drawn;
  }
  if (!drawn) { /* the host would show the game's picture by itself */
    PascalCanvas canvas;
    drawn = Compose((const uint32_t *)field, (const uint32_t *)field, field_width, field_height, false, &canvas);
    if (drawn) *out = (SnesDesktopPresentSurface){.pixels = s_pixels, .width = canvas.width, .height = canvas.height,
                                                  .pitch = (size_t)canvas.width * sizeof(uint32_t)};
  }
  if (spec) PascalLayers_LeaveSpeculativePresent();
  if (drawn && toast) AddToast(out, toast, over);
  if (drawn && PascalCapture_Busy())
    PascalCapture_Picture(out, s_menu_fills || Fills(), toast ? PascalUi_ToastEnd() : 0, drawable_width, drawable_height);
  return drawn;
}

void PascalOverlay_ComputeViewport(int width, int height, int drawable_width, int drawable_height,
                                   SnesDisplayViewport *view) {
  (void)width, (void)height;
  if (!s_menu_fills && !Fills()) return;
  *view = (SnesDisplayViewport){0, 0, drawable_width, drawable_height};
}

extern void SnesHostCommand(int command, bool pressed);

void PascalOverlay_EndFastForward(void) {
  SnesHostCommand(PascalControls_HostCommand(kPascalAction_FastForward), false);
}

bool PascalOverlay_Do(PascalAction action) {
  const bool playing = !PascalMenu_IsOpen() && !PascalBook_IsOpen(), wide = PascalRemaster_FillsWindow();
  PascalRuntimeConfig *config = &g_pascal_config;
  switch (action) {
    case kPascalAction_Screenshot: case kPascalAction_HostScreenshot: /* the host's own works with one display only */
      PascalCapture_Shot();
      return true;
    case kPascalAction_Video: PascalCapture_Video(); return true;
    case kPascalAction_Settings: return PascalMenu_Open();
    default: break;
  }
  if (!playing) return false;
  switch (action) {
    case kPascalAction_Toggle15: case kPascalAction_Toggle2: case kPascalAction_Toggle3: return PascalSpeed_Toggle(action);
    case kPascalAction_Hold15: case kPascalAction_Hold2: case kPascalAction_Hold3: return true; /* see ui/speed.c */
    case kPascalAction_Database: return PascalBook_Show();
    case kPascalAction_Map:
      if (PascalBook_ShowMap()) return true;
      if (wide || !config->area_map) return false;
      s_map_open = !s_map_open;
      return true;
    case kPascalAction_Heal: return PascalRemaster_Heal();
    case kPascalAction_Walk: return wide && config->auto_walk && PascalWalk_Resume();
    case kPascalAction_Minimap:
      if (!config->area_map) return false;
      config->area_map = config->area_map == kPascalAreaMap_Corner ? kPascalAreaMap_Page : kPascalAreaMap_Corner;
      break;
    case kPascalAction_StatusBar:
      if (wide) return false; /* the wide screen has no status strip */
      config->hud = !config->hud;
      break;
    case kPascalAction_Language: config->english = !config->english; break;
    default:
      if (PascalControls_HostCommand(action)) SnesHostCommand(PascalControls_HostCommand(action), true);
      return true;
  }
  PascalConfig_Save();
  return true;
}

/* The settings want to know which key. Ctrl, Alt and Shift can begin a combination, so they count once let go of. */
static bool Answer(const union SDL_Event *event) {
  static int alone;
  if (!PascalControls_Asks() || (event->type != SDL_KEYDOWN && event->type != SDL_KEYUP)) return false;
  const int key = PascalControls_KeyOf(event);
  if (event->type == SDL_KEYUP) {
    if (key && key == alone) PascalMenu_TakeKey(key);
    alone = 0;
    return false; /* the game still has to hear about keys let go of */
  }
  if (event->key.repeat) return true;
  alone = PascalControls_IsModifier(key) ? key : 0;
  if (!alone) PascalMenu_TakeKey(key);
  return true;
}

bool PascalPress_HandleEvent(const union SDL_Event *event);
int PascalOverlay_HandleEvent(const union SDL_Event *event) {
  if (Answer(event) || PascalSignIn_HandleEvent(event)) return 1;
  if (PascalPress_HandleEvent(event)) return 1;
  if (PascalSecond_HandleEvent(event)) return 1;
  const bool pages = PascalMenu_IsOpen() || PascalBook_IsOpen(), down = event->type == SDL_KEYDOWN;
  const PascalAction action = down ? PascalControls_ForKey(PascalControls_KeyOf(event), pages) : kPascalAction_None;
  if (action == kPascalAction_Screenshot || action == kPascalAction_HostScreenshot || action == kPascalAction_Video)
    return event->key.repeat || PascalOverlay_Do(action);
  if (action == kPascalAction_Fullscreen) return 0;
  if ((PascalBook_IsOpen() && PascalBook_HandleEvent(event)) || PascalMenu_HandleEvent(event)) return 1;
  if (!down || action == kPascalAction_None || PascalControls_IsGame(action) || PascalControls_HostCommand(action))
    return 0;
  return event->key.repeat || PascalOverlay_Do(action);
}
