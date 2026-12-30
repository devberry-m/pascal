#include "ui/controls.h"

#include <stdlib.h>
#include <string.h>

#include "common/launcher_ini.h"
#include "config.h"
#include "config/runtime_config.h"
#include "desktop/host_main.h"
#include "keybinds.h"
#include "sdl_compat.h"
#include "ui/menu_pad.h"

enum { kPlay = 1, kPages = 2, kAlways = kPlay | kPages }; /* where it does something */
typedef enum Kind { kGame, kOwn, kHost } Kind;

#define BUTTON(b) (SDL_CONTROLLER_BUTTON_##b + 1)
#define SELECT(b) (BUTTON(b) | kPascalButton_WithSelect)
#define KEY(k) SDL_SCANCODE_##k

typedef struct Row {
  const char *name;    /* in pascal.ini, before "Key" or "Button", and in texts */
  const char *heading;
  const char *label, *help;
  uint8_t kind, where;
  uint16_t command;    /* of the host */
  uint16_t first[kPascalDeviceCount]; /* as it was at first */
} Row;

static const char kWalkHelp[] = "Walks, turns and moves the cursor. On a controller, the left stick works as well.",
                  kHoldHelp[] = "The game runs faster while you hold this. Music keeps its tempo.",
                  kToggleHelp[] = "Press once for this speed and again for normal speed. Music keeps its tempo.";

#define SLOT(kind, n, k, held) \
  {#kind "State" #n, NULL, #kind " state " #n, NULL, kHost, kPlay, kKeys_##kind + n - 1, {KEY(k) | (held), 0}}
#define SLOTS(kind, held) \
  SLOT(kind, 1, F1, held), SLOT(kind, 2, F2, held), SLOT(kind, 3, F3, held), SLOT(kind, 4, F4, held), \
  SLOT(kind, 5, F5, held), SLOT(kind, 6, F6, held), SLOT(kind, 7, F7, held), SLOT(kind, 8, F8, held), \
  SLOT(kind, 9, F9, held), SLOT(kind, 10, F10, held)

static const Row kRows[kPascalActionCount] = {
  /* The commands of these are the places in the line "Controls" of config.ini. */
  {"Up", "Game buttons", "Up", kWalkHelp, kGame, kAlways, 0,
   {KEY(UP), BUTTON(DPAD_UP)}},
  {"Down", NULL, "Down", kWalkHelp, kGame, kAlways, 1,
   {KEY(DOWN), BUTTON(DPAD_DOWN)}},
  {"Left", NULL, "Left", kWalkHelp, kGame, kAlways, 2,
   {KEY(LEFT), BUTTON(DPAD_LEFT)}},
  {"Right", NULL, "Right", kWalkHelp, kGame, kAlways, 3,
   {KEY(RIGHT), BUTTON(DPAD_RIGHT)}},
  {"Confirm", NULL, "Confirm (A)", "The A button of the Super Famicom. Confirms, talks and opens the menu.", kGame,
   kAlways, 6, {KEY(X), BUTTON(A)}},
  {"Cancel", NULL, "Cancel (B)", "The B button of the Super Famicom. Goes back.", kGame, kAlways, 7,
   {KEY(Z), BUTTON(B)}},
  {"X", NULL, "X", "The X button of the Super Famicom.", kGame, kPlay, 8, {KEY(S), BUTTON(Y)}},
  {"Y", NULL, "Y", "The Y button of the Super Famicom.", kGame, kPlay, 9, {KEY(A), BUTTON(X)}},
  {"L", NULL, "L", "The L button of the Super Famicom. Turns to the previous character or page.", kGame, kPlay, 10,
   {KEY(C), BUTTON(LEFTSHOULDER)}},
  {"R", NULL, "R", "The R button of the Super Famicom. Turns to the next character or page.", kGame, kPlay, 11,
   {KEY(V), BUTTON(RIGHTSHOULDER)}},
  {"Start", NULL, "Start", "The Start button of the Super Famicom.", kGame, kPlay, 5, {KEY(RETURN), BUTTON(START)}},
  {"Select", NULL, "Select", "The Select button of the Super Famicom. On a controller, Select can also be held "
   "together with another button.", kGame, kPlay, 4, {KEY(RSHIFT), BUTTON(BACK)}},

  {"SpeedHold15", "Speed", "Hold for 1.5x speed", kHoldHelp, kOwn, kPlay, 0, {0, 0}},
  {"SpeedHold", NULL, "Hold for 2x speed", kHoldHelp, kOwn, kPlay, 0, {0, 0}},
  {"SpeedHold3", NULL, "Hold for 3x speed", kHoldHelp, kOwn, kPlay, 0, {0, 0}},
  {"SpeedToggle15", NULL, "Toggle 1.5x speed", kToggleHelp, kOwn, kPlay, 0, {0, 0}},
  {"SpeedToggle", NULL, "Toggle 2x speed", kToggleHelp, kOwn, kPlay, 0, {0, 0}},
  {"SpeedToggle3", NULL, "Toggle 3x speed", kToggleHelp, kOwn, kPlay, 0, {0, 0}},
  {"FastForward", NULL, "Hold to fast-forward", "Runs the game as fast as your computer can while you hold it.", kHost,
   kPlay, kKeys_Turbo, {KEY(TAB), 0}},

  {"Settings", "Shortcuts", "Settings", "Opens and closes the settings. This always has a key and a button. The Guide "
   "button works as well.", kOwn, kAlways, 0, {KEY(ESCAPE), BUTTON(RIGHTSTICK)}},
  {"Database", NULL, "Database", "Opens and closes the database. Widescreen only.", kOwn, kAlways, 0,
   {KEY(B), kPascalButton_RightTrigger}},
  {"Map", NULL, "Map", "Opens and closes the map. Needs Area map.", kOwn, kAlways, 0,
   {KEY(N), kPascalButton_LeftTrigger}},
  {"Minimap", NULL, "Show minimap", "Shows or hides the minimap. Needs Area map.", kOwn, kPlay, 0, {KEY(M), 0}},
  {"Heal", NULL, "Quick heal", "Heals the party with its own spells. Needs Quick healing.", kOwn, kPlay, 0,
   {KEY(D), BUTTON(LEFTSTICK)}},
  {"Walk", NULL, "Resume auto-walk", "Goes on to the place you last chose on the map. Needs Auto-walk.", kOwn, kPlay, 0,
   {KEY(G), 0}},
  {"Language", NULL, "Switch language", "Switches between Japanese and the translation.", kOwn, kPlay, 0, {KEY(T), 0}},
  {"StatusBar", NULL, "Show status bar", "Shows or hides the status bar. Not for Widescreen, which always shows it.",
   kOwn, kPlay, 0, {KEY(H), 0}},
  {"Screenshot", NULL, "Screenshot", "Saves a picture in the captures folder.", kOwn, kAlways, 0,
   {KEY(I), SELECT(LEFTSHOULDER)}},
  {"Video", NULL, "Record video", "Starts and stops a video in the captures folder. Needs ffmpeg.", kOwn, kAlways, 0,
   {KEY(O), SELECT(LEFTSTICK)}},

  {"PreviousPage", "Settings and database", "Previous tab", "Turns to the previous tab, or to the previous marker on "
   "the map.", kOwn, kPages, 0, {KEY(Q), BUTTON(LEFTSHOULDER)}},
  {"NextPage", NULL, "Next tab", "Turns to the next tab, or to the next marker on the map.", kOwn, kPages, 0,
   {KEY(E), BUTTON(RIGHTSHOULDER)}},

  {"SaveStates", "System", "Save state menu", "Opens the save states.", kHost, kPlay, kKeys_SaveStateMenu,
   {KEY(F11), SELECT(RIGHTSHOULDER)}},
  {"Rewind", NULL, "Rewind", "Goes back by up to six seconds.", kHost, kPlay, kKeys_Rewind,
   {KEY(F12), SELECT(RIGHTSTICK)}},
  {"Pause", NULL, "Pause", "Stops the game until you press it again.", kHost, kPlay, kKeys_PauseDimmed, {KEY(P), 0}},
  {"Fullscreen", NULL, "Fullscreen", "Switches between a window and the whole screen.", kHost, kAlways,
   kKeys_Fullscreen, {KEY(RETURN) | kPascalKey_Alt, 0}},
  {"VolumeUp", NULL, "Volume up", "Makes the game louder.", kHost, kPlay, kKeys_VolumeUp, {KEY(KP_PLUS), 0}},
  {"VolumeDown", NULL, "Volume down", "Makes the game quieter.", kHost, kPlay, kKeys_VolumeDown, {KEY(KP_MINUS), 0}},
  {"ShowFps", NULL, "Show FPS", "Shows how many pictures per second you see.", kHost, kPlay, kKeys_DisplayPerf,
   {KEY(F), 0}},
  {"Restart", NULL, "Restart game", "Goes back to the title screen at once. What you have not saved is lost.", kHost,
   kPlay, kKeys_Reset, {KEY(R) | kPascalKey_Ctrl, 0}},
  {"WindowBigger", NULL, "Larger window", "Makes the window larger.", kHost, kPlay, kKeys_WindowBigger,
   {KEY(UP) | kPascalKey_Ctrl, 0}},
  {"WindowSmaller", NULL, "Smaller window", "Makes the window smaller.", kHost, kPlay, kKeys_WindowSmaller,
   {KEY(DOWN) | kPascalKey_Ctrl, 0}},
  SLOTS(Load, 0),
  SLOTS(Save, kPascalKey_Shift),

  {"PrintScreen", NULL, NULL, NULL, kHost, kAlways, kKeys_Screenshot, {KEY(PRINTSCREEN), 0}},
  {"PausePlain", NULL, NULL, NULL, kHost, kPlay, kKeys_Pause, {KEY(P) | kPascalKey_Shift, 0}},
  {"Renderer", NULL, NULL, NULL, kHost, kPlay, kKeys_ToggleRenderer, {KEY(R), 0}},
  {"Widescreen", NULL, NULL, NULL, kHost, kPlay, kKeys_ToggleWidescreen, {KEY(W) | kPascalKey_Alt, 0}},
};

static int s_now[kPascalActionCount][kPascalDeviceCount];
static int s_kept[kPascalActionCount][kPascalDeviceCount]; /* what pascal.ini has and 1, or 0 for as it was at first */
static bool s_read;

/* ---- As it was at first ---- */

/* Letters are meant by what is printed on them, which on some keyboards are other places than on an American one. */
int PascalControls_First(PascalAction action, PascalDevice device) {
  const int first = kRows[action].first[device], key = first & kPascalKey_Plain;
  if (device == kPascalDevice_Controller || kRows[action].kind == kGame || key < SDL_SCANCODE_A || key > SDL_SCANCODE_Z)
    return first;
  const int here = (int)snesrecomp_sdl_scancode_from_key((SDL_Keycode)('a' + key - SDL_SCANCODE_A));
  return here > 0 ? here | (first & ~kPascalKey_Plain) : first;
}

static bool KeptInOurFile(PascalAction action, PascalDevice device) {
  return kRows[action].kind == kOwn || (kRows[action].kind == kHost && device == kPascalDevice_Controller);
}

/* ---- Names ---- */

static SDL_Keycode CodeOf(int key) {
#if SNESRECOMP_SDL3
  return SDL_GetKeyFromScancode((SDL_Scancode)(key & kPascalKey_Plain), SDL_KMOD_NONE, false);
#else
  return SDL_GetKeyFromScancode((SDL_Scancode)(key & kPascalKey_Plain));
#endif
}

/* config.ini ends a line at the first of these and a name at the second. The host takes the last two, with Shift, for
 * the keys that it once had for the volume. */
static const struct { char name[8]; int code; } kNamed[] = {
  {"Hash", '#'}, {"Comma", ','}, {"Equals", '='}, {"Minus", '-'}};

int PascalControls_KeyNamed(const char *name) {
  for (size_t i = 0; i < sizeof(kNamed) / sizeof(*kNamed); i++)
    if (!SDL_strcasecmp(name, kNamed[i].name)) return kNamed[i].code;
  return SDLK_UNKNOWN;
}

static const char *Held(int key, const char *plus, char *out, size_t size) {
  out[0] = '\0';
  if (key & kPascalKey_Ctrl) snprintf(out, size, "Ctrl%s", plus);
  if (key & kPascalKey_Alt) snprintf(out + strlen(out), size - strlen(out), "Alt%s", plus);
  if (key & kPascalKey_Shift) snprintf(out + strlen(out), size - strlen(out), "Shift%s", plus);
  return out;
}

/* As config.ini has it. False if the host could not read it back. */
static bool HostName(int key, char *out, size_t size) {
  char held[32];
  const SDL_Keycode code = CodeOf(key);
  const char *name = SDL_GetKeyName(code);
  for (size_t i = 0; i < sizeof(kNamed) / sizeof(*kNamed); i++) if (code == kNamed[i].code) name = kNamed[i].name;
  if (!key) name = "None";
  else if (!name || !name[0] || code & ~(SDL_Keycode)(SDLK_SCANCODE_MASK | 0x1FF) ||
           (SDL_GetKeyFromName(name) != code && PascalControls_KeyNamed(name) != (int)code)) return false;
  snprintf(out, size, "%s%s", Held(key, "+", held, sizeof(held)), name);
  return true;
}

const char *PascalControls_NameOf(PascalDevice device, int value) {
  enum { kAtATime = 4 };
  static char text[kAtATime][64];
  static int at;
  char held[32];
  if (device == kPascalDevice_Controller) return PascalMenuPad_NameOf(value);
  const int plain = value & kPascalKey_Plain;
  char *out = text[at++ % kAtATime];
  if (plain >= SDL_SCANCODE_COUNT) { /* the launcher takes these too */
    snprintf(out, sizeof(text[0]), "Mouse %d", plain - SDL_SCANCODE_COUNT);
    return out;
  }
  /* Some are better known by another name, or would look like something to do. */
  static const struct { uint16_t key; char name[16]; } kKnown[] = {
    {KEY(ESCAPE), "Esc"}, {KEY(RETURN), "Enter"}, {KEY(UP), "Up arrow"}, {KEY(DOWN), "Down arrow"},
    {KEY(LEFT), "Left arrow"}, {KEY(RIGHT), "Right arrow"}, {KEY(PRINTSCREEN), "Print Screen"}};
  const char *name = SDL_GetKeyName(CodeOf(value));
  if (!name || !name[0]) name = SDL_GetScancodeName((SDL_Scancode)plain);
  for (size_t i = 0; i < sizeof(kKnown) / sizeof(*kKnown); i++) if (plain == kKnown[i].key) name = kKnown[i].name;
  snprintf(out, sizeof(text[0]), "%s%s", Held(value, " + ", held, sizeof(held)),
           name && name[0] ? name : "Unnamed key");
  return out;
}

const char *PascalControls_Name(PascalAction action) {
  const PascalDevice device = PascalMenuPad_IsThere() ? kPascalDevice_Controller : kPascalDevice_Keyboard;
  const int value = PascalControls_Get(action, device);
  return value ? PascalControls_NameOf(device, value) : NULL;
}

const char *PascalControls_Say(PascalAction action) {
  static char text[64];
  const char *name = PascalControls_Name(action);
  if (name) return name;
  for (int device = 0; device < kPascalDeviceCount; device++)
    if (PascalControls_Get(action, (PascalDevice)device))
      return PascalControls_NameOf((PascalDevice)device, PascalControls_Get(action, (PascalDevice)device));
  snprintf(text, sizeof(text), "the %s key", kRows[action].label);
  return text;
}

const char *PascalControls_OnPage(PascalAction action) {
  if (!PascalMenuPad_IsThere() && action == kPascalAction_Confirm) return "Enter";
  if (!PascalMenuPad_IsThere() && action == kPascalAction_Cancel) return "Esc";
  const char *name = PascalControls_Name(action);
  if (name || !PascalMenuPad_IsThere()) return name ? name : "";
  const int usual = kRows[action].first[kPascalDevice_Controller];
  return PascalControls_ForButton(usual, true) == action ? PascalMenuPad_NameOf(usual) : "";
}

const char *PascalControls_Turning(void) {
  static char text[80];
  const char *previous = PascalControls_OnPage(kPascalAction_Previous), *next = PascalControls_OnPage(kPascalAction_Next);
  snprintf(text, sizeof(text), "%s%s%s", previous, *previous && *next ? ", " : "", next);
  return text;
}

static PascalAction Named(const char *name, size_t length) {
  for (int a = 0; a < kPascalActionCount; a++)
    if (strlen(kRows[a].name) == length && !strncmp(kRows[a].name, name, length)) return (PascalAction)a;
  return kPascalAction_None;
}

const char *PascalControls_Fill(const char *text) {
  static char out[640];
  size_t used = 0;
  if (!text || !strchr(text, '{')) return text;
  while (*text && used + 1 < sizeof(out)) {
    const char *end = *text == '{' ? strchr(text, '}') : NULL;
    const PascalAction action = end ? Named(text + 1, (size_t)(end - text - 1)) : kPascalAction_None;
    if (action == kPascalAction_None) {
      out[used++] = *text++;
      continue;
    }
    const int more = snprintf(out + used, sizeof(out) - used, "%s", PascalControls_Say(action));
    used = used + (size_t)more < sizeof(out) ? used + (size_t)more : sizeof(out) - 1;
    text = end + 1;
  }
  out[used] = '\0';
  return out;
}

/* ---- What does what ---- */

int PascalControls_Get(PascalAction action, PascalDevice device) {
  if (!s_read) PascalControls_Read();
  return action > kPascalAction_None && action < kPascalActionCount ? s_now[action][device] : 0;
}

bool PascalControls_IsGame(PascalAction action) {
  return action > kPascalAction_None && action < kPascalActionCount && kRows[action].kind == kGame;
}

bool PascalControls_IsHold(PascalAction action) {
  return (action >= kPascalAction_Hold15 && action <= kPascalAction_Hold3) || action == kPascalAction_FastForward;
}

int PascalControls_HostCommand(PascalAction action) {
  return action > kPascalAction_None && action < kPascalActionCount && kRows[action].kind == kHost
      ? kRows[action].command : 0;
}

bool PascalControls_IsModifier(int key) {
  return (key & kPascalKey_Plain) >= SDL_SCANCODE_LCTRL && (key & kPascalKey_Plain) <= SDL_SCANCODE_RGUI;
}

static int HeldNow(int mod) {
  return (mod & KMOD_SHIFT ? kPascalKey_Shift : 0) | (mod & KMOD_CTRL ? kPascalKey_Ctrl : 0) |
      (mod & KMOD_ALT ? kPascalKey_Alt : 0);
}

int PascalControls_KeyOf(const union SDL_Event *event) {
#if SNESRECOMP_SDL3
  int key = (int)event->key.scancode;
#else
  int key = (int)event->key.keysym.scancode;
#endif
  const int mod = (int)SNESRECOMP_SDL_EVENT_MOD(*event);
  if (key <= 0) key = (int)snesrecomp_sdl_scancode_from_key(SNESRECOMP_SDL_EVENT_KEY(*event));
  if (key <= 0 || key >= SDL_SCANCODE_COUNT) return 0;
  if (PascalControls_IsModifier(key)) return key;
  return mod & KMOD_GUI ? 0 : key | HeldNow(mod);
}

/* The game's own buttons come first, then ours, then what the host does. */
static PascalAction Find(PascalDevice device, int value, int where) {
  static const Kind kOrder[] = {kGame, kOwn, kHost};
  if (!s_read) PascalControls_Read();
  for (int k = 0; value && k < 3; k++)
    for (int a = 0; a < kPascalActionCount; a++)
      if (kRows[a].kind == kOrder[k] && s_now[a][device] == value && kRows[a].where & where) return (PascalAction)a;
  return kPascalAction_None;
}

/* These always work in the settings and on the pages, so that nobody is locked out. */
static PascalAction Fixed(int key) {
  switch (key) {
    case KEY(UP): return kPascalAction_Up;
    case KEY(DOWN): return kPascalAction_Down;
    case KEY(LEFT): return kPascalAction_Left;
    case KEY(RIGHT): return kPascalAction_Right;
    case KEY(RETURN): case KEY(KP_ENTER): case KEY(SPACE): return kPascalAction_Confirm;
    case KEY(ESCAPE): return kPascalAction_Cancel;
    default: return kPascalAction_None;
  }
}

PascalAction PascalControls_ForKey(int key, bool pages) {
  const PascalAction fixed = pages ? Fixed(key & ~kPascalKey_Shift) : kPascalAction_None;
  if (fixed != kPascalAction_None) return fixed;
  const PascalAction action = Find(kPascalDevice_Keyboard, key, pages ? kPages : kPlay);
  /* Shift does not matter where it has no meaning of its own. */
  return action == kPascalAction_None && key & kPascalKey_Shift
      ? Find(kPascalDevice_Keyboard, key & ~kPascalKey_Shift, pages ? kPages : kPlay) : action;
}

PascalAction PascalControls_ForButton(int button, bool pages) {
  const int plain = button & ~kPascalButton_WithSelect;
  if (plain == BUTTON(GUIDE)) return kPascalAction_Settings;
  PascalAction action = Find(kPascalDevice_Controller, button, pages ? kPages : kPlay);
  if (action == kPascalAction_None) action = Find(kPascalDevice_Controller, plain, pages ? kPages : kPlay);
  if (action != kPascalAction_None) return action;
  switch (plain) {
    case BUTTON(MISC1): return kPascalAction_Screenshot; /* "Share" on many controllers */
    case BUTTON(DPAD_UP): return pages ? kPascalAction_Up : action;
    case BUTTON(DPAD_DOWN): return pages ? kPascalAction_Down : action;
    case BUTTON(DPAD_LEFT): return pages ? kPascalAction_Left : action;
    case BUTTON(DPAD_RIGHT): return pages ? kPascalAction_Right : action;
    case BUTTON(A): return pages ? kPascalAction_Confirm : action;
    case BUTTON(B): return pages ? kPascalAction_Cancel : action;
    default: return action;
  }
}

PascalAction PascalControls_ForTouch(int button, bool pages) {
  const int plain = button & ~kPascalButton_WithSelect;
  if (plain == BUTTON(GUIDE)) return kPascalAction_Settings;
  for (int held = button; ; held = plain) {
    for (int a = 0; a < kPascalActionCount; a++)
      if (kRows[a].first[kPascalDevice_Controller] == held && kRows[a].where & (pages ? kPages : kPlay))
        return (PascalAction)a;
    if (held == plain) return kPascalAction_None;
  }
}

bool PascalControls_KeyIsDown(PascalAction action) {
  const int key = PascalControls_Get(action, kPascalDevice_Keyboard), plain = key & kPascalKey_Plain;
  int count = 0;
  const uint8_t *keys = (const uint8_t *)SDL_GetKeyboardState(&count); /* bool in SDL 3 */
  return plain && plain < count && keys[plain] && !(key & ~kPascalKey_Plain & ~HeldNow((int)SDL_GetModState()));
}

/* ---- Files ---- */

static const uint8_t kKeybind[] = {8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7}; /* the order of keybinds.h */
static bool s_keys_new, s_pad_new, s_line_new[kPascalActionCount];

static bool Overlap(PascalAction a, PascalAction b) { return (kRows[a].where & kRows[b].where) != 0; }

/* Another action that has this too, where both could be meant. */
static PascalAction Rival(PascalAction action, PascalDevice device, int value, PascalAction after) {
  for (int a = after + 1; value && a < kPascalActionCount; a++)
    if (a != (int)action && s_now[a][device] == value && Overlap(action, (PascalAction)a)) return (PascalAction)a;
  return kPascalAction_None;
}

/* The settings can always be opened, on a controller without a Guide button as well. */
static void KeepSettings(void) {
  static const uint16_t kButtons[] = {BUTTON(RIGHTSTICK), SELECT(START), SELECT(X), SELECT(Y), SELECT(A), SELECT(B)};
  const PascalAction it = kPascalAction_Settings;
  if (!s_now[it][kPascalDevice_Keyboard]) s_now[it][kPascalDevice_Keyboard] = KEY(ESCAPE);
  /* The launcher and the files let Esc be chosen for something else too. */
  if (s_now[it][kPascalDevice_Keyboard] == KEY(ESCAPE))
    for (int a = 0; a < kPascalActionCount; a++)
      if (a != it && s_now[a][kPascalDevice_Keyboard] == KEY(ESCAPE)) s_now[a][kPascalDevice_Keyboard] = 0;
  for (size_t i = 0; !s_now[it][kPascalDevice_Controller] && i < sizeof(kButtons) / sizeof(*kButtons); i++)
    if (Rival(it, kPascalDevice_Controller, kButtons[i], kPascalAction_None) == kPascalAction_None)
      s_now[it][kPascalDevice_Controller] = kButtons[i];
}

static void ReadKeys(void) {
  for (int a = 0; a < kPascalActionCount; a++) {
    if (kRows[a].kind == kGame) s_now[a][0] = (int)keybinds_get_button(1, kKeybind[a]);
    else if (kRows[a].kind == kHost) s_now[a][0] = 0;
  }
  for (int held = 0; held < 8; held++)
    for (int key = 1; key < SDL_SCANCODE_COUNT; key++) {
      const SDL_Keycode code = CodeOf(key);
      const int mod = (held & 1 ? KMOD_LSHIFT : 0) | (held & 2 ? KMOD_LCTRL : 0) | (held & 4 ? KMOD_LALT : 0);
      const int command = code && !(held && PascalControls_IsModifier(key))
          ? FindCmdForSdlKey(code, (SDL_Keymod)mod) : 0;
      for (int a = 0; command && a < kPascalActionCount; a++)
        if (kRows[a].kind == kHost && kRows[a].command == command && !s_now[a][0]) s_now[a][0] = key | HeldNow(mod);
    }
}

static void ReadButtons(void) {
  for (int a = 0; kRows[a].kind == kGame; a++) {
    s_now[a][1] = 0;
    for (int button = kPascalButton_RightTrigger; button > 0; button--)
      if (PascalMenuPad_HostCommand(button) == kKeys_Controls + kRows[a].command) s_now[a][1] = button;
  }
}

void PascalControls_Read(void) {
  s_read = true;
  ReadKeys();
  ReadButtons();
  for (int a = 0; a < kPascalActionCount; a++)
    for (int d = 0; d < kPascalDeviceCount; d++)
      if (KeptInOurFile((PascalAction)a, (PascalDevice)d))
        s_now[a][d] = s_kept[a][d] ? s_kept[a][d] - 1 : PascalControls_First((PascalAction)a, (PascalDevice)d);
  /* The settings leave nothing in the files that has two uses. If something has, then a choice comes before what only was
   * there at first, and of two choices the one made elsewhere, as in the launcher, is newer. The game's own come before
   * all others. */
  for (int a = 0; a < kPascalActionCount; a++)
    for (int d = 0; d < kPascalDeviceCount; d++) {
      const PascalAction it = (PascalAction)a;
      const PascalDevice device = (PascalDevice)d;
      if (!KeptInOurFile(it, device)) continue;
      PascalAction rival = Rival(it, device, s_now[a][d], kPascalAction_None);
      for (; rival != kPascalAction_None && s_kept[a][d]; rival = Rival(it, device, s_now[a][d], rival)) {
        if (KeptInOurFile(rival, device)) continue;
        if (kRows[rival].kind == kGame || PascalControls_IsChanged(rival, device)) break;
        s_now[rival][d] = 0, s_line_new[rival] = true;
      }
      if (rival != kPascalAction_None ||
          (device == kPascalDevice_Controller && PascalMenuPad_HostCommand(s_now[a][d]) > kKeys_Controls_Last))
        s_now[a][d] = 0;
    }
  KeepSettings();
}

bool PascalControls_Restore(const char *name, int value) {
  static const char *const kEnds[] = {"Key", "Button"};
  static const int kMost[] = {8191, 255};
  for (int d = 0; d < kPascalDeviceCount; d++) {
    const size_t length = strlen(name), end = strlen(kEnds[d]);
    if (length <= end || strcmp(name + length - end, kEnds[d])) continue;
    const PascalAction action = Named(name, length - end);
    if (action == kPascalAction_None || !KeptInOurFile(action, (PascalDevice)d)) return false;
    s_kept[action][d] = value < 0 || value > kMost[d] ? 0 : value + 1;
    s_read = false;
    return true;
  }
  return false;
}

bool PascalControls_Write(FILE *f) {
  bool ok = true;
  for (int a = 0; a < kPascalActionCount; a++) {
    if (s_kept[a][0]) ok &= fprintf(f, "%sKey = %d\n", kRows[a].name, s_kept[a][0] - 1) >= 0;
    if (s_kept[a][1]) ok &= fprintf(f, "%sButton = %d\n", kRows[a].name, s_kept[a][1] - 1) >= 0;
  }
  return ok;
}

static void Set(PascalAction action, PascalDevice device, int value) {
  s_now[action][device] = value;
  if (KeptInOurFile(action, device)) s_kept[action][device] = value == PascalControls_First(action, device) ? 0 : value + 1;
  else if (device == kPascalDevice_Controller) s_pad_new = true;
  else if (kRows[action].kind == kHost) s_line_new[action] = true;
  else keybinds_set_button(1, kKeybind[action], (SDL_Scancode)value), s_keys_new = true;
}

/* A line of config.ini has one key, or those of ten slots. */
static void WriteLine(PascalAction from, PascalAction to, const char *name) {
  char line[640] = "", key[64];
  for (int a = from; a <= (int)to; a++) {
    if (!HostName(s_now[a][0], key, sizeof(key))) snprintf(key, sizeof(key), "None");
    snprintf(line + strlen(line), sizeof(line) - strlen(line), "%s%s", a > (int)from ? ", " : "", key);
  }
  launcher_ini_kv_write(snesrecomp_desktop_config_path(), "KeyMap", name, line);
}

static bool WriteLines(void) {
  static const struct { PascalAction from, to; const char *name; } kLines[] = {
    {kPascalAction_FastForward, kPascalAction_FastForward, "Turbo"},
    {kPascalAction_SaveStates, kPascalAction_SaveStates, "SaveStateMenu"},
    {kPascalAction_Rewind, kPascalAction_Rewind, "Rewind"},
    {kPascalAction_Pause, kPascalAction_Pause, "PauseDimmed"},
    {kPascalAction_Fullscreen, kPascalAction_Fullscreen, "Fullscreen"},
    {kPascalAction_VolumeUp, kPascalAction_VolumeUp, "VolumeUp"},
    {kPascalAction_VolumeDown, kPascalAction_VolumeDown, "VolumeDown"},
    {kPascalAction_Fps, kPascalAction_Fps, "DisplayPerf"},
    {kPascalAction_Restart, kPascalAction_Restart, "Reset"},
    {kPascalAction_Bigger, kPascalAction_Bigger, "WindowBigger"},
    {kPascalAction_Smaller, kPascalAction_Smaller, "WindowSmaller"},
    {kPascalAction_Load, kPascalAction_LoadLast, "Load"},
    {kPascalAction_Save, kPascalAction_SaveLast, "Save"},
    {kPascalAction_HostScreenshot, kPascalAction_HostScreenshot, "Screenshot"},
    {kPascalAction_HostPause, kPascalAction_HostPause, "Pause"},
    {kPascalAction_HostRenderer, kPascalAction_HostRenderer, "ToggleRenderer"},
    {kPascalAction_HostWide, kPascalAction_HostWide, "ToggleWidescreen"}};
  bool any = false;
  for (size_t i = 0; i < sizeof(kLines) / sizeof(*kLines); i++) {
    bool changed = false;
    for (int a = kLines[i].from; a <= (int)kLines[i].to; a++) changed |= s_line_new[a], s_line_new[a] = false;
    if (changed) WriteLine(kLines[i].from, kLines[i].to, kLines[i].name);
    any |= changed;
  }
  return any;
}

static void WritePad(void) {
  enum { kButtons = 12 };
  const char *names[kButtons] = {0};
  char line[160] = "";
  for (int a = 0; kRows[a].kind == kGame; a++) names[kRows[a].command] = PascalMenuPad_HostName(s_now[a][1]);
  for (int i = 0; i < kButtons; i++)
    snprintf(line + strlen(line), sizeof(line) - strlen(line), "%s%s", i ? ", " : "", names[i] ? names[i] : "");
  launcher_ini_kv_write(snesrecomp_desktop_config_path(), "GamepadMap", "Controls", line);
}

/* What the host keeps is written and read back at once. Ours is saved with the settings. */
static void Store(void) {
  if (s_keys_new) keybinds_save();
  if (s_pad_new) WritePad(), ConfigReloadGamepadMap(snesrecomp_desktop_config_path());
  if (WriteLines()) ConfigReloadKeyMap(snesrecomp_desktop_config_path());
  s_keys_new = s_pad_new = false;
}

/* ---- In the settings ---- */

static struct { bool asks; PascalAction action; PascalDevice device; char note[160]; } s_question;

const char *PascalControls_Label(PascalAction action) { return kRows[action].label; }

const char *PascalControls_Help(PascalAction action) {
  if (action >= kPascalAction_Load && action <= kPascalAction_LoadLast) return "Loads the save state in this slot at once.";
  if (action >= kPascalAction_Save && action <= kPascalAction_SaveLast) return "Saves the game in this slot at once.";
  return kRows[action].help;
}

const char *PascalControls_Heading(PascalAction action) {
  return action == kPascalAction_Load ? "Save states" : kRows[action].heading;
}

bool PascalControls_IsChanged(PascalAction action, PascalDevice device) {
  return PascalControls_Get(action, device) != PascalControls_First(action, device);
}

int PascalControls_Changes(void) {
  int count = 0;
  for (int a = 0; a < kPascalAction_Shown; a++)
    for (int d = 0; d < kPascalDeviceCount; d++) count += PascalControls_IsChanged((PascalAction)a, (PascalDevice)d);
  return count;
}

void PascalControls_Ask(PascalAction action, PascalDevice device) {
  s_question.asks = true, s_question.note[0] = '\0';
  s_question.action = action, s_question.device = device;
}

void PascalControls_StopAsking(void) { s_question.asks = false; }
bool PascalControls_Asks(void) { return s_question.asks; }
const char *PascalControls_Note(void) { return s_question.note[0] ? s_question.note : NULL; }
void PascalControls_ForgetNote(void) { s_question.note[0] = '\0'; }

static bool Refuse(const char *why) {
  snprintf(s_question.note, sizeof(s_question.note), "%s", why);
  return false;
}

/* Why this action cannot have that, or NULL. */
static const char *Obstacle(PascalAction action, PascalDevice device, int value) {
  char name[64];
  if (device == kPascalDevice_Controller)
    return PascalControls_IsGame(action) && !PascalMenuPad_HostName(value)
        ? "The game itself cannot use this button. Press another one." : NULL;
  if (PascalControls_IsGame(action) ? value > kPascalKey_Plain : (value & kPascalKey_Plain) >= SDL_SCANCODE_COUNT)
    return "This key does not work for this. Press another one.";
  if (value == KEY(ESCAPE) && action != kPascalAction_Settings) return "Esc is only for the settings.";
  if (kRows[action].where == kPages && Fixed(value) != kPascalAction_None)
    return "Arrow keys, Enter and Space already have a use in menus. Press another key.";
  if (kRows[action].kind == kHost && !HostName(value, name, sizeof(name)))
    return "This key does not work for this. Press another one.";
  return NULL;
}

static bool Take(PascalAction action, PascalDevice device, int value) {
  const int before = PascalControls_Get(action, device);
  const char *what = device == kPascalDevice_Controller ? "button" : "key", *obstacle = Obstacle(action, device, value);
  if (obstacle) return Refuse(obstacle); /* and still asks */
  s_question.asks = false, s_question.note[0] = '\0';
  if (value == before) return false;
  Set(action, device, value);
  int left = before;
  for (PascalAction other = kPascalAction_None;
       (other = Rival(action, device, value, other)) != kPascalAction_None;) {
    /* The first one gets what this had, if nobody is in the way there. */
    const bool shown = other < kPascalAction_Shown;
    const bool swap = shown && left && !Obstacle(other, device, left) &&
        Rival(other, device, left, kPascalAction_None) == kPascalAction_None;
    Set(other, device, swap ? left : 0);
    if (swap) left = 0;
    if (other == kPascalAction_Settings) {
      KeepSettings();
      Set(other, device, s_now[other][device]);
    }
    if (!shown) continue;
    char taken[64];
    snprintf(taken, sizeof(taken), "%s", PascalControls_NameOf(device, value));
    if (s_now[other][device]) snprintf(s_question.note, sizeof(s_question.note), "%s was used for %s, which now has %s.",
                                       taken, kRows[other].label, PascalControls_NameOf(device, s_now[other][device]));
    else snprintf(s_question.note, sizeof(s_question.note), "%s was used for %s, which now has no %s.", taken,
                  kRows[other].label, what);
  }
  Store();
  return true;
}

bool PascalControls_TakeKey(int key) {
  if (!s_question.asks) return false;
  if (s_question.device != kPascalDevice_Keyboard || !key ||
      (key == KEY(ESCAPE) && s_question.action != kPascalAction_Settings)) {
    s_question.asks = !key && s_question.device == kPascalDevice_Keyboard;
    return false;
  }
  return Take(s_question.action, kPascalDevice_Keyboard, PascalControls_IsGame(s_question.action)
              ? key & kPascalKey_Plain : key);
}

bool PascalControls_TakeButton(int button) {
  if (!s_question.asks) return false;
  if (s_question.device != kPascalDevice_Controller || (button & ~kPascalButton_WithSelect) == BUTTON(GUIDE)) {
    s_question.asks = false;
    return false;
  }
  return Take(s_question.action, kPascalDevice_Controller, PascalControls_IsGame(s_question.action)
              ? button & ~kPascalButton_WithSelect : button);
}

bool PascalControls_Remove(PascalAction action, PascalDevice device) {
  s_question.asks = false, s_question.note[0] = '\0';
  if (action == kPascalAction_Settings) return Refuse("The settings always need one. You can choose another.");
  if (!PascalControls_Get(action, device)) return false;
  Set(action, device, 0);
  Store();
  return true;
}

void PascalControls_Reset(void) {
  s_question.asks = false, s_question.note[0] = '\0';
  g_pascal_config.pad_layout = 0;
  for (int a = 0; a < kPascalActionCount; a++)
    for (int d = 0; d < kPascalDeviceCount; d++) {
      const int first = PascalControls_First((PascalAction)a, (PascalDevice)d);
      if (PascalControls_Get((PascalAction)a, (PascalDevice)d) != first || KeptInOurFile((PascalAction)a, (PascalDevice)d))
        Set((PascalAction)a, (PascalDevice)d, first);
    }
  s_pad_new = true; /* the layout may have changed */
  Store();
  PascalControls_Read();
}

void PascalControls_LayoutChanged(void) {
  if (!s_read) return;
  for (int a = 0; a < kPascalActionCount; a++) {
    const int button = s_now[a][1], plain = button & ~kPascalButton_WithSelect;
    if (!KeptInOurFile((PascalAction)a, kPascalDevice_Controller) || (plain != BUTTON(A) && plain != BUTTON(B))) continue;
    Set((PascalAction)a, kPascalDevice_Controller, (plain == BUTTON(A) ? BUTTON(B) : BUTTON(A)) | (button - plain));
  }
  ReadButtons();
}
