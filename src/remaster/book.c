#include "remaster/book.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config.h"
#include "config/runtime_config.h"
#include "game/battle.h"
#include "game/demons.h"
#include "game/fusion.h"
#include "game/journal.h"
#include "game/pictures.h"
#include "patches/auto_walk.h"
#include "remaster/log.h"
#include "remaster/map.h"
#include "remaster/remaster.h"
#include "sdl_compat.h"
#include "ui/menu_pad.h"
#include "ui/script.h"
#include "ui/settings_menu.h"
#include "ui/speech.h"

typedef enum Tab { kTab_Map, kTab_Goals, kTab_Log, kTab_Demons, kTab_Fusion, kTabCount } Tab;
typedef enum Key { kKey_Up, kKey_Down, kKey_Left, kKey_Right, kKey_Previous, kKey_Next, kKey_Close, kKey_Map,
                  kKey_Book, kKey_Heal, kKey_Choose, kKeyCount } Key;
enum { kPad = 26, kRow = 46, kMostOthers = 256, kMostMarks = 128 };

static struct {
  bool open, leaving; /* leaving: closed, but a button is still held that the game would take for its own */
  Tab tab;
  int row[kTabCount], first[kTabCount];
  int area; /* the floor on the map page */
  int demon; /* the chosen one of the Compendium */
  bool resort; /* it stays chosen in a new order */
  /* The map's cursor. The marks are the squares on the page worth jumping to. */
  bool pointing;
  int px, py, left, top, right, bottom;
  bool can_go; /* the page shows where the party is */
  bool work_out; /* the way, though neither the party nor the cursor has moved: the map may have */
  int marks;
  struct { uint8_t x, y; } mark[kMostMarks];
  /* Floors of other places the party has been to. */
  int others, other[kMostOthers];
} s_book;

/* ---- Aloud ---- */

static const char *const kNames[kTabCount] = {"Map", "Quests", "Log", "Compendium", "Fusions"};
static char s_row[1024]; /* what the page has to say about its row, or about the map's cursor */
static bool s_opened;    /* just now, and that has not been said yet */

static void Tell(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(s_row, sizeof(s_row), format, args);
  va_end(args);
}

/* Once for every change, with the name of the page if that is new. */
static void Speak(void) {
  static char said[sizeof(s_row)];
  static Tab tab;
  char text[sizeof(s_row) + 32];
  const bool turned = s_opened || tab != s_book.tab;
  if (!turned && !strcmp(said, s_row)) return;
  snprintf(text, sizeof(text), "%s%s%s%s", s_opened ? "Database. " : "", turned ? kNames[s_book.tab] : "", turned ? ". "
           : "", s_row);
  memcpy(said, s_row, sizeof(said));
  tab = s_book.tab, s_opened = false;
  PascalSpeech_Say(""); /* two rows may well say the same */
  PascalSpeech_Say(text);
}

bool PascalBook_IsOpen(void) { return s_book.open || s_book.leaving; }

static bool Offered(Tab tab) {
  switch (tab) {
    case kTab_Map: return g_pascal_config.area_map;
    case kTab_Goals: return g_pascal_config.journal;
    case kTab_Demons: return g_pascal_config.compendium;
    case kTab_Fusion: return g_pascal_config.fusion_results && g_pascal_config.english; /* as the setting says */
    default: return true;
  }
}

static void Turn(int by) {
  for (int i = 0; i < kTabCount; i++) {
    s_book.tab = (Tab)((s_book.tab + by + kTabCount) % kTabCount);
    if (Offered(s_book.tab)) return;
  }
}

/* Every floor the party has been to in other places, place by place. */
static void FindOthers(void) {
  enum { kAreas = 0x10000, kPlaces = 0x100, kFloors = 64 }; /* the low byte is the place, the high one the floor */
  static bool seen[kAreas];
  int floors[kFloors];
  memset(seen, 0, sizeof(seen));
  for (int y = 0; y < kPascalMapHeight; y++)
    for (int x = 0; x < kPascalMapWidth; x++) {
      const int area = PascalPlaces_Visited(x, y) ? PascalPlaces_Area(x, y) : -1;
      if (area >= 0 && area < kAreas) seen[area] = true;
    }
  const int here = s_book.area >= 0 ? PascalPlaces_Floors(s_book.area, floors, kFloors) : 0;
  for (int i = 0; i < here; i++) if (floors[i] >= 0 && floors[i] < kAreas) seen[floors[i]] = false;
  s_book.others = 0;
  for (int place = 0; place < kPlaces; place++) {
    const int count = PascalPlaces_Floors(place, floors, kFloors);
    for (int i = 0; i < count; i++) {
      if (floors[i] < 0 || floors[i] >= kAreas || !seen[floors[i]]) continue;
      seen[floors[i]] = false;
      if (s_book.others < kMostOthers) s_book.other[s_book.others++] = floors[i];
    }
  }
}

static void Open(Tab tab) {
  int x, y;
  s_book.open = s_opened = true;
  s_book.tab = tab;
  if (!Offered(tab)) Turn(1);
  s_book.area = PascalPlaces_Here(&x, &y) ? PascalPlaces_Area(x, y) : kPascalNoArea;
  s_book.row[kTab_Map] = -1; /* the floor the party is on */
  s_book.pointing = false;
  FindOthers();
  s_book.row[kTab_Log] = 0;
}

/* The next mark in reading order, or the one before. */
static void Jump(int by) {
  int best = -1, wrap = -1;
  const int here = (s_book.py << 8 | s_book.px) * by;
  for (int i = 0; i < s_book.marks; i++) {
    const int at = (s_book.mark[i].y << 8 | s_book.mark[i].x) * by;
    if (at > here && (best < 0 || at < (s_book.mark[best].y << 8 | s_book.mark[best].x) * by)) best = i;
    if (wrap < 0 || at < (s_book.mark[wrap].y << 8 | s_book.mark[wrap].x) * by) wrap = i;
  }
  if (best < 0) best = wrap;
  if (best >= 0) s_book.px = s_book.mark[best].x, s_book.py = s_book.mark[best].y;
}

/* While the cursor is on the map. */
static void Point(Key key) {
  switch (key) {
    case kKey_Up: s_book.py--; break;
    case kKey_Down: s_book.py++; break;
    case kKey_Left: s_book.px--; break;
    case kKey_Right: s_book.px++; break;
    case kKey_Previous: Jump(-1); break;
    case kKey_Next: Jump(1); break;
    case kKey_Choose:
      if (g_pascal_config.auto_walk && s_book.can_go && PascalWalk_Start(s_book.px, s_book.py)) s_book.open =
          s_book.pointing = false,
          s_book.leaving = true;
      break;
    default: s_book.pointing = false; break;
  }
  if (s_book.px < s_book.left) s_book.px = s_book.left;
  if (s_book.px > s_book.right) s_book.px = s_book.right;
  if (s_book.py < s_book.top) s_book.py = s_book.top;
  if (s_book.py > s_book.bottom) s_book.py = s_book.bottom;
}

static void Press(Key key) {
  enum { kPage = 12 };
  int *row = &s_book.row[s_book.tab];
  if (s_book.tab == kTab_Map && s_book.pointing) {
    Point(key);
    return;
  }
  switch (key) {
    case kKey_Choose:
      if (s_book.tab == kTab_Demons) {
        g_pascal_config.demon_order = (g_pascal_config.demon_order + 1) % kPascalOrderCount;
        s_book.resort = true;
        PascalConfig_Save();
      }
      s_book.pointing = s_book.work_out = s_book.tab == kTab_Map && s_book.right >= s_book.left;
      break;
    case kKey_Up: --*row; break;
    case kKey_Down: ++*row; break;
    case kKey_Left: *row -= kPage; break;
    case kKey_Right: *row += kPage; break;
    case kKey_Previous: Turn(-1); break;
    case kKey_Next: Turn(1); break;
    case kKey_Map:
      if (s_book.tab != kTab_Map && Offered(kTab_Map)) s_book.tab = kTab_Map;
      else s_book.open = false, s_book.leaving = true;
      break;
    default: s_book.open = false, s_book.leaving = true; break;
  }
}

/* ---- Input ---- */

static bool Allowed(void) {
  return g_pascal_config.remaster && !PascalMenu_IsOpen() && PascalRemaster_Ready();
}

bool PascalBook_Show(void) {
  if (!s_book.open && Allowed()) Open(s_book.tab);
  return s_book.open;
}

void PascalBook_Close(void) {
  if (s_book.open) s_book.open = false, s_book.leaving = true;
}

bool PascalBook_CanShow(void) { return g_pascal_config.remaster && PascalRemaster_Ready(); }

bool PascalBook_HandleEvent(const union SDL_Event *event) {
  if (event->type != SDL_KEYDOWN) return false;
  const int key = SNESRECOMP_SDL_EVENT_KEY(*event), held = SNESRECOMP_SDL_EVENT_MOD(*event);
  if (!s_book.open) {
    if (event->key.repeat || !Allowed()) return false;
    if (key == SDLK_b) Open(s_book.tab);
    else if (key == SDLK_n && Offered(kTab_Map)) Open(kTab_Map);
    else return false;
    return true;
  }
  if (FindCmdForSdlKey(key, held) == kKeys_Fullscreen) return false;
  if (held & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) return true;
  switch (key) {
    case SDLK_UP: Press(kKey_Up); break;
    case SDLK_DOWN: Press(kKey_Down); break;
    case SDLK_LEFT: Press(kKey_Left); break;
    case SDLK_RIGHT: Press(kKey_Right); break;
    case SDLK_q: Press(kKey_Previous); break;
    case SDLK_e: Press(kKey_Next); break;
    case SDLK_n: Press(kKey_Map); break;
    case SDLK_RETURN: case SDLK_SPACE: if (!event->key.repeat) Press(kKey_Choose); break;
    case SDLK_b: case SDLK_ESCAPE: if (!event->key.repeat) Press(kKey_Close); break;
    default: break;
  }
  return true;
}

static bool s_pad, s_held;
bool PascalBook_KeysHeld(void) { return s_held; }
bool PascalBook_PadThere(void) { return s_pad; }

static bool Held(SDL_GameController *pad, int button) {
  return button >= 0 && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button) != 0;
}

/* What is written on the button that accepts, or goes back. */
static const char *s_accept = "A", *s_back = "B";
const char *PascalBook_PadName(bool accept) { return accept ? s_accept : s_back; }
const char *PascalBook_TurnName(bool next) {
  static char key[2][2];
  if (s_pad) return next ? "R1" : "L1";
  for (int c = 'a'; c <= 'z'; c++)
    if (FindCmdForSdlKey(c, 0) == kKeys_Controls + 10 + next) {
      key[next][0] = (char)(c - 'a' + 'A');
      return key[next];
    }
  return next ? "R" : "L";
}
static const char *NameOf(SDL_GameController *pad, int button, const char *otherwise) {
#if SNESRECOMP_SDL3
  static const char *const kLabels[] = {NULL, "A", "B", "X", "Y", "Cross", "Circle", "Square", "Triangle"};
  const int label = button < 0 ? 0 : (int)SDL_GetGamepadButtonLabel(pad, (SDL_GamepadButton)button);
  if (label > 0 && label < (int)(sizeof(kLabels) / sizeof(kLabels[0]))) return kLabels[label];
#endif
  (void)pad;
  static const char *const kUsual[] = {"A", "B", "X", "Y"};
  return button >= 0 && button < 4 ? kUsual[button] : otherwise;
}

/* The pads the host has opened. Not all have a player number. */
static int Pads(SDL_GameController **pads, int max) {
  int count = 0, all = 0;
#if SNESRECOMP_SDL3
  SDL_JoystickID *ids = SDL_GetGamepads(&all);
  for (int i = 0; ids && i < all && count < max; i++)
    if ((pads[count] = SDL_GetGamepadFromID(ids[i]))) count++;
  SDL_free(ids);
#else
  all = SDL_NumJoysticks();
  for (int i = 0; i < all && count < max; i++)
    if ((pads[count] = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)))) count++;
#endif
  return count;
}

/* The host keeps gamepad events to itself, so look at the pads. A held direction repeats. */
void PascalBook_Poll(void) {
  enum { kFirst = 400, kNext = 70, kPulled = 16000, kMaxPads = 8 };
  static const struct { SDL_GameControllerButton button; Key key; } kButtons[] = {
    {SDL_CONTROLLER_BUTTON_DPAD_UP, kKey_Up}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, kKey_Down},
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, kKey_Left}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, kKey_Right},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, kKey_Previous}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, kKey_Next}};
  static bool before[kKeyCount];
  static uint32_t next[kKeyCount];
  bool now[kKeyCount] = {false}, any = false;
  SDL_GameController *pads[kMaxPads];
  const int count = Pads(pads, kMaxPads);
  s_pad = count > 0;
  if (count) s_accept = NameOf(pads[0], PascalMenuPad_Accept(), "A"),
      s_back = NameOf(pads[0], PascalMenuPad_Back(), "B");
  for (int i = 0; i < count; i++) {
    SDL_GameController *pad = pads[i];
    for (int b = 0; b < (int)(sizeof(kButtons) / sizeof(kButtons[0])); b++)
      now[kButtons[b].key] |= SDL_GameControllerGetButton(pad, kButtons[b].button) != 0;
    now[kKey_Choose] |= Held(pad, PascalMenuPad_Accept());
    now[kKey_Close] |= Held(pad, PascalMenuPad_Back());
    now[kKey_Map] |= PascalMenuPad_TriggerFree(false) && SDL_GameControllerGetAxis(pad,
            SDL_CONTROLLER_AXIS_TRIGGERLEFT) > kPulled;
    now[kKey_Book] |= PascalMenuPad_TriggerFree(true) && SDL_GameControllerGetAxis(pad,
            SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > kPulled;
    /* With Back held the sticks are the host's. */
    now[kKey_Heal] |= PascalMenuPad_LeftStickFree() && Held(pad, SDL_CONTROLLER_BUTTON_LEFTSTICK) &&
        !Held(pad, SDL_CONTROLLER_BUTTON_BACK);
  }
  const uint32_t time = SDL_GetTicks();
  for (int k = 0; k < kKeyCount; k++) {
    any |= now[k];
    const bool pressed = now[k] && !before[k], again = now[k] && before[k] && k <= kKey_Right &&
        (int32_t)(time - next[k]) >= 0;
    if (pressed) next[k] = time + kFirst;
    if (again) next[k] = time + kNext;
    before[k] = now[k];
    if (!pressed && !again) continue;
    if (k == kKey_Heal) {
      if (!s_book.open && Allowed()) PascalRemaster_Heal();
    } else if (s_book.open) Press((Key)k);
    else if (Allowed() && !s_book.leaving && ((k == kKey_Map && Offered(kTab_Map)) || k == kKey_Book))
      Open(k == kKey_Map ? kTab_Map : s_book.tab);
  }
  /* A key that chose something here, such as Enter, must not reach the game as well. */
  int keys = 0;
  const uint8_t *held = (const uint8_t *)SDL_GetKeyboardState(&keys); /* bool in SDL 3 */
  for (int i = 0; i < keys; i++) any |= held[i] != 0;
  s_held = any;
  static bool shown;
  if (shown && !s_book.open && !PascalMenu_IsOpen()) PascalSpeech_Say("Database closed");
  shown = s_book.open;
  if (!any && !s_book.open) s_book.leaving = false;
}

/* ---- Pages ---- */

/* Keeps the chosen row in the list and in view. Returns the first row to draw. */
static int Scroll(Tab tab, int count, int room) {
  int *row = &s_book.row[tab], *first = &s_book.first[tab];
  if (*row >= count) *row = count - 1;
  if (*row < 0) *row = 0;
  if (*first > *row) *first = *row;
  if (*first < *row - room + 1) *first = *row - room + 1;
  if (*first > count - room) *first = count - room;
  if (*first < 0) *first = 0;
  return *first;
}

static void Bar(PascalPaint *p, float x, float y, float w, float h) {
  PascalUi_Cursor(p, x - 14, y, w + 28, h);
}

static void Empty(PascalPaint *p, float x, float y, float w, const char *text) {
  Tell("%s", text);
  PascalPaint_Paragraph(p, kPascalFace_Text, 32, x + kPad, y + 24, w - 2 * kPad, PascalTheme_Dim(), text, -1, true);
}

static void Legend(PascalPaint *p, int area, float x, float y, float bottom) {
  bool there[kPascalPlace_Count] = {false};
  int left, top, right, low;
  if (!PascalPlaces_AreaBounds(area, &left, &top, &right, &low)) return;
  for (int j = top; j <= low; j++)
    for (int i = left; i <= right; i++) {
      PascalPlace place;
      if (PascalPlaces_Area(i, j) == area && PascalPlaces_Visited(i, j) &&
          PascalPlaces_At(i, j, &place)) there[place.kind] = true;
    }
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  for (int i = 0; goal && i < goal->place_count; i++) {
    if (goal->places[i].city || PascalPlaces_Area(goal->places[i].x, goal->places[i].y) != area) continue;
    PascalMap_QuestMark(p, x + 14, y + 17, 28, true);
    PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(), "Your quest");
    y += 36;
    break;
  }
  for (int kind = 0; kind < kPascalPlace_Count && y < bottom; kind++) {
    const char *words = PascalMap_Legend(kind);
    if (!there[kind] || !words) continue;
    PascalMap_Mark(p, kind, x + 14, y + 17, 28, false);
    PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(), words);
    y += 36;
  }
  if (y >= bottom || !PascalMap_MoreToSee(area)) return;
  PascalMap_UnexploredMark(p, x + 14, y + 17, 28);
  PascalPaint_Text(p, kPascalFace_Text, 25, x + 40, y + 2, kPascalAlign_Left, PascalTheme_Text(), "Not explored yet");
}

typedef struct Box { float x, y, w, h; const char *name; } Box;

/* Writes a name beside a point where it covers no other, or not at all. */
static void Name(PascalPaint *p, Box *box, int *boxes, int most, float x, float y, float away, uint32_t ink,
                 const char *name) {
  enum { kSize = 21, kNear = 90 };
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, kSize, name), h = kSize * 1.2f;
  const float at[][2] = {{x + away, y - h / 2}, {x - away - w, y - h / 2}, {x - w / 2, y - away - h},
                         {x - w / 2, y + away},
                         {x + away, y + away / 2}, {x + away, y - away / 2 - h}, {x - away - w, y + away / 2},
                             {x - away - w, y - away / 2 - h}};
  for (int i = 0; i < *boxes; i++)
    /* its other door */
    if (box[i].name && !strcmp(box[i].name, name) && fabsf(box[i].x - x) < kNear && fabsf(box[i].y - y) < kNear) return;
  for (int i = 0; *boxes < most && i < (int)(sizeof(at) / sizeof(at[0])); i++) {
    bool free = true;
    for (int k = 0; k < *boxes && free; k++)
      free = at[i][0] > box[k].x + box[k].w || at[i][0] + w < box[k].x || at[i][1] > box[k].y + box[k].h ||
          at[i][1] + h < box[k].y;
    if (!free) continue;
    box[(*boxes)++] = (Box){at[i][0], at[i][1], w, h, name};
    PascalUi_Box(p, kPascalBox_Tag, at[i][0] - 5, at[i][1], w + 10, h, 0);
    PascalPaint_Text(p, kPascalFace_Strong, kSize, at[i][0], at[i][1], kPascalAlign_Left, ink, name);
    return;
  }
}

static void AddMark(int x, int y) {
  if (s_book.marks < kMostMarks) s_book.mark[s_book.marks].x = (uint8_t)x, s_book.mark[s_book.marks++].y = (uint8_t)y;
}

static void Cursor(PascalPaint *p, float x, float y, float size) {
  const float least = fmaxf(size, 18), thick = 3;
  x += (size - least) / 2, y += (size - least) / 2;
  PascalPaint_Fill(p, x - thick, y - thick, least + 2 * thick, thick, 0xFFFFFFFF);
  PascalPaint_Fill(p, x - thick, y + least, least + 2 * thick, thick, 0xFFFFFFFF);
  PascalPaint_Fill(p, x - thick, y, thick, least, 0xFFFFFFFF);
  PascalPaint_Fill(p, x + least, y, thick, least, 0xFFFFFFFF);
}

/* What keeps the party from walking to a known square of its floor by itself: the first mark on the way there, or
 * NULL. */
static const char *Obstacle(int from_x, int from_y, int to_x, int to_y) {
  enum { kSquares = kPascalMapWidth * kPascalMapHeight };
  static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  static int16_t before[kSquares];
  static uint16_t queue[kSquares];
  static uint8_t way[4];
  const int area = PascalPlaces_Area(from_x, from_y), start = to_y * kPascalMapWidth + to_x,
      goal = from_y * kPascalMapWidth + from_x;
  memset(before, -1, sizeof(before));
  before[start] = (int16_t)start, queue[0] = (uint16_t)start;
  int tail = 1;
  for (int head = 0; head < tail && before[goal] < 0; head++) {
    const int x = queue[head] % kPascalMapWidth, y = queue[head] / kPascalMapWidth;
    for (int d = 0; d < 4; d++) {
      const int nx = x + kStep[d][0], ny = y + kStep[d][1], next = ny * kPascalMapWidth + nx;
      if (nx < 0 || ny < 0 || nx >= kPascalMapWidth || ny >= kPascalMapHeight || before[next] >= 0) continue;
      if (PascalPlaces_Area(nx, ny) != area || !PascalPlaces_Visited(nx, ny)) continue;
      const PascalWall wall = PascalPlaces_Side(nx, ny, (d + 2) % 4); /* searched backwards, from the goal */
      if (wall == kPascalWall_Wall || wall == kPascalWall_OneWayIn) continue;
      before[next] = (int16_t)queue[head], queue[tail++] = (uint16_t)next;
    }
  }
  if (before[goal] < 0) return NULL;
  for (int at = before[goal]; at != start; at = before[at]) {
    PascalPlace place;
    const int x = at % kPascalMapWidth, y = at / kPascalMapWidth;
    if (PascalPlaces_Route(from_x, from_y, x, y, way, 4, true) >= 0 && PascalPlaces_At(x, y, &place) &&
        PascalPlaces_Route(from_x, from_y, before[at] % kPascalMapWidth, before[at] / kPascalMapWidth, way, 4,
                           true) < 0)
      return PascalMap_Legend(place.kind) ? PascalMap_Legend(place.kind) : place.kind == kPascalPlace_Door
          ? "A guarded door" : "Somebody";
  }
  return NULL;
}

/* What is under the cursor, and how far it is; `length` is that of the way, or -1, and then `none` says so. */
static void Info(PascalPaint *p, float x, float bottom, float w, const char *what, int length, const char *elsewhere,
                 const char *none, const char *obstacle) {
  enum { kHeight = 56 };
  char text[96] = "";
  const float y = bottom - kHeight;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, kHeight, PascalTheme_Edge());
  if (!s_book.can_go) snprintf(text, sizeof(text), "%s", elsewhere);
  else if (length < 0 && obstacle) snprintf(text, sizeof(text), "In the way: %s", obstacle);
  else if (length < 0) snprintf(text, sizeof(text), "%s", none);
  else if (length == 0) snprintf(text, sizeof(text), "You are here");
  else if (!g_pascal_config.auto_walk) snprintf(text, sizeof(text), "%d step%s away", length, length == 1 ? "" : "s");
  else snprintf(text, sizeof(text), "%d step%s  \xC2\xB7  %s: go there", length, length == 1 ? "" : "s", s_pad
                ? s_accept : "Enter");
  Tell("%s%s%s", what ? what : "", what && *what ? ", " : "", text);
  const float used = PascalPaint_TextWidth(p, kPascalFace_Text, 27, text);
  PascalPaint_Text(p, kPascalFace_Text, 27, x + w - 20, y + 11, kPascalAlign_Right, s_book.can_go && length > 0
                   ? PascalTheme_Good() : PascalTheme_Dim(), text);
  if (what && *what) PascalPaint_TextFit(p, kPascalFace_Strong, 29, x + 20, y + 9, w - used - 70, kPascalAlign_Left,
                                         PascalTheme_Text(), what);
}

static void DrawCityMap(PascalFrame *f, float x, float y, float w, float h) {
  static const uint32_t kInk[] = {0, 0xFF5B5636, 0xFF6E727C, 0xFF8A7A58, 0xFF4A4636, 0xFF3C5590, 0xFF9AA39A,
                                  0xFFEBE08A, 0xFF5B5636};
  enum { kMost = 160 };
  static PascalEntrance entrance[kMost];
  static Box box[2 * kMost + 1];
  int boxes = 0;
  PascalPaint *p = &f->paint;
  int left, top, right, bottom, hx, hy;
  PascalCity_Bounds(&left, &top, &right, &bottom);
  PascalCity_Here(&hx, &hy);
  const float cell = fminf(w / (float)(right - left + 1), h / (float)(bottom - top + 1));
  const float ox = x + (w - cell * (float)(right - left + 1)) / 2, oy = y + (h - cell * (float)(bottom - top + 1)) / 2;
  for (int j = top; j <= bottom; j++)
    for (int i = left; i <= right; i++) {
      const PascalCityKind kind = PascalCity_Tile(i, j).kind;
      const uint32_t ink = kind == kPascalCity_Entrance ? kInk[kPascalCity_Buildings] : kInk[kind];
      if (ink) PascalPaint_Fill(p, ox + (float)(i - left) * cell, oy + (float)(j - top) * cell, cell + 0.4f,
                                cell + 0.4f, ink);
    }
  const int count = PascalCity_Entrances(entrance, kMost);
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  const float dot = fmaxf(cell * 0.6f, 5);
  for (int i = 0; i < count; i++) {
    const PascalEntrance *e = &entrance[i];
    if (!e->visited || !e->open) continue;
    const float ex = ox + ((float)(e->x - left) + 0.5f) * cell, ey = oy + ((float)(e->y - top) + 0.5f) * cell;
    PascalIcon_Draw(p, kPascalIcon_Entrance, ex, ey, 30, 0xFFEBE08A);
    box[boxes++] = (Box){ex - dot, ey - dot, 2 * dot, 2 * dot, NULL};
  }
  for (int i = 0; goal && i < goal->place_count; i++)
    if (goal->places[i].city)
      PascalIcon_Draw(p, kPascalIcon_Quest, ox + ((float)(goal->places[i].x - left) + 0.5f) * cell,
                      oy + ((float)(goal->places[i].y - top) + 0.5f) * cell, 30, PascalTheme_Gold());
  const float mx = ox + ((float)(hx - left) + 0.5f) * cell, my = oy + ((float)(hy - top) + 0.5f) * cell;
  /* inside, the game does not say where in the city that is */
  const bool outside = f->page->screen == kPascalScreen_City;
  if (outside) box[boxes++] = (Box){mx - 10, my - 10, 20, 20, NULL};
  s_book.left = left, s_book.top = top, s_book.right = right, s_book.bottom = bottom, s_book.can_go = outside;
  s_book.marks = 0;
  for (int i = 0; i < count; i++) if (entrance[i].visited && entrance[i].open) AddMark(entrance[i].x, entrance[i].y);
  for (int i = 0; goal && i < goal->place_count; i++) if (goal->places[i].city) AddMark(goal->places[i].x,
          goal->places[i].y);
  if (!s_book.pointing) { /* from inside, on the quest if it leads here: its mark is the last */
    const int last = s_book.marks - 1;
    s_book.px = outside ? hx : last >= 0 ? s_book.mark[last].x : (left + right) / 2;
    s_book.py = outside ? hy : last >= 0 ? s_book.mark[last].y : (top + bottom) / 2;
  }
  for (int i = 0; i < count; i++)
    if (entrance[i].visited && entrance[i].open)
      Name(p, box, &boxes, 2 * kMost + 1, ox + ((float)(entrance[i].x - left) + 0.5f) * cell,
           oy + ((float)(entrance[i].y - top) + 0.5f) * cell,
           dot + 7, 0xFFFFFFFF, entrance[i].name);
  if (outside) PascalIcon_Draw(p, kPascalIcon_Here, mx, my, 30, 0xFF3C9CFF);
  if (!s_book.pointing) return;
  Cursor(p, ox + (float)(s_book.px - left) * cell, oy + (float)(s_book.py - top) * cell, cell);
  const char *name = NULL;
  for (int i = 0; i < count; i++)
    if (entrance[i].x == s_book.px && entrance[i].y == s_book.py && entrance[i].visited) name = entrance[i].name;
  static uint8_t way[1024];
  static int from_x, from_y, to_x = -1, to_y, length;
  if (outside && (s_book.work_out || from_x != hx || from_y != hy || to_x != s_book.px || to_y != s_book.py)) {
    s_book.work_out = false;
    from_x = hx, from_y = hy, to_x = s_book.px, to_y = s_book.py;
    length = PascalCity_Route(hx, hy, to_x, to_y, way, sizeof(way));
  }
  Info(p, x, y + h + 64, w, name ? name : PascalCity_District(s_book.px, s_book.py), length, "You are not in the city",
       "No street leads there from here", NULL);
}

static void MapPage(PascalFrame *f, float x, float y, float w, float h) {
  enum { kMaxFloors = 64, kSide = 400, kLongest = 1024 };
  PascalPaint *p = &f->paint;
  int floors[kMaxFloors], known[kMaxFloors], count = 0, hx = -1, hy = -1;
  const bool inside = PascalPlaces_Here(&hx, &hy);
  PascalUi_Box(p, kPascalBox_Inset, x, y, kSide, h, PascalTheme_Edge());
  PascalUi_Box(p, kPascalBox_Inset, x + kSide + 16, y, w - kSide - 16, h, PascalTheme_Edge());
  /* the line below tells about the cursor */
  const float mx = x + kSide + 16 + 12, my = y + 12, mw = w - kSide - 16 - 24, mh = h - 24 - 64;
  const int all = s_book.area != kPascalNoArea ? PascalPlaces_Floors(s_book.area, floors, kMaxFloors) : 0;
  for (int i = 0; i < all; i++)
    if (PascalPlaces_AreaVisited(floors[i])) known[count++] = floors[i];
  /* The city comes last in the list. */
  int *row = &s_book.row[kTab_Map];
  for (int i = 0; i < count && *row < 0; i++) if (known[i] == s_book.area) *row = i;
  if (*row < 0 && !inside) *row = count;
  enum { kShown = 9 };
  const int rows = count + 1 + s_book.others, first = Scroll(kTab_Map, rows, kShown);
  float line = y + 20;
  if (count) PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + kPad, line, kSide - 2 * kPad, kPascalAlign_Left,
                                 PascalTheme_Gold(), PascalPlaces_AreaName(s_book.area));
  line += count ? 52 : 0;
  for (int i = first; i < rows && i < first + kShown; i++, line += kRow) {
    char text[64] = "City";
    const int one = i < count ? known[i] : i > count ? s_book.other[i - count - 1] : kPascalNoArea;
    if (i == *row) Bar(p, x + kPad, line, kSide - 2 * kPad, kRow - 4);
    if (one != kPascalNoArea) PascalPlaces_FloorLabel(one, text, sizeof(text));
    if (i == *row) Tell("%s%s%s%s", one != kPascalNoArea ? PascalPlaces_AreaName(one) : "", one != kPascalNoArea ? ", "
                        : "", text, (i < count ? inside && one == PascalPlaces_Area(hx, hy) : i == count && !inside)
                        ? ", you are here" : "");
    if (i > count) {
      PascalPaint_Text(p, kPascalFace_Text, 25, x + kSide - kPad, line + 6, kPascalAlign_Right,
                       PascalTheme_RowInk(i == *row, PascalTheme_Dim()), text);
      PascalPaint_TextFit(p, kPascalFace_Text, 27, x + kPad, line + 4, kSide - 2 * kPad - 60, kPascalAlign_Left,
                          PascalTheme_RowInk(i == *row, PascalTheme_Dim()), PascalPlaces_AreaName(one));
      continue;
    }
    PascalPaint_Text(p, kPascalFace_Text, 30, x + kPad, line + 2, kPascalAlign_Left, PascalTheme_Text(), text);
    if (i < count ? inside && known[i] == PascalPlaces_Area(hx, hy) : !inside)
      PascalPaint_Text(p, kPascalFace_Text, 22, x + kSide - kPad, line + 8, kPascalAlign_Right, PascalTheme_Gold(),
                       "you are here");
  }
  char keys[80];
  if (s_book.pointing) snprintf(keys, sizeof(keys), "%s: next mark   %s: back", s_pad ? "Shoulders" : "Q, E", s_pad
                                ? s_back : "Esc");
  else snprintf(keys, sizeof(keys), "%s: point at the map", s_pad ? s_accept : "Enter");
  PascalPaint_Text(p, kPascalFace_Text, 22, x + kPad, y + h - 40, kPascalAlign_Left, PascalTheme_Dim(), keys);
  s_book.right = -1, s_book.left = 0; /* nothing to point at, until there is */
  if (*row == count) {
    DrawCityMap(f, mx, my, mw, mh);
    return;
  }
  const int area = *row < count ? known[*row] : s_book.other[*row - count - 1];
  Legend(p, area, x + kPad, line + 24, y + h - 80);
  int left, top, right, bottom, l = 999, t = 999, r = -1, b = -1;
  if (!PascalPlaces_AreaBounds(area, &left, &top, &right, &bottom)) return;
  for (int j = top; j <= bottom; j++)
    for (int i = left; i <= right; i++)
      if (PascalPlaces_Area(i, j) == area && PascalPlaces_Visited(i, j))
        l = i < l ? i : l, r = i > r ? i : r, t = j < t ? j : t, b = j > b ? j : b;
  if (r < 0) return;
  const float cell = fminf(fminf(mw / (float)(r - l + 3), mh / (float)(b - t + 3)), 60);
  const bool here = inside && PascalPlaces_Area(hx, hy) == area;
  const PascalMapView view = {.area = area, .x = mx, .y = my, .w = mw, .h = mh, .cell = cell,
                              .center_x = (float)(l + r + 1) / 2, .center_y = (float)(t + b + 1) / 2,
                              .here_x = here ? hx : -1, .here_y = hy, .facing = f->state.facing};
  s_book.left = l - 1, s_book.top = t - 1, s_book.right = r + 1, s_book.bottom = b + 1, s_book.can_go = here;
  s_book.marks = 0;
  const PascalJournalEntry *goal = g_pascal_config.journal ? PascalJournal_Current() : NULL;
  bool chosen = false; /* a cursor not in use yet waits on the goal, or else where the party is */
  if (!s_book.pointing) s_book.px = here ? hx : (l + r) / 2, s_book.py = here ? hy : (t + b) / 2;
  for (int i = 0; goal && i < goal->place_count; i++) {
    const PascalJournalPlace *g = &goal->places[i];
    if (g->city || PascalPlaces_Area(g->x, g->y) != area || g->x < l - 1 || g->x > r + 1 || g->y < t - 1 ||
        g->y > b + 1) continue;
    AddMark(g->x, g->y);
    if (!s_book.pointing && !chosen) s_book.px = g->x, s_book.py = g->y, chosen = true;
  }
  for (int j = t; j <= b; j++)
    for (int i = l; i <= r; i++) {
      PascalPlace place;
      if (PascalPlaces_Area(i, j) == area && PascalPlaces_Visited(i, j) && PascalPlaces_At(i, j, &place) &&
          PascalMap_Legend(place.kind)) AddMark(i, j);
    }
  if (!s_book.pointing) {
    PascalMap_DrawFloor(p, &view);
    return;
  }
  static uint8_t way[kLongest], way_x[kLongest], way_y[kLongest];
  static int from_x, from_y, to_x = -1, to_y, length;
  static const char *obstacle;
  if (here && (s_book.work_out || from_x != hx || from_y != hy || to_x != s_book.px || to_y != s_book.py)) {
    s_book.work_out = false;
    static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    from_x = hx, from_y = hy, to_x = s_book.px, to_y = s_book.py;
    length = PascalPlaces_Route(hx, hy, to_x, to_y, way, kLongest, true);
    obstacle = length < 0 && PascalPlaces_Visited(to_x, to_y) ? Obstacle(hx, hy, to_x, to_y) : NULL;
    for (int i = 0, at_x = hx, at_y = hy; i < length && i < kLongest; i++) {
      at_x += kStep[way[i] & 3][0], at_y += kStep[way[i] & 3][1];
      way_x[i] = (uint8_t)at_x, way_y[i] = (uint8_t)at_y;
    }
  }
  PascalMapView shown = view;
  if (here && length > 0 && g_pascal_config.auto_walk) shown.route = way_x, shown.route_y = way_y,
      shown.route_length = length < kLongest ? length
      : kLongest;
  PascalMap_DrawFloor(p, &shown);
  Cursor(p, mx + mw / 2 + ((float)s_book.px - view.center_x) * cell,
         my + mh / 2 + ((float)s_book.py - view.center_y) * cell, cell);
  const char *what = NULL;
  PascalPlace place;
  if (PascalPlaces_Visited(s_book.px, s_book.py) && PascalPlaces_Area(s_book.px, s_book.py) == area)
    what = PascalPlaces_At(s_book.px, s_book.py, &place) ? PascalMap_Legend(place.kind) : NULL;
  for (int i = 0; goal && i < goal->place_count; i++)
    if (!goal->places[i].city && goal->places[i].x == s_book.px && goal->places[i].y == s_book.py) what = goal->title;
  Info(p, mx, y + h - 8, mw, what, length, "You are not on this floor",
       PascalPlaces_Visited(s_book.px, s_book.py) ? "No known way" : "Not explored yet", obstacle);
}

typedef enum Goal { kGoal_Open, kGoal_Side, kGoal_Done } Goal;

static void GoalMark(PascalPaint *p, Goal goal, float x, float y) {
  PascalIcon_Draw(p, goal == kGoal_Done ? kPascalIcon_Done : goal == kGoal_Side ? kPascalIcon_SideQuest
                  : kPascalIcon_Quest, x, y, 22, goal == kGoal_Done ? PascalTheme_Good() : goal == kGoal_Side
                  ? PascalTheme_Law() : PascalTheme_Gold());
}

/* What the marks before the goals mean. */
static void GoalKey(PascalPaint *p, float x, float y, float w) {
  static const char *const kWords[] = {"To do", "Optional", "Done"};
  PascalPaint_Fill(p, x, y, w, 1.5f, PascalTheme_Edge());
  for (int i = kGoal_Open; i <= kGoal_Done; i++) {
    const float at = x + w * (float)i / 3;
    GoalMark(p, (Goal)i, at + 10, y + 32);
    PascalPaint_Text(p, kPascalFace_Text, 25, at + 30, y + 16, kPascalAlign_Left, PascalTheme_Dim(), kWords[i]);
  }
}

static void GoalsPage(PascalFrame *f, float x, float y, float w, float h) {
  static PascalJournalEntry entry[kPascalJournalMax];
  PascalPaint *p = &f->paint;
  int order[kPascalJournalMax], n = 0;
  const int count = PascalJournal_Read(entry, kPascalJournalMax);
  const float left = w * 0.44f, rx = x + left + 16, rw = w - left - 16;
  PascalUi_Box(p, kPascalBox_Inset, x, y, left, h, PascalTheme_Edge());
  PascalUi_Box(p, kPascalBox_Inset, rx, y, rw, h, PascalTheme_Edge());
  /* What is open first, then what is done, the latest first. */
  for (int i = 0; i < count; i++) if (!entry[i].done && entry[i].current) order[n++] = i;
  for (int i = 0; i < count; i++) if (!entry[i].done && !entry[i].current) order[n++] = i;
  for (int i = count - 1; i >= 0; i--) if (entry[i].done) order[n++] = i;
  if (!n) {
    Empty(p, x, y, left, "Nothing to do yet.");
    return;
  }
  enum { kKey = 58 };
  GoalKey(p, x + kPad, y + h - kKey, left - 2 * kPad);
  const int room = (int)((h - 40 - kKey) / kRow), first = Scroll(kTab_Goals, n, room), chosen = s_book.row[kTab_Goals];
  float line = y + 20;
  for (int i = first; i < n && i < first + room; i++, line += kRow) {
    const PascalJournalEntry *e = &entry[order[i]];
    if (i == chosen) Bar(p, x + kPad, line, left - 2 * kPad, kRow - 4);
    GoalMark(p, e->done ? kGoal_Done : e->side ? kGoal_Side : kGoal_Open, x + kPad + 10, line + 21);
    PascalPaint_TextFit(p, kPascalFace_Text, 30, x + kPad + 34, line + 2, left - 2 * kPad - 34, kPascalAlign_Left,
                        e->done ? PascalTheme_RowInk(i == chosen, PascalTheme_Dim()) : PascalTheme_Text(), e->title);
  }
  const PascalJournalEntry *e = &entry[order[chosen]];
  PascalPaint_TextFit(p, kPascalFace_Strong, 40, rx + kPad, y + 20, rw - 2 * kPad, kPascalAlign_Left,
                      PascalTheme_Gold(),
                      e->title);
  char text[96];
  snprintf(text, sizeof(text), "%s%s", e->chapter ? e->chapter : "", e->done ? "  \xC2\xB7  done" : e->side
           ? "  \xC2\xB7  can be left undone" : "");
  PascalPaint_Text(p, kPascalFace_Text, 25, rx + kPad, y + 74, kPascalAlign_Left, PascalTheme_Dim(), text);
  Tell("%s%s. %s", e->title, e->done ? ", done" : e->side ? ", optional" : "", e->text);
  float at = y + 124;
  at += PascalPaint_Paragraph(p, kPascalFace_Text, 31, rx + kPad, at, rw - 2 * kPad, PascalTheme_Text(), e->text, -1,
                              true) + 24;
  if (e->place_count) {
    PascalPaint_Text(p, kPascalFace_Strong, 27, rx + kPad, at, kPascalAlign_Left, PascalTheme_Gold(),
                     e->done ? "Where it was" : "Where to go");
    at += 44;
  }
  for (int i = 0; i < e->place_count; i++, at += 40) {
    const PascalJournalPlace *g = &e->places[i];
    const char *name = g->city ? PascalCity_District(g->x, g->y) : PascalPlaces_NameAt(g->x, g->y);
    if (!name || !*name) continue;
    char floor_text[16] = "";
    if (!g->city) PascalPlaces_FloorLabel(PascalPlaces_Area(g->x, g->y), floor_text, sizeof(floor_text));
    snprintf(text, sizeof(text), "%s%s%s%s", g->city ? "In the city: " : "", name, *floor_text ? ", " : "", floor_text);
    GoalMark(p, e->done ? kGoal_Done : e->side ? kGoal_Side : kGoal_Open, rx + kPad + 11, at + 20);
    PascalPaint_Text(p, kPascalFace_Text, 27, rx + kPad + 30, at, kPascalAlign_Left, PascalTheme_Dim(), text);
  }
}

static void LogPage(PascalFrame *f, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  const int count = PascalLog_Count();
  if (!count) {
    Empty(p, x, y, w, "Nothing has been said since the game was started.");
    return;
  }
  int *row = &s_book.row[kTab_Log];
  /* The newest line is at the bottom; going up goes back in time. */
  if (*row > 0) *row = 0;
  if (*row < 1 - count) *row = 1 - count;
  Tell("%s", PascalLog_Line(-*row));
  float bottom = y + h - 24;
  const float inner = fminf(w - 2 * kPad, 1300);
  for (int i = -*row; i < count; i++) {
    const char *text = PascalLog_Line(i);
    const float tall = PascalPaint_Paragraph(p, kPascalFace_Text, 30, 0, 0, inner, 0, text, -1, false) + 10;
    if (bottom - tall < y + 14) break;
    bottom -= tall;
    PascalPaint_Paragraph(p, kPascalFace_Text, 30, x + kPad, bottom, inner, text[strlen(text) - 1] == ':'
                          ? PascalTheme_Gold()
                          : PascalTheme_Text(),
                          text, -1, true);
  }
}

/* In the order that is set. What is the same there goes by level, then by number. */
static int ByOrder(const void *a, const void *b) {
  const int m = *(const int *)a, n = *(const int *)b, order = g_pascal_config.demon_order;
  PascalDemon x, y;
  PascalDemon_Read(m, &x), PascalDemon_Read(n, &y);
  if (order == kPascalOrder_Name) {
    const char *first = PascalScript_NameOf(kPascalThing_Demon, m);
    const char *second = PascalScript_NameOf(kPascalThing_Demon, n);
    const int by = SDL_strcasecmp(first ? first : "?", second ? second : "?");
    if (by) return by;
  } else if (order == kPascalOrder_Race && x.race != y.race) {
    return x.race - y.race;
  }
  return x.level != y.level ? x.level - y.level : m - n;
}

enum { kWords = 112 }; /* the column of the headings under a demon */

/* Where it is met: each name once, with its floors behind it. */
static float Homes(PascalPaint *p, int demon, float x, float y, float w) {
  enum { kMost = 24, kLines = 5 };
  PascalHome home[kMost];
  char line[kLines][120];
  const char *name[kLines];
  int lines = 0;
  const int count = PascalDemon_Homes(demon, home, kMost);
  for (int i = 0; i < count; i++) {
    const char *place = home[i].city ? PascalCity_District(home[i].x, home[i].y) : PascalPlaces_AreaName(home[i].area);
    char floor_text[16] = "";
    if (!place || !*place) continue;
    if (!home[i].city) PascalPlaces_FloorLabel(home[i].area, floor_text, sizeof(floor_text));
    int k = 0;
    while (k < lines && strcmp(name[k], place)) k++;
    if (k == kLines) continue;
    if (k == lines) name[lines++] = place, snprintf(line[k], sizeof(line[k]), "%s%s", home[i].city ? "Streets of "
                                                    : "", place);
    const size_t used = strlen(line[k]);
    if (*floor_text && !strstr(line[k], floor_text)) snprintf(line[k] + used, sizeof(line[k]) - used, " %s",
                                                              floor_text);
  }
  if (lines) PascalPaint_Text(p, kPascalFace_Strong, 25, x, y, kPascalAlign_Left, PascalTheme_Gold(), "Met in");
  for (int i = 0; i < lines; i++, y += 32)
    PascalPaint_TextFit(p, kPascalFace_Text, 25, x + kWords, y, w - kWords, kPascalAlign_Left, PascalTheme_Text(),
                        line[i]);
  return y;
}

static int AtHand(const PascalFusionPair *pair) {
  return 2 * (PascalDemon_Owned(pair->a) + PascalDemon_Owned(pair->b)) + PascalDemon_Known(pair->a)
      + PascalDemon_Known(pair->b);
}

static int ByReach(const void *a, const void *b) {
  const PascalFusionPair *x = a, *y = b;
  const int near = AtHand(y) - AtHand(x);
  return near ? near : x->levels - y->levels;
}

/* What makes it, first what the party has. */
static void Recipes(PascalPaint *p, int demon, float x, float y, float bottom) {
  enum { kMost = 1024 };
  static PascalFusionPair pair[kMost];
  static int made_of = -1, made_at = -1, count;
  if (made_of != demon || made_at != snes_frame_counter) {
    made_of = demon, made_at = snes_frame_counter, count = PascalFusion_Recipes(demon, pair, kMost);
    qsort(pair, (size_t)count, sizeof(*pair), ByReach);
  }
  if (!count || y + 32 > bottom) return;
  PascalPaint_Text(p, kPascalFace_Strong, 25, x, y, kPascalAlign_Left, PascalTheme_Gold(), "Made of");
  for (int i = 0; i < count && y + 32 <= bottom; i++, y += 32) {
    const int part[2] = {pair[i].a, pair[i].b};
    float at = x + kWords;
    if (i + 1 < count && y + 64 > bottom) {
      char text[48];
      snprintf(text, sizeof(text), "and %d more ways", count - i);
      PascalPaint_Text(p, kPascalFace_Text, 25, at, y, kPascalAlign_Left, PascalTheme_Dim(), text);
      return;
    }
    for (int k = 0; k < 2; k++) {
      const char *name = PascalScript_NameOf(kPascalThing_Demon, part[k]);
      const uint32_t ink = PascalDemon_Owned(part[k]) ? PascalTheme_Gold() : PascalDemon_Known(part[k])
          ? PascalTheme_Text()
          : PascalTheme_Dim();
      if (k) at += PascalPaint_Text(p, kPascalFace_Text, 25, at, y, kPascalAlign_Left, PascalTheme_Dim(), "  +  ");
      at += PascalPaint_Text(p, kPascalFace_Text, 25, at, y, kPascalAlign_Left, ink, name ? name : "?");
    }
  }
}

/* The demon as battles show it, in the corner that ends at `right`. All at one size, so that small ones look small.
 * Returns the height, and in `width` how much room it takes. */
static float Picture(PascalPaint *p, int demon, float right, float y, float most, float *width) {
  enum { kEdge = 20, kTall = 320 };
  *width = 0;
  /* Every dot the same number of pixels. */
  int dot = (int)lroundf(kTall * p->scale / kPascalPictureHeight);
  const int widest = (int)((most - 2 * kEdge) * p->scale / kPascalPictureWidth);
  if (dot > widest) dot = widest;
  const uint32_t time = g_pascal_config.less_flashing ? 0 : (uint32_t)((uint64_t)SDL_GetTicks() * 60 / 1000);
  const uint32_t *picture = PascalPicture_Demon(demon, time);
  if (dot < 1 || !picture) return 0;
  const float w = (float)(dot * kPascalPictureWidth) / p->scale, h = (float)(dot * kPascalPictureHeight) / p->scale;
  const float x = right - w - 2 * kEdge;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w + 2 * kEdge, h + 2 * kEdge, PascalTheme_Edge());
  /* The box is black, and so are the outlines of the demons. */
  PascalPaint_Fill(p, x + kEdge / 2, y + kEdge / 2, w + kEdge, h + kEdge, 0xFF1C2A3A);
  PascalPaint_Sprite(p, picture, kPascalPictureWidth, kPascalPictureWidth, kPascalPictureHeight, x + kEdge, y + kEdge,
                     w, h, 1);
  *width = w + 2 * kEdge;
  return h + 2 * kEdge;
}

float PascalUi_DemonPage(PascalPaint *p, int demon, bool all, float x, float y, float w) {
  float beside;
  const float below = Picture(p, demon, x + w + 6, y, w * 0.34f, &beside);
  return fmaxf(below, PascalUi_DemonSheet(p, demon, false, all, x, y, w - (beside > 0 ? beside + 8 : 0)));
}

static void DemonsPage(PascalFrame *f, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  static int list[PASCAL_DEMON_COUNT];
  int count = 0;
  for (int i = 0; i < PASCAL_DEMON_COUNT; i++) {
    PascalDemon d;
    if ((g_pascal_config.enemy_info == kPascalTell_All || PascalDemon_OnRecord(i)) && PascalDemon_Read(i, &d))
      list[count++] = i;
  }
  qsort(list, (size_t)count, sizeof(*list), ByOrder);
  for (int i = 0; s_book.resort && i < count; i++)
    if (list[i] == s_book.demon) s_book.row[kTab_Demons] = i;
  s_book.resort = false;
  const float left = w * 0.36f, rx = x + left + 16, rw = w - left - 16;
  PascalUi_Box(p, kPascalBox_Inset, x, y, left, h, PascalTheme_Edge());
  PascalUi_Box(p, kPascalBox_Inset, rx, y, rw, h, PascalTheme_Edge());
  if (!count) {
    Empty(p, x, y, left,
          "Demons are written down here once they are in your party, or were beaten while the Devil Analyzer was on.");
    return;
  }
  enum { kHeading = 46 };
  static const char *const kOrders[kPascalOrderCount] = {"race", "name", "level"};
  const int room = (int)((h - 40 - kHeading) / kRow), first = Scroll(kTab_Demons, count, room);
  const int chosen = s_book.row[kTab_Demons], order = g_pascal_config.demon_order;
  float line = y + 20 + kHeading;
  char text[128];
  snprintf(text, sizeof(text), "Sorted by %s", kOrders[order]);
  PascalPaint_Text(p, kPascalFace_Strong, 24, x + kPad, y + 18, kPascalAlign_Left, PascalTheme_Gold(), text);
  snprintf(text, sizeof(text), "%s: sort by %s", s_pad ? s_accept : "Enter", kOrders[(order + 1) % kPascalOrderCount]);
  PascalPaint_Text(p, kPascalFace_Text, 22, x + left - kPad, y + 20, kPascalAlign_Right, PascalTheme_Dim(), text);
  for (int i = first; i < count && i < first + room; i++, line += kRow) {
    PascalDemon d;
    PascalDemon_Read(list[i], &d);
    if (i == chosen) Bar(p, x + kPad, line, left - 2 * kPad, kRow - 4);
    const char *name = PascalScript_NameOf(kPascalThing_Demon, list[i]),
        *race = PascalScript_NameOf(kPascalThing_Class, d.race);
    if (i == chosen) Tell("%s, %s, level %d%s. Sorted by %s", name ? name : "?", race ? race : "", d.level,
                          PascalDemon_Owned(list[i]) ? ", in your party" : "", kOrders[order]);
    PascalPaint_TextFit(p, kPascalFace_Text, 24, x + kPad, line + 6, left * 0.3f, kPascalAlign_Left,
                        PascalTheme_RowInk(i == chosen, PascalTheme_Dim()), race ? race : "");
    PascalPaint_TextFit(p, kPascalFace_Strong, 29, x + kPad + left * 0.32f, line + 2, left * 0.44f, kPascalAlign_Left,
                        PascalDemon_Owned(list[i]) ? PascalTheme_Gold() : PascalTheme_Text(), name ? name : "?");
    snprintf(text, sizeof(text), "%d", d.level);
    PascalPaint_Text(p, kPascalFace_Text, 26, x + left - kPad, line + 5, kPascalAlign_Right,
                     PascalTheme_RowInk(i == chosen, PascalTheme_Dim()), text);
  }
  const int demon = s_book.demon = list[chosen];
  float at = y + 20 + PascalUi_DemonPage(p, demon, false, rx + kPad, y + 20, rw - 2 * kPad) + 16;
  at = Homes(p, demon, rx + kPad, at, rw - 2 * kPad);
  Recipes(p, demon, rx + kPad, at + 8, y + h - 24);
}

static void FusionPage(PascalFrame *f, float x, float y, float w, float h) {
  static PascalFusionPlan plan[256];
  static int count, made_at = -1;
  PascalPaint *p = &f->paint;
  /* the game stands still */
  if (made_at != snes_frame_counter) count = PascalFusion_Plan(plan, 256), made_at = snes_frame_counter;
  const float left = w * 0.5f, rx = x + left + 16, rw = w - left - 16;
  PascalUi_Box(p, kPascalBox_Inset, x, y, left, h, PascalTheme_Edge());
  PascalUi_Box(p, kPascalBox_Inset, rx, y, rw, h, PascalTheme_Edge());
  if (!count) {
    Empty(p, x, y, left, "Two demons are needed for a fusion. What yours could make is listed here.");
    return;
  }
  const int room = (int)((h - 40) / kRow), first = Scroll(kTab_Fusion, count, room), chosen = s_book.row[kTab_Fusion];
  float line = y + 20;
  char text[160];
  for (int i = first; i < count && i < first + room; i++, line += kRow) {
    const PascalFusionPlan *n = &plan[i];
    const char *name = PascalScript_NameOf(kPascalThing_Demon, n->result.demon);
    if (i == chosen) Bar(p, x + kPad, line, left - 2 * kPad, kRow - 4);
    snprintf(text, sizeof(text), "%d", n->result.level);
    PascalPaint_Text(p, kPascalFace_Text, 26, x + kPad + 34, line + 5, kPascalAlign_Right,
                     PascalTheme_RowInk(i == chosen, PascalTheme_Dim()), text);
    PascalPaint_TextFit(p, kPascalFace_Strong, 29, x + kPad + 52, line + 2, left * 0.34f, kPascalAlign_Left,
                        n->result.allowed ? PascalTheme_Text()
                            : PascalTheme_RowInk(i == chosen, PascalTheme_Dim()),
                        name ? name : "?");
    int used = 0;
    for (int k = 0; k < 3 && n->demons[k] >= 0; k++) {
      const char *part = n->demons[k] == PASCAL_FUSION_DOG ? "Pascal"
          : PascalScript_NameOf(kPascalThing_Demon, n->demons[k]);
      used += snprintf(text + used, sizeof(text) - (size_t)used, "%s%s", k ? " + " : "", part ? part : "?");
      if (used >= (int)sizeof(text)) break;
    }
    if (i == chosen) Tell("%s, level %d, from %s", name ? name : "?", n->result.level, text);
    PascalPaint_TextFit(p, kPascalFace_Text, 24, x + kPad + 70 + left * 0.34f, line + 6, left * 0.66f - 2 * kPad - 72,
                        kPascalAlign_Left, PascalTheme_RowInk(i == chosen, PascalTheme_Dim()), text);
  }
  const PascalFusionPlan *n = &plan[chosen];
  const float at = y + 20 + PascalUi_DemonPage(p, n->result.demon, g_pascal_config.fusion_results == kPascalTell_All,
                                               rx + kPad, y + 20, rw - 2 * kPad) + 16;
  const char *note = n->result.too_strong ? "Your level is too low for it." : n->result.twin ? "You have one already."
                     : n->result.opposed ? "It stands against you and cannot be called." : NULL;
  if (!note) return;
  PascalPaint_Text(p, kPascalFace_Strong, 27, rx + kPad, at, kPascalAlign_Left, PascalTheme_Bad(), note);
  const size_t told = strlen(s_row);
  snprintf(s_row + told, sizeof(s_row) - told, ". %s", note);
}

void PascalBook_Draw(PascalFrame *f) {
  if (!s_book.open) return;
  *s_row = 0;
  PascalPaint *p = &f->paint;
  char help[64];
  snprintf(help, sizeof(help), "%s: page    %s: close", s_pad ? "Shoulders" : "Q, E", s_pad ? s_back : "Esc");
  p->fade = 1;
  PascalUi_Ground(p, 0, 0, p->width, p->height);
  float x = 40;
  for (int i = 0; i < kTabCount; i++) {
    enum { kTab = 200 };
    if (!Offered((Tab)i)) continue;
    PascalUi_Box(p, i == (int)s_book.tab ? kPascalBox_Chosen : kPascalBox_Button, x, 28, kTab, 56, 0);
    PascalPaint_TextFit(p, kPascalFace_Strong, 34, x + kTab / 2.0f, 37, kTab - 24, kPascalAlign_Center,
                        PascalTheme_Text(), kNames[i]);
    x += kTab + 14;
  }
  PascalPaint_Text(p, kPascalFace_Text, 24, p->width - 40, 36, kPascalAlign_Right, PascalTheme_Dim(), help);
  const float top = 112, h = p->height - top - 28, w = p->width - 80;
  switch (s_book.tab) {
    case kTab_Map: MapPage(f, 40, top, w, h); break;
    case kTab_Goals: GoalsPage(f, 40, top, w, h); break;
    case kTab_Log: LogPage(f, 40, top, w, h); break;
    case kTab_Demons: DemonsPage(f, 40, top, w, h); break;
    default: FusionPage(f, 40, top, w, h); break;
  }
  Speak();
}
