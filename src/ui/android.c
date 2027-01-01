/* The game's side of the Android app (android/): the lower screen of a handheld with two, the touch buttons, the
 * choice of a file, and saves that are still there when the system ends the app. */
#include "ui/android.h"

#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game_rtl.h"
#include "launcher_files.h"
#include "patches/run.h"
#include "remaster/lower.h"
#include "sdl_compat.h"
#include "ui/second_window.h"
#include "ui/settings_menu.h"

static SDL_Window *s_window;
static _Atomic bool s_save_wanted;

/* ---- The lower screen ---- */

enum { kTapQueue = 8 };
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER; /* for what the app's own thread hands over */
static ANativeWindow *s_lower;
static _Atomic bool s_lower_there;
static bool s_lower_new;
static struct { float x, y; } s_taps[kTapQueue];
static int s_tap_count;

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
  if (s_tap_count < kTapQueue) {
    s_taps[s_tap_count].x = x;
    s_taps[s_tap_count].y = y;
    s_tap_count++;
  }
  pthread_mutex_unlock(&s_lock);
}

bool PascalSecond_IsThere(void) { return s_lower_there; }

static void DrawLower(void) {
  static unsigned drawn;
  static int geom_w, geom_h;
  struct { float x, y; } taps[kTapQueue];
  int tap_n = 0;
  pthread_mutex_lock(&s_lock);
  tap_n = s_tap_count;
  if (tap_n > 0) memcpy(taps, s_taps, (size_t)tap_n * sizeof(taps[0]));
  s_tap_count = 0;
  ANativeWindow *win_check = s_lower;
  const int width = win_check ? ANativeWindow_getWidth(win_check) : 0;
  const int height = win_check ? ANativeWindow_getHeight(win_check) : 0;
  pthread_mutex_unlock(&s_lock);

  for (int i = 0; i < tap_n; i++) PascalLower_Tap(taps[i].x, taps[i].y);
  const uint32_t *from = width > 0 && height > 0 ? PascalLower_Picture(width, height) : NULL;
  if (!from) return;
  const unsigned now_drawn = PascalLower_Drawn();

  ANativeWindow_Buffer to;
  pthread_mutex_lock(&s_lock);
  if (s_lower && ANativeWindow_getWidth(s_lower) == width && ANativeWindow_getHeight(s_lower) == height &&
      (s_lower_new || drawn != now_drawn)) {
    const bool need_geom = s_lower_new || geom_w != width || geom_h != height;
    if ((!need_geom || !ANativeWindow_setBuffersGeometry(s_lower, width, height, WINDOW_FORMAT_RGBX_8888)) &&
        !ANativeWindow_lock(s_lower, &to, NULL)) {
      geom_w = width, geom_h = height;
      for (int y = 0; y < height && y < to.height; y++) {
        uint32_t *row = (uint32_t *)to.bits + (size_t)y * (size_t)to.stride;
        for (int x = 0; x < width && x < to.width; x++) {
          const uint32_t c = from[(size_t)y * (size_t)width + (size_t)x];
          row[x] = 0xFF000000u | (c & 0xFF00u) | (c >> 16 & 0xFFu) | (c & 0xFFu) << 16;
        }
      }
      ANativeWindow_unlockAndPost(s_lower);
      drawn = now_drawn, s_lower_new = false;
    }
  }
  pthread_mutex_unlock(&s_lock);
}

/* ---- The touch buttons: a controller for SDL, so that all of the game knows them ---- */

enum { kTriggerLeft = 1 << 24, kTriggerRight = 1 << 25 };
static SDL_Joystick *s_touch;
static _Atomic SDL_JoystickID s_seated, s_used; /* the controller that plays, and another one that wants to */
static _Atomic bool s_touched, s_pads_changed = true;
static _Thread_local bool s_telling; /* the host about a seat: not news to this thread */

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
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
      s_save_wanted = true;
      break;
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
  pthread_mutex_lock(&s_lock);
  if (s_lower) {
    ANativeWindow_release(s_lower);
    s_lower = NULL;
  }
  s_lower_there = false;
  pthread_mutex_unlock(&s_lock);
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
  }
  SDL_free(pads);
}

/* ---- With the app ---- */

static void SetChoosing(bool on) {
  JNIEnv *env = SDL_GetAndroidJNIEnv();
  jobject activity = SDL_GetAndroidActivity();
  if (!env || !activity) return;
  jclass type = (*env)->GetObjectClass(env, activity);
  jmethodID method = (*env)->GetMethodID(env, type, "setChoosing", "(Z)V");
  if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
  else if (method) {
    (*env)->CallVoidMethod(env, activity, method, (jboolean)on);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
  }
  (*env)->DeleteLocalRef(env, type);
  (*env)->DeleteLocalRef(env, activity);
}

/* ---- Requests to a server, for achievements ---- */

typedef void (*Done)(void *token, int status, const char *body, size_t length);
typedef struct Request { Done done; void *token; } Request;

static void Finish(Request *request, int status, const char *body, size_t length) {
  request->done(request->token, status, body, length);
  free(request);
}

JNIEXPORT void JNICALL Java_pascal_GameActivity_answered(JNIEnv *env, jclass self, jlong request, jint status,
                                                         jbyteArray body) {
  (void)self;
  const jsize length = body ? (*env)->GetArrayLength(env, body) : 0;
  jbyte *bytes = length ? (*env)->GetByteArrayElements(env, body, NULL) : NULL;
  Finish((Request *)(intptr_t)request, bytes || !length ? status : -1, (const char *)bytes, bytes ? (size_t)length : 0);
  if (bytes) (*env)->ReleaseByteArrayElements(env, body, bytes, JNI_ABORT);
}

/* As bytes: a jstring is not made for any UTF-8. */
static jbyteArray Bytes(JNIEnv *env, const char *text) {
  if (!text) return NULL;
  const jsize length = (jsize)strlen(text);
  jbyteArray bytes = (*env)->NewByteArray(env, length);
  if (bytes) (*env)->SetByteArrayRegion(env, bytes, 0, length, (const jbyte *)text);
  return bytes;
}

void PascalAndroid_Request(const char *url, const char *post, const char *type, const char *agent, Done done,
                           void *token, void *unused) {
  (void)unused;
  Request *request = malloc(sizeof(*request));
  JNIEnv *env = SDL_GetAndroidJNIEnv();
  jobject activity = env ? SDL_GetAndroidActivity() : NULL;
  bool sent = false;
  if (!request) {
    done(token, -1, NULL, 0);
    return;
  }
  *request = (Request){done, token};
  if (activity && !(*env)->PushLocalFrame(env, 8)) {
    jclass class = (*env)->GetObjectClass(env, activity);
    jmethodID ask = (*env)->GetStaticMethodID(env, class, "ask", "(J[B[B[B[B)V");
    if (ask) {
      jvalue with[5] = {{.j = (jlong)(intptr_t)request}, {.l = Bytes(env, url)}, {.l = Bytes(env, post)},
                        {.l = Bytes(env, type)}, {.l = Bytes(env, agent)}};
      (*env)->CallStaticVoidMethodA(env, class, ask, with);
      sent = !(*env)->ExceptionCheck(env);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
  }
  if (activity) (*env)->DeleteLocalRef(env, activity);
  if (!sent) Finish(request, -1, NULL, 0);
}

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
  if ((*env)->ExceptionCheck(env)) {
    (*env)->ExceptionClear(env);
    show = NULL;
  }
  if (show) {
    (*env)->CallVoidMethod(env, activity, show, buttons, (jboolean)lower);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    else shown = now;
  }
  (*env)->DeleteLocalRef(env, type);
  (*env)->DeleteLocalRef(env, activity);
}

/* The host writes the saves at the end of the program, but the system may end an app without a word. */
static void KeepSaves(bool urgent) {
  enum { kOften = 30 };
  static uint8_t *kept;
  static int age;
  const bool wanted = urgent || atomic_exchange(&s_save_wanted, false);
  if (wanted) {
    GameFinishSaving();
    PascalRun_FlushStore();
  }
  if (!g_sram || g_sram_size <= 0 || (!wanted && ++age < kOften)) return;
  age = 0;
  const size_t size = (size_t)g_sram_size;
  if (!kept && (kept = malloc(size))) {
    memcpy(kept, g_sram, size);
    if (wanted) RtlWriteSram();
    return;
  }
  if (!kept || (!wanted && !memcmp(kept, g_sram, size))) return;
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
  KeepSaves(false);
  return 0;
}

bool PascalSecond_HandleEvent(const union SDL_Event *event) {
  if (event && (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_DID_ENTER_BACKGROUND))
    KeepSaves(true);
  else if (atomic_load(&s_save_wanted))
    KeepSaves(false);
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

static bool ValidExt(const char *end) {
  return end && end[0] == '.' && end[1] != '\0' && !strchr(end, '*') && !strchr(end, '?') && !strchr(end, '/');
}

/* The end of a file's name. An address from the system may not have one, and then the first that is asked for has to
 * do: the launcher looks into the file anyway. */
static const char *Ending(const char *uri, const char *const *patterns, int count) {
  const size_t length = strlen(uri);
  for (int i = 0; i < count; i++) {
    const char *end = strrchr(patterns[i], '.');
    if (ValidExt(end) && length > strlen(end) && !SDL_strcasecmp(uri + length - strlen(end), end)) return end;
  }
  for (int i = 0; i < count; i++) {
    const char *end = strrchr(patterns[i], '.');
    if (ValidExt(end)) return end;
  }
  return "";
}

static void *ReadBoundedStream(SDL_IOStream *from, size_t max_bytes, size_t *out_len) {
  *out_len = 0;
  if (!from) return NULL;
  const Sint64 known = SDL_GetIOSize(from);
  if (known > (Sint64)max_bytes) return NULL;
  size_t cap = known > 0 ? (size_t)known : 65536;
  if (cap > max_bytes) cap = max_bytes;
  uint8_t *buf = SDL_malloc(cap ? cap : 1);
  if (!buf) return NULL;
  size_t used = 0;
  uint8_t chunk[65536];
  for (;;) {
    const size_t got = SDL_ReadIO(from, chunk, sizeof(chunk));
    if (got == 0) {
      const SDL_IOStatus st = SDL_GetIOStatus(from);
      if (st == SDL_IO_STATUS_EOF) break;
      SDL_free(buf);
      return NULL;
    }
    if (used + got > max_bytes) {
      SDL_free(buf);
      return NULL;
    }
    if (used + got > cap) {
      size_t next = cap < max_bytes / 2 ? cap * 2 : max_bytes;
      if (next < used + got) next = used + got;
      uint8_t *grown = SDL_realloc(buf, next);
      if (!grown) {
        SDL_free(buf);
        return NULL;
      }
      buf = grown;
      cap = next;
    }
    memcpy(buf + used, chunk, got);
    used += got;
  }
  *out_len = used;
  return buf;
}

static uint64_t HashBytes(const uint8_t *bytes, size_t length) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < length; i++) h = (h ^ bytes[i]) * 1099511628211ull;
  return h;
}

/* The launcher waits for the answer. The file is copied into private app storage under a content-derived name so
 * separate patches and ROM picks never overwrite each other. */
static int ChooseFile(const char *title, const char *const *patterns, int count, char *path, size_t size) {
  enum { kMostBytes = 128 << 20 };
  static Choice choice;
  (void)title;
  choice.uri[0] = '\0';
  choice.state = 2;
  SetChoosing(true);
  SDL_ShowOpenFileDialog(Chosen, &choice, NULL, NULL, 0, NULL, false);
  while (choice.state == 2) {
    SDL_PumpEvents();
    SDL_Delay(10);
  }
  SetChoosing(false);
  if (choice.state != 1) return choice.state;
  size_t length = 0;
  SDL_IOStream *from = SDL_IOFromFile(choice.uri, "rb");
  uint8_t *bytes = ReadBoundedStream(from, kMostBytes, &length);
  if (from) SDL_CloseIO(from);
  if (!bytes) return -1;
  const char *folder = getenv("SNESRECOMP_PRIVATE_DIR");
  if (!folder || !folder[0]) folder = getenv("SNESRECOMP_DATA_DIR");
  if (!folder || !folder[0]) folder = ".";
  char dir[1024], temp[1024];
  if (SDL_snprintf(dir, sizeof(dir), "%s/chosen", folder) >= (int)sizeof(dir)) {
    SDL_free(bytes);
    return -1;
  }
  mkdir(dir, 0700);
  const char *ext = Ending(choice.uri, patterns, count);
  const unsigned long long hash = (unsigned long long)HashBytes(bytes, length);
  if (SDL_snprintf(temp, sizeof(temp), "%s/.tmp-%016llx%s", dir, hash, ext) >= (int)sizeof(temp) ||
      SDL_snprintf(path, size, "%s/%016llx%s", dir, hash, ext) >= (int)size) {
    SDL_free(bytes);
    return -1;
  }
  const bool saved = SDL_SaveFile(temp, bytes, length) && rename(temp, path) == 0;
  if (!saved) remove(temp);
  SDL_free(bytes);
  return saved ? 1 : -1;
}

void PascalAndroid_Start(void) {
  g_pascal_config.second_screen = getenv("PASCAL_LOWER_SCREEN") != NULL; /* until the player says otherwise */
  launcher_set_android_open_file_picker(ChooseFile);
}
