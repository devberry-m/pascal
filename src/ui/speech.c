#include "ui/speech.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/runtime_config.h"

/* A backend starts on first use; Start fails where there is no speech. */
typedef struct Backend {
  bool (*start)(void);
  void (*say)(const char *utf8);
  void (*stop)(void);
} Backend;

static void CopyUtf8(char *out, size_t room, const char *utf8) {
  size_t n = strlen(utf8);
  if (n >= room) {
    n = room - 1;
    while (n && ((unsigned char)utf8[n] & 0xC0) == 0x80) n--;
  }
  memcpy(out, utf8, n);
  out[n] = 0;
}

#if defined(_WIN32)
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <sapi.h>

static ISpVoice *s_voice;
static bool SystemStart(void) {
  const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  if (FAILED(com) && com != RPC_E_CHANGED_MODE) return false;
  return SUCCEEDED(CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_ALL, &IID_ISpVoice, (void **)&s_voice));
}
static void SystemSay(const char *utf8) {
  WCHAR text[1280];
  if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, 1280)) return;
  ISpVoice_Speak(s_voice, text, SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
}
static void SystemStop(void) { ISpVoice_Speak(s_voice, NULL, SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL); }

#elif defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>

/* From libspeechd's stable C interface; loaded at run time so that the game
 * does not depend on it. Its calls wait for the service to answer, so they are
 * made on a thread of their own, which only ever says the newest text. */
enum { kThreaded = 1, kPriorityText = 3, kMaxTries = 3 };
static void *(*s_open)(const char *client, const char *connection, const char *user, int mode);
static void (*s_close)(void *connection);
static int (*s_say)(void *connection, int priority, const char *text);
static int (*s_cancel)(void *connection);
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_changed = PTHREAD_COND_INITIALIZER;
static char s_next[1280]; /* "" only stops what is being said */
static bool s_pending;
static int s_tries;

static void *SpeechThread(void *unused) {
  (void)unused;
  enum { kRetry = 2 /* seconds */ };
  void *connection = NULL;
  bool told = false;
  for (;;) {
    char text[sizeof(s_next)];
    pthread_mutex_lock(&s_lock);
    while (!s_pending) pthread_cond_wait(&s_changed, &s_lock);
    if (!g_pascal_config.speech) *s_next = 0, s_tries = 0;
    if (!connection && *s_next && s_tries > 0) {
      s_tries--;
      pthread_mutex_unlock(&s_lock);
      connection = s_open("Pascal", "main", NULL, kThreaded);
      if (!connection && !told) fprintf(stderr, "[pascal] the speech service did not answer, trying again\n"), told = true;
      pthread_mutex_lock(&s_lock);
      if (!connection) {
        if (*s_next && g_pascal_config.speech && s_tries > 0) {
          struct timespec until;
          clock_gettime(CLOCK_REALTIME, &until);
          until.tv_sec += kRetry;
          (void)pthread_cond_timedwait(&s_changed, &s_lock, &until);
        } else {
          s_pending = false;
        }
        pthread_mutex_unlock(&s_lock);
        continue;
      }
    }
    s_pending = false;
    memcpy(text, s_next, sizeof(text));
    pthread_mutex_unlock(&s_lock);
    if (!connection) continue;
    s_cancel(connection);
    if (*text && s_say(connection, kPriorityText, text) < 0) {
      if (s_close) s_close(connection);
      connection = NULL;
      pthread_mutex_lock(&s_lock);
      if (!s_pending && *s_next && g_pascal_config.speech) {
        s_tries = 2;
        s_pending = true;
      }
      pthread_mutex_unlock(&s_lock);
    }
  }
  return NULL;
}
static bool SystemStart(void) {
  signal(SIGPIPE, SIG_IGN);
  void *library = dlopen("libspeechd.so.2", RTLD_NOW);
  if (!library) return false;
  *(void **)&s_open = dlsym(library, "spd_open");
  *(void **)&s_close = dlsym(library, "spd_close");
  *(void **)&s_say = dlsym(library, "spd_say");
  *(void **)&s_cancel = dlsym(library, "spd_cancel");
  pthread_t thread;
  if (!s_open || !s_say || !s_cancel || pthread_create(&thread, NULL, SpeechThread, NULL)) return false;
  pthread_detach(thread);
  return true;
}
static void SystemSay(const char *utf8) {
  pthread_mutex_lock(&s_lock);
  CopyUtf8(s_next, sizeof(s_next), utf8);
  s_tries = *s_next ? kMaxTries : 0;
  s_pending = true;
  pthread_cond_signal(&s_changed);
  pthread_mutex_unlock(&s_lock);
}
static void SystemStop(void) { SystemSay(""); }

#else
static bool SystemStart(void) { return false; }
static void SystemSay(const char *utf8) { (void)utf8; }
static void SystemStop(void) {}
#endif

/* With PASCAL_LOG_SPEECH set, prints what would be said and stays silent. */
static bool LogStart(void) { return true; }
static void LogSay(const char *utf8) { fprintf(stderr, "[pascal] say: %s\n", utf8); }
static void LogStop(void) {}

static const Backend kSystem = {SystemStart, SystemSay, SystemStop};
static const Backend kLog = {LogStart, LogSay, LogStop};

void PascalSpeech_Say(const char *utf8) {
  static const Backend *backend;
  static int state; /* 0 not started, 1 ready, -1 no speech here */
  static char last[1280];
  if (!g_pascal_config.speech) {
    if (state > 0 && *last) backend->stop();
    *last = 0;
    return;
  }
  if (!state) {
    backend = getenv("PASCAL_LOG_SPEECH") ? &kLog : &kSystem;
    state = backend->start() ? 1 : -1;
    if (state < 0) fprintf(stderr, "[pascal] no speech service was found\n");
  }
  if (!*utf8) *last = 0;
  if (state < 0 || !*utf8) return;
  char cut[sizeof(last)];
  CopyUtf8(cut, sizeof(cut), utf8);
  if (!strcmp(cut, last)) return;
  memcpy(last, cut, sizeof(last));
  backend->say(cut);
}
