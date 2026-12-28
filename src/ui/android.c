/* The game's side of the Android app (android/): the lower screen of a handheld with two, the touch buttons, the
 * choice of a file, and saves that are still there when the system ends the app. */
#include "ui/android.h"

#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "launcher_files.h"
#include "remaster/lower.h"
#include "sdl_compat.h"
#include "ui/second_window.h"
#include "ui/settings_menu.h"

static SDL_Window *s_window;

/* ---- The lower screen ---- */

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER; /* for what the app's own thread hands over */
static ANativeWindow *s_lower;
static _Atomic bool s_lower_there;
static bool s_lower_new;
static struct { float x, y; bool there; } s_tap;

JNIEXPORT void JNICALL Java_pascal_GameActivity_lowerSurface(JNIEnv *env, jclass self, jobject surface) {
  (void)self;
  pthread_mutex_lock(&s_lock);
  if (s_lower) ANativeWindow_release(s_lower);
  s_lower = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
  s_lower_new = true, s_lower_there = s_lower != NULL;
  pthread_mutex_unlock(&s_lock);
}

JNIEXPORT void JNICALL Java_pascal_GameActivity_lowerTap(JNIEnv *env, jclass self, jfloat x, jfloat y) {
  (void)env, (void)self;
  pthread_mutex_lock(&s_lock);
  s_tap.x = x, s_tap.y = y, s_tap.there = true;
  pthread_mutex_unlock(&s_lock);
}

bool PascalSecond_IsThere(void) { return s_lower_there; }

static void DrawLower(void) {
  static unsigned drawn;
  ANativeWindow_Buffer to;
  pthread_mutex_lock(&s_lock);
  if (s_tap.there) PascalLower_Tap(s_tap.x, s_tap.y);
  s_tap.there = false;
  const int width = s_lower ? ANativeWindow_getWidth(s_lower) : 0;
  const int height = s_lower ? ANativeWindow_getHeight(s_lower) : 0;
  const uint32_t *from = width > 0 && height > 0 ? PascalLower_Picture(width, height) : NULL;
  if (from && (s_lower_new || drawn != PascalLower_Drawn()) &&
      !ANativeWindow_setBuffersGeometry(s_lower, width, height, WINDOW_FORMAT_RGBX_8888) &&
      !ANativeWindow_lock(s_lower, &to, NULL)) {
    for (int y = 0; y < height && y < to.height; y++) {
      uint32_t *row = (uint32_t *)to.bits + (size_t)y * (size_t)to.stride;
      for (int x = 0; x < width && x < to.width; x++) {
        const uint32_t c = from[(size_t)y * (size_t)width + (size_t)x];
        row[x] = 0xFF000000u | (c & 0xFF00u) | (c >> 16 & 0xFFu) | (c & 0xFFu) << 16;
      }
    }
    ANativeWindow_unlockAndPost(s_lower);
    drawn = PascalLower_Drawn(), s_lower_new = false;
  }
  pthread_mutex_unlock(&s_lock);
}

/* ---- The touch buttons: a controller for SDL, so that all of the game knows them ---- */

enum { kTriggerLeft = 1 << 24, kTriggerRight = 1 << 25 };
static SDL_Joystick *s_touch;
static _Atomic SDL_JoystickID s_seated, s_used; /* the controller that plays, and another one that wants to */
static _Atomic bool s_touched, s_pads_changed = true;
static bool s_telling; /* the host about a seat: not news to this file */

JNIEXPORT void JNICALL Java_pascal_GameActivity_touched(JNIEnv *env, jclass self) {
  (void)env, (void)self;
  s_touched = true;
}

static void Hold(int held) {
  if (!s_touch) return;
  for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) SDL_SetJoystickVirtualButton(s_touch, i, (held >> i & 1) != 0);
  SDL_SetJoystickVirtualAxis(s_touch, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, held & kTriggerLeft ? 32767 : -32768);
  SDL_SetJoystickVirtualAxis(s_touch, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, held & kTriggerRight ? 32767 : -32768);
}

JNIEXPORT void JNICALL Java_pascal_GameActivity_touchButtons(JNIEnv *env, jclass self, jint held) {
  (void)env, (void)self;
  SDL_LockJoysticks();
  Hold(held);
  SDL_UnlockJoysticks();
}

static bool SDLCALL Watch(void *context, SDL_Event *event) {
  (void)context;
  switch (event->type) {
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      if (event->gbutton.which != s_seated) s_used = event->gbutton.which;
      break;
    case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED:
      if (!s_telling) s_pads_changed = true;
      break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND: RtlWriteSram(); break;
    default: break;
  }
  return true;
}

static void AttachTouch(void) {
  SDL_VirtualJoystickDesc pad;
  SDL_INIT_INTERFACE(&pad);
  pad.type = SDL_JOYSTICK_TYPE_GAMEPAD, pad.name = "Touch buttons";
  pad.naxes = SDL_GAMEPAD_AXIS_COUNT, pad.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  s_seated = SDL_AttachVirtualJoystick(&pad);
  s_touch = SDL_OpenJoystick(s_seated);
  SDL_SetJoystickPlayerIndex(s_touch, 0);
  Hold(0);
}

static void DetachTouch(void) {
  const SDL_JoystickID id = SDL_GetJoystickID(s_touch);
  SDL_CloseJoystick(s_touch);
  SDL_DetachVirtualJoystick(id);
  s_touch = NULL;
}

static void Tell(SDL_EventType type, SDL_JoystickID pad) {
  SDL_Event event = {.type = type};
  event.gdevice.which = pad;
  s_telling = true;
  SDL_PushEvent(&event);
  s_telling = false;
}

bool PascalSecond_ShowsButtons(void) { return s_touch != NULL; }

/* One that nobody has open says nothing, so each that is there is kept open once, whether it has the seat or not. */
static SDL_Gamepad **s_pads;
static int s_pad_count;

static bool IsAmong(SDL_JoystickID id, const SDL_JoystickID *ids, int count) {
  for (int i = 0; i < count; i++) if (ids[i] == id) return true;
  return false;
}

static void KeepPadsOpen(const SDL_JoystickID *ids, int count) {
  for (int i = s_pad_count - 1; i >= 0; i--) {
    if (IsAmong(SDL_GetGamepadID(s_pads[i]), ids, count)) continue;
    SDL_CloseGamepad(s_pads[i]);
    s_pads[i] = s_pads[--s_pad_count];
  }
  if (count <= s_pad_count) return;
  SDL_Gamepad **pads = SDL_realloc(s_pads, (size_t)count * sizeof(*pads));
  if (!pads) return;
  s_pads = pads;
  for (int i = 0; i < count; i++) {
    int k = 0;
    while (k < s_pad_count && SDL_GetGamepadID(s_pads[k]) != ids[i]) k++;
    SDL_Gamepad *pad = k < s_pad_count ? NULL : SDL_OpenGamepad(ids[i]);
    if (pad) s_pads[s_pad_count++] = pad;
  }
}

void PascalAndroid_Stop(void) {
  SDL_RemoveEventWatch(Watch, NULL);
  SDL_LockJoysticks();
  if (s_touch) DetachTouch();
  while (s_pad_count) SDL_CloseGamepad(s_pads[--s_pad_count]);
  SDL_free(s_pads);
  s_pads = NULL;
  SDL_UnlockJoysticks();
}

/* The host makes the first controller player 1 and the next one player 2, whom this game does not have. Some devices
 * also have a controller that is none. So only the one used last has a seat, be it the buttons on the screen. */
static void ChoosePad(void) {
  int count = 0, real = 0;
  if (!s_touched && !s_used && !s_pads_changed) return;
  SDL_JoystickID *pads = SDL_GetGamepads(&count), next = s_touch ? 0 : s_seated;
  bool there = false;
  for (int i = 0; pads && i < count; i++)
    if (!SDL_IsJoystickVirtual(pads[i])) there |= pads[i] == next, pads[real++] = pads[i];
  if (atomic_exchange(&s_pads_changed, false)) {
    static int before;
    KeepPadsOpen(pads, real);
    if (!there || real > before) next = real ? pads[real - 1] : 0;
    before = real;
  }
  const SDL_JoystickID used = atomic_exchange(&s_used, 0);
  if (used && SDL_GetGamepadFromID(used)) next = used;
  if (atomic_exchange(&s_touched, false)) next = 0;
  if (next ? next != s_seated : !s_touch) {
    SDL_LockJoysticks();
    if (s_touch) DetachTouch();
    for (int i = 0; i < real; i++) {
      Tell(SDL_EVENT_GAMEPAD_REMOVED, pads[i]);
      SDL_SetGamepadPlayerIndex(SDL_GetGamepadFromID(pads[i]), pads[i] == next ? 0 : i + 1);
    }
    if (next) Tell(SDL_EVENT_GAMEPAD_ADDED, s_seated = next);
    else AttachTouch();
    SDL_UnlockJoysticks();
    s_pads_changed = false; /* that was this */
  }
  SDL_free(pads);
}

/* ---- With the app ---- */

/* Tells the app what to show beside the picture. */
static void Show(int buttons, bool lower) {
  static int shown = -1;
  const int now = buttons | lower << 8;
  if (now == shown) return;
  JNIEnv *env = SDL_GetAndroidJNIEnv();
  jobject activity = SDL_GetAndroidActivity();
  if (!env || !activity) return;
  jclass type = (*env)->GetObjectClass(env, activity);
  jmethodID show = (*env)->GetMethodID(env, type, "show", "(IZ)V");
  if (show) (*env)->CallVoidMethod(env, activity, show, buttons, (jboolean)lower);
  (*env)->DeleteLocalRef(env, type);
  (*env)->DeleteLocalRef(env, activity);
  shown = now;
}

/* The host writes the saves at the end of the program, but the system may end an app without a word. */
static void KeepSaves(void) {
  enum { kOften = 30 };
  static uint8_t *kept;
  static int age;
  if (!g_sram || g_sram_size <= 0 || ++age < kOften) return;
  age = 0;
  const size_t size = (size_t)g_sram_size;
  if (!kept && (kept = malloc(size))) memcpy(kept, g_sram, size);
  if (!kept || !memcmp(kept, g_sram, size)) return;
  memcpy(kept, g_sram, size);
  RtlWriteSram();
}

void PascalSecond_Attach(struct SDL_Window *window) {
  s_window = window;
  SDL_SetWindowFullscreen(window, true);
  SDL_AddEventWatch(Watch, NULL);
}

/* The host asks with every picture whether there is to be a second window. Here there never is. */
int PascalSecond_View(const uint8_t *field, int width, int height, unsigned index, int drawable_width,
                      int drawable_height, SnesSecondaryView *out) {
  (void)field, (void)width, (void)height, (void)index, (void)drawable_width, (void)drawable_height, (void)out;
  enum { kNone, kAll, kOnlyMenu };
  PascalMenuView menu;
  PascalMenu_View(&menu);
  ChoosePad();
  const int buttons = !s_touch || (PascalMenu_IsOpen() && menu.presets) ? kNone
      : PascalMenu_IsOpen() ? kOnlyMenu : kAll;
  Show(buttons, PascalConfig_IsWide() && g_pascal_config.second_screen);
  DrawLower();
  KeepSaves();
  return 0;
}

bool PascalSecond_HandleEvent(const union SDL_Event *event) {
  (void)event;
  return false;
}

/* ---- The choice of a file ---- */

typedef struct Choice { _Atomic int state; char uri[2048]; } Choice; /* 2: not made yet, else as the launcher has it */

static void SDLCALL Chosen(void *context, const char *const *files, int filter) {
  (void)filter;
  Choice *choice = context;
  if (files && files[0]) SDL_strlcpy(choice->uri, files[0], sizeof(choice->uri));
  choice->state = !files ? -1 : files[0] != NULL;
}

/* The end of a file's name. An address from the system may not have one, and then the first that is asked for has to
 * do: the launcher looks into the file anyway. */
static const char *Ending(const char *uri, const char *const *patterns, int count) {
  const size_t length = strlen(uri);
  for (int i = 0; i < count; i++) {
    const char *end = strrchr(patterns[i], '.');
    if (end && length > strlen(end) && !SDL_strcasecmp(uri + length - strlen(end), end)) return end;
  }
  const char *end = count > 0 ? strrchr(patterns[0], '.') : NULL;
  return end ? end : "";
}

/* The launcher waits for the answer. The file is copied, because the permission to read it ends with the app. */
static int ChooseFile(const char *title, const char *const *patterns, int count, char *path, size_t size) {
  enum { kMostBytes = 64 << 20 };
  static Choice choice;
  (void)title;
  choice.state = 2;
  SDL_ShowOpenFileDialog(Chosen, &choice, NULL, NULL, 0, NULL, false);
  while (choice.state == 2) {
    SDL_PumpEvents();
    SDL_Delay(10);
  }
  if (choice.state != 1) return choice.state;
  size_t length = 0;
  SDL_IOStream *from = SDL_IOFromFile(choice.uri, "rb");
  void *bytes = from && SDL_GetIOSize(from) <= kMostBytes ? SDL_LoadFile_IO(from, &length, false) : NULL;
  if (from) SDL_CloseIO(from);
  const char *folder = getenv("SNESRECOMP_DATA_DIR");
  SDL_snprintf(path, size, "%s/chosen", folder ? folder : ".");
  mkdir(path, 0770);
  SDL_snprintf(path, size, "%s/chosen/file%s", folder ? folder : ".", Ending(choice.uri, patterns, count));
  const bool copied = bytes && SDL_SaveFile(path, bytes, length);
  SDL_free(bytes);
  return copied;
}

void PascalAndroid_Start(void) {
  g_pascal_config.second_screen = getenv("PASCAL_LOWER_SCREEN") != NULL; /* until the player says otherwise */
  launcher_set_android_open_file_picker(ChooseFile);
}
