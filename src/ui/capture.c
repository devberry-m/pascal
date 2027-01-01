#include <math.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#endif

#include "common_rtl.h"
#include "config.h"
#include "display_aspect.h"
#include "host_main.h"
#include "desktop/sdl_compat.h"
#include "config/runtime_config.h"
#include "remaster/ui.h"
#include "ui/capture.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* The game's thread only copies pictures. Another one hands them to ffmpeg, which it runs as a program of its own.
 * The sound goes to a file beside it, and ffmpeg joins the two in the end. The clock on the wall counts: a video has
 * 60 pictures for every second, however many the game had, and silence where the game made no sound. */

#ifdef _WIN32
#define NOWHERE "NUL"
#define popen _popen
#define pclose _pclose
#define OPEN_PIPE "wb"
#else
#define NOWHERE "/dev/null"
#define OPEN_PIPE "w"
#endif
#define FOLDER "captures"

enum { kSlots = 8, kRate = 60, kLeastHeight = 720, kMostHeight = 1080, kMostWidth = 3840, kMostShotWidth = 7680,
       kChannels = 2, kSoundSeconds = 4, kNameSize = 64, kPathSize = 96 };

typedef struct Picture {
  uint32_t *pixels;
  size_t room;
  int width, height;
  int times; /* how many pictures of the video it is */
} Picture;

static struct { char text[80]; uint32_t color; uint64_t until; } s_message;
static bool s_shot_wanted, s_video_wanted;
static SDL_Thread *s_shot_thread;

static struct {
  char name[kNameSize];
  int width, height;
  uint64_t start;
  int64_t given;     /* pictures handed over so far, each as often as it counts */
  int left_out;      /* pictures the encoder was too slow for */
  int sound_rate;
  SDL_Thread *thread;
  Picture slot[kSlots];
  /* Below: shared with the other threads, under the lock. */
  SDL_mutex *lock;
  int first, count;
  bool ending, failed;
  int16_t *sound;    /* a ring */
  int sound_room, sound_first, sound_count, sound_skip; /* in samples for both ears */
  int64_t sound_total, silence, dropped;
} s_video;
static atomic_bool s_recording, s_saved, s_not_saved, s_shot_saved, s_shot_not_saved;

static double Seconds(void) {
  return (double)(SDL_GetPerformanceCounter() - s_video.start) / (double)SDL_GetPerformanceFrequency();
}

static void Say(const char *text, uint32_t color) {
  enum { kShown = 2500 };
  snprintf(s_message.text, sizeof(s_message.text), "%s", text);
  s_message.color = color, s_message.until = (uint64_t)SDL_GetTicks() + kShown;
}

/* ---- Files ---- */

static bool Exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

static bool NameTaken(const char *name) {
  static const char *const kEndings[] = {".png", ".mp4", ".sav", ".ini", ".part.mkv", ".part.wav"};
  char path[kPathSize];
  for (size_t i = 0; i < sizeof(kEndings) / sizeof(kEndings[0]); i++) {
    snprintf(path, sizeof(path), "%s%s", name, kEndings[i]);
    if (Exists(path)) return true;
  }
  return false;
}

/* A name for now that is not taken, such as captures/2026-12-24_21-36-45, to which the ending is added. */
static void NewName(char *name) {
  static char last_stamp[32];
  static int next_index = 1;
#ifdef _WIN32
  _mkdir(FOLDER);
#else
  mkdir(FOLDER, 0777);
#endif
  char stamp[32] = "capture";
  const time_t now = time(NULL);
  const struct tm *tm_now = localtime(&now);
  if (tm_now) strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", tm_now);
  if (strcmp(stamp, last_stamp) != 0) {
    snprintf(last_stamp, sizeof(last_stamp), "%s", stamp);
    next_index = 1;
  }
  for (int i = next_index; i < 10000; i++) {
    if (i == 1) snprintf(name, kNameSize, FOLDER "/%s", stamp);
    else snprintf(name, kNameSize, FOLDER "/%s_%d", stamp, i);
    if (!NameTaken(name)) {
      next_index = i + 1;
      return;
    }
  }
  snprintf(name, kNameSize, FOLDER "/%s_%u", stamp, (unsigned)SDL_GetTicks());
}

/* For testers: the machine's state and the settings beside each capture, to go to the very same moment again. */
static void KeepState(const char *name) {
  if (!getenv("PASCAL_CAPTURE_STATES")) return;
  char path[kPathSize], bytes[4096];
  snprintf(path, sizeof(path), "%s.sav", name);
  RtlSaveSnapshot(path);
  snprintf(path, sizeof(path), "%s.ini", name);
  FILE *from = fopen("pascal.ini", "rb"), *to = from ? fopen(path, "wb") : NULL;
  for (size_t n; to && (n = fread(bytes, 1, sizeof(bytes), from)) > 0;) fwrite(bytes, 1, n, to);
  if (from) fclose(from);
  if (to) fclose(to);
}

/* ---- Pictures ---- */

static bool Room(Picture *p, int width, int height) {
  if (width <= 0 || height <= 0 || width > kMostShotWidth || height > kMostShotWidth) return false;
  const size_t size = (size_t)width * (size_t)height;
  if (size > p->room) {
    free(p->pixels);
    p->pixels = malloc(size * sizeof(*p->pixels));
    p->room = p->pixels ? size : 0;
  }
  p->width = width, p->height = height;
  return p->pixels != NULL;
}

static bool Copy(Picture *to, const SnesDesktopPresentSurface *from) {
  if (!from || !from->pixels || from->width <= 0 || from->height <= 0 || !Room(to, from->width, from->height))
    return false;
  for (int y = 0; y < from->height; y++)
    memcpy(to->pixels + (size_t)y * from->width, (const uint8_t *)from->pixels + (size_t)y * from->pitch,
           (size_t)from->width * sizeof(uint32_t));
  return true;
}

/* How much wider than high the game's own picture is shown. */
static float Shape(const SnesDesktopPresentSurface *picture) {
  int across, down;
  if (!picture || picture->width <= 0 || picture->height <= 0) return 4.0f / 3.0f;
  SnesDisplayAspect_GetPixelAspect(SnesDisplayAspect_Clamp(g_config.display_aspect), &across, &down);
  return (float)picture->width * (float)across / ((float)picture->height * (float)down);
}

/* The game's own picture in the middle of one with square pixels. */
static bool Square(Picture *to, const SnesDesktopPresentSurface *from, int width, int height) {
  PascalPaint paint;
  if (!from || !from->pixels || from->width <= 0 || from->height <= 0 || !Room(to, width, height)) return false;
  PascalPaint_On(&paint, to->pixels, width, height);
  PascalPaint_Fill(&paint, 0, 0, paint.width, paint.height, 0xFF000000);
  const float shape = Shape(from);
  float w = paint.width, h = w / shape;
  if (h > paint.height) h = paint.height, w = h * shape;
  PascalPaint_Picture(&paint, (const uint32_t *)from->pixels, (int)(from->pitch / sizeof(uint32_t)), 0, 0, from->width,
                      from->height, (paint.width - w) / 2, (paint.height - h) / 2, w, h);
  return true;
}

typedef struct Shot { Picture picture; char name[kNameSize]; } Shot;

typedef struct PngWriter {
  FILE *file;
  bool good;
} PngWriter;

static void WritePngChunk(void *context, void *data, int size) {
  PngWriter *writer = context;
  if (!writer->good || size <= 0) return;
  if (fwrite(data, 1, (size_t)size, writer->file) != (size_t)size) writer->good = false;
}

static bool WritePngFile(const char *path, int width, int height, const uint8_t *bytes) {
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  PngWriter writer = {.file = f, .good = true};
  bool good = stbi_write_png_to_func(WritePngChunk, &writer, width, height, 3, bytes, 3 * width) != 0 && writer.good;
  good = good && fflush(f) == 0 && !ferror(f);
  if (fclose(f) != 0) good = false;
  if (!good) remove(path);
  return good;
}

static int SDLCALL SaveShot(void *data) {
  Shot *shot = data;
  char path[kPathSize];
  const size_t pixels = (size_t)shot->picture.width * (size_t)shot->picture.height;
  uint8_t *bytes = (uint8_t *)shot->picture.pixels; /* the same place: three bytes for every four */
  for (size_t i = 0; i < pixels; i++) {
    const uint32_t c = shot->picture.pixels[i];
    bytes[3 * i] = (uint8_t)(c >> 16), bytes[3 * i + 1] = (uint8_t)(c >> 8), bytes[3 * i + 2] = (uint8_t)c;
  }
  snprintf(path, sizeof(path), "%s.png", shot->name);
  const bool good = WritePngFile(path, shot->picture.width, shot->picture.height, bytes);
  free(shot->picture.pixels);
  free(shot);
  atomic_store(good ? &s_shot_saved : &s_shot_not_saved, true);
  return good;
}

static void TakeShot(const SnesDesktopPresentSurface *picture, bool whole) {
  enum { kOwnHeight = 1080 };
  if (s_shot_thread) SDL_WaitThread(s_shot_thread, NULL);
  s_shot_thread = NULL;
  Shot *shot = picture && picture->pixels && picture->width > 0 && picture->height > 0
      ? calloc(1, sizeof(*shot)) : NULL;
  int target_w = (int)lroundf(kOwnHeight * Shape(picture));
  if (target_w < 1) target_w = 1;
  if (target_w > kMostShotWidth) target_w = kMostShotWidth;
  if (shot && (whole ? Copy(&shot->picture, picture)
                     : Square(&shot->picture, picture, target_w, kOwnHeight))) {
    NewName(shot->name);
    KeepState(shot->name);
    s_shot_thread = SDL_CreateThread(SaveShot, "screenshot", shot);
  }
  if (!s_shot_thread) {
    if (shot) {
      free(shot->picture.pixels);
      free(shot);
    }
    atomic_store(&s_shot_saved, false);
    atomic_store(&s_shot_not_saved, false);
    Say("Could not save the screenshot", PascalTheme_Bad());
  }
}

/* ---- The thread that writes a video ---- */

static void Put(uint8_t *to, uint32_t value, int bytes) {
  for (int i = 0; i < bytes; i++) to[i] = (uint8_t)(value >> 8 * i);
}

static bool WriteSoundHeader(FILE *f, uint64_t bytes) {
  uint8_t h[44] = "RIFF....WAVEfmt ";
  const uint32_t data_len = bytes >= 0xFFFFFFFFull - 36u ? 0xFFFFFFFFu : (uint32_t)bytes;
  const uint32_t riff_len = bytes >= 0xFFFFFFFFull - 36u ? 0xFFFFFFFFu : 36u + (uint32_t)bytes;
  Put(h + 4, riff_len, 4), Put(h + 16, 16, 4), Put(h + 20, 1, 2), Put(h + 22, kChannels, 2);
  Put(h + 24, (uint32_t)s_video.sound_rate, 4), Put(h + 28, (uint32_t)s_video.sound_rate * kChannels * 2, 4);
  Put(h + 32, kChannels * 2, 2), Put(h + 34, 16, 2);
  memcpy(h + 36, "data", 4);
  Put(h + 40, data_len, 4);
  return fseek(f, 0, SEEK_SET) == 0 && fwrite(h, 1, sizeof(h), f) == sizeof(h);
}

/* Moves the sound that has come in to its file. */
static uint64_t WriteSound(FILE *f, bool *good) {
  enum { kPiece = 2048 };
  int16_t piece[kPiece * kChannels];
  uint64_t bytes = 0;
  for (;;) {
    SDL_LockMutex(s_video.lock);
    int n = s_video.sound_count < kPiece ? s_video.sound_count : kPiece;
    if (n > s_video.sound_room - s_video.sound_first) n = s_video.sound_room - s_video.sound_first;
    if (n > 0)
      memcpy(piece, s_video.sound + (size_t)s_video.sound_first * kChannels, (size_t)n * kChannels * sizeof(*piece));
    if (s_video.sound_room > 0) s_video.sound_first = (s_video.sound_first + n) % s_video.sound_room;
    s_video.sound_count -= n;
    SDL_UnlockMutex(s_video.lock);
    if (!n) return bytes;
    const size_t wrote = fwrite(piece, kChannels * sizeof(*piece), (size_t)n, f);
    bytes += (uint64_t)wrote * kChannels * sizeof(*piece);
    if (wrote != (size_t)n) {
      *good = false;
      return bytes;
    }
  }
}

/* A picture of another size, when the window has changed, goes into the middle. */
static const uint32_t *Fit(const Picture *from, Picture *to, Picture *part) {
  if (from->width == s_video.width && from->height == s_video.height) return from->pixels;
  int w = s_video.width, h = (int)((int64_t)w * from->height / from->width);
  if (h > s_video.height) h = s_video.height, w = (int)((int64_t)h * from->width / from->height);
  if (w < 1 || h < 1 || !Room(to, s_video.width, s_video.height) || !Room(part, w, h)) return NULL;
  /* A window's shape cannot always be had to the pixel. */
  if (s_video.width - w <= 2 && s_video.height - h <= 2) w = s_video.width, h = s_video.height;
  if (!Room(part, w, h)) return NULL;
  PascalPaint_Resize(from->pixels, from->width, from->width, from->height, part->pixels, w, h);
  memset(to->pixels, 0, (size_t)to->width * to->height * sizeof(*to->pixels));
  uint32_t *line = to->pixels + (size_t)((to->height - h) / 2) * to->width + (to->width - w) / 2;
  for (int y = 0; y < h; y++, line += to->width)
    memcpy(line, part->pixels + (size_t)y * w, (size_t)w * sizeof(*line));
  return to->pixels;
}

static char s_ffmpeg[1024];

static const char *EncoderCmd(void) {
  if (s_ffmpeg[0]) return s_ffmpeg;
#ifdef _WIN32
  const char *path_env = getenv("PATH");
  char resolved[960];
  DWORD n = path_env && path_env[0] ? SearchPathA(path_env, "ffmpeg", ".exe", sizeof(resolved), resolved, NULL) : 0;
  if (!n || n >= sizeof(resolved) || strchr(resolved, '"')) return NULL;
  snprintf(s_ffmpeg, sizeof(s_ffmpeg), "\"%s\"", resolved);
#else
  snprintf(s_ffmpeg, sizeof(s_ffmpeg), "unset BASH_ENV ENV CDPATH; ffmpeg");
#endif
  return s_ffmpeg;
}

static FILE *StartEncoder(void) {
  const char *ffmpeg = EncoderCmd();
  if (!ffmpeg) return NULL;
  char command[1400];
  snprintf(command, sizeof(command), "%s -hide_banner -loglevel error -y -f rawvideo -pixel_format bgr0 "
           "-video_size %dx%d -framerate %d -i - -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p %s.part.mkv",
           ffmpeg, s_video.width, s_video.height, kRate, s_video.name);
#ifdef _WIN32
  char wrapped[1420];
  snprintf(wrapped, sizeof(wrapped), "\"%s\"", command);
  FILE *pipe = popen(wrapped, OPEN_PIPE);
#else
  FILE *pipe = popen(command, OPEN_PIPE);
  /* Another program started meanwhile must not keep the pipe open. */
  if (pipe) fcntl(fileno(pipe), F_SETFD, FD_CLOEXEC);
#endif
  return pipe;
}

static bool Join(void) {
  const char *ffmpeg = EncoderCmd();
  if (!ffmpeg) return false;
  char command[1400], path[kPathSize];
  snprintf(command, sizeof(command), "%s -hide_banner -loglevel error -y -i %s.part.mkv -ignore_length true -i %s.part.wav "
           "-c:v copy -c:a aac -b:a 192k -movflags +faststart %s.mp4 < " NOWHERE,
           ffmpeg, s_video.name, s_video.name, s_video.name);
#ifdef _WIN32
  char wrapped[1420];
  snprintf(wrapped, sizeof(wrapped), "\"%s\"", command);
  if (system(wrapped)) return false; /* the two parts stay */
#else
  if (system(command)) return false; /* the two parts stay */
#endif
  snprintf(path, sizeof(path), "%s.part.mkv", s_video.name), remove(path);
  snprintf(path, sizeof(path), "%s.part.wav", s_video.name), remove(path);
  return true;
}

static int SDLCALL WriteVideo(void *data) {
  (void)data;
  char path[kPathSize];
  Picture fitted = {0}, part = {0};
  snprintf(path, sizeof(path), "%s.part.wav", s_video.name);
  FILE *sound = fopen(path, "wb"), *encoder = sound ? StartEncoder() : NULL;
  bool good = sound && encoder;
  uint64_t bytes = 0;
  if (sound && !WriteSoundHeader(sound, 0)) good = false;
  while (good) {
    SDL_LockMutex(s_video.lock);
    const bool any = s_video.count > 0, ending = s_video.ending;
    const Picture *next = &s_video.slot[s_video.first];
    SDL_UnlockMutex(s_video.lock);
    bytes += WriteSound(sound, &good);
    if (!good) break;
    if (!any) {
      if (ending) break;
      SDL_Delay(2);
      continue;
    }
    const uint32_t *pixels = Fit(next, &fitted, &part);
    const size_t size = (size_t)s_video.width * s_video.height;
    for (int i = 0; i < next->times && good; i++) good = pixels &&
        fwrite(pixels, sizeof(*pixels), size, encoder) == size;
    SDL_LockMutex(s_video.lock);
    s_video.first = (s_video.first + 1) % kSlots, s_video.count--;
    SDL_UnlockMutex(s_video.lock);
  }
  if (sound) {
    bytes += WriteSound(sound, &good);
    if (!WriteSoundHeader(sound, bytes) || fflush(sound) != 0 || ferror(sound)) good = false;
    if (fclose(sound) != 0) good = false;
  }
  if (encoder && pclose(encoder)) good = false;
  free(fitted.pixels), free(part.pixels);
  SDL_LockMutex(s_video.lock);
  s_video.failed = !good;
  SDL_UnlockMutex(s_video.lock);
  if (good) good = Join();
  atomic_store(good ? &s_saved : &s_not_saved, true);
  return good;
}

/* ---- Recording ---- */

static void AddSilence(int64_t samples) {
  const int free_room = s_video.sound_room - s_video.sound_count;
  if (samples > free_room) samples = free_room;
  for (int64_t i = 0; i < samples; i++) {
    const int at = (s_video.sound_first + s_video.sound_count++) % s_video.sound_room;
    s_video.sound[at * kChannels] = s_video.sound[at * kChannels + 1] = 0;
  }
  if (samples > 0) s_video.sound_total += samples, s_video.silence += samples;
}

/* The speakers take their sound in pieces, and none while a menu stops the game. */
static void FillSilence(double seconds, bool all) {
  SDL_LockMutex(s_video.lock);
  const int64_t behind = (int64_t)(seconds * s_video.sound_rate) - s_video.sound_total;
  if (all) AddSilence(behind);
  else if (behind > s_video.sound_rate * 2 / 5) AddSilence(behind - s_video.sound_rate * 3 / 20);
  SDL_UnlockMutex(s_video.lock);
}

/* Called from the host's sound thread, see cmake/patch_framework.cmake. */
void PascalCapture_Sound(const int16_t *samples, int count) {
  if (!atomic_load(&s_recording)) return;
  SDL_LockMutex(s_video.lock);
  if (!atomic_load(&s_recording) || !s_video.sound || s_video.sound_room <= 0) {
    SDL_UnlockMutex(s_video.lock);
    return;
  }
  const int64_t ahead = s_video.sound_total + count - (int64_t)(Seconds() * s_video.sound_rate);
  if (s_video.sound_skip >= count) {
    s_video.sound_skip -= count;
    count = 0;
  } else {
    samples += s_video.sound_skip * kChannels, count -= s_video.sound_skip, s_video.sound_skip = 0;
  }
  if (count > s_video.sound_room - s_video.sound_count || ahead > s_video.sound_rate / 5)
    s_video.dropped += count, count = 0;
  for (int i = 0; i < count; i++) {
    const int at = (s_video.sound_first + s_video.sound_count++) % s_video.sound_room;
    s_video.sound[at * kChannels] = samples[i * kChannels], s_video.sound[at * kChannels + 1] =
        samples[i * kChannels + 1];
  }
  s_video.sound_total += count;
  SDL_UnlockMutex(s_video.lock);
}

static bool HasEncoder(void) {
  static int state;
  if (!state) {
    const char *ffmpeg = EncoderCmd();
    char command[1100];
    if (ffmpeg) {
#ifdef _WIN32
      snprintf(command, sizeof(command), "\"%s -version > " NOWHERE " 2>&1 < " NOWHERE "\"", ffmpeg);
#else
      snprintf(command, sizeof(command), "%s -version > " NOWHERE " 2>&1 < " NOWHERE, ffmpeg);
#endif
      state = system(command) == 0 ? 1 : -1;
    } else {
      state = -1;
    }
  }
  return state > 0;
}

static void Start(int window_width, int window_height) {
  if (s_video.thread) SDL_WaitThread(s_video.thread, NULL);
  s_video.thread = NULL;
  if (!HasEncoder()) {
    Say("Recording videos needs ffmpeg, which is not installed", PascalTheme_Bad());
    return;
  }
#ifndef _WIN32
  signal(SIGPIPE, SIG_IGN); /* should ffmpeg end early, writing to it fails and nothing else happens */
#endif
  if (!s_video.lock) s_video.lock = SDL_CreateMutex();
  if (!s_video.lock) {
    Say("Could not start the video", PascalTheme_Bad());
    return;
  }
  int height = window_height < kLeastHeight ? kLeastHeight : window_height > kMostHeight ? kMostHeight : window_height;
  height &= ~1;
  s_video.height = height;
  int width = (int)lroundf((float)window_width * (float)height / (float)window_height / 2) * 2;
  if (width < 2) width = 2;
  if (width > kMostWidth) width = kMostWidth;
  s_video.width = width;
  RtlApuLock();
  const double rate = RtlAudioOutputRate(), waiting = RtlAudioQueuedNatives() / 32040.0;
  RtlApuUnlock();
  NewName(s_video.name);
  s_video.given = 0, s_video.left_out = 0;
  SDL_LockMutex(s_video.lock);
  s_video.sound_rate = rate > 0 ? (int)lround(rate) : 32000;
  s_video.sound_room = s_video.sound_rate * kSoundSeconds;
  free(s_video.sound);
  s_video.sound = calloc((size_t)s_video.sound_room * kChannels, sizeof(*s_video.sound));
  /* The game makes its sound a little before the speakers get it: what waits belongs to earlier pictures. */
  s_video.sound_skip = (int)(fmin(waiting, 0.25) * s_video.sound_rate);
  s_video.first = s_video.count = s_video.sound_first = s_video.sound_count = 0;
  s_video.sound_total = s_video.silence = s_video.dropped = 0;
  s_video.ending = s_video.failed = false;
  s_video.start = SDL_GetPerformanceCounter();
  const bool have_sound = s_video.sound != NULL;
  SDL_UnlockMutex(s_video.lock);
  s_video.thread = have_sound ? SDL_CreateThread(WriteVideo, "video", NULL) : NULL;
  if (!s_video.thread) {
    Say("Could not start the video", PascalTheme_Bad());
    return;
  }
  KeepState(s_video.name);
  SDL_LockMutex(s_video.lock);
  atomic_store(&s_recording, true);
  SDL_UnlockMutex(s_video.lock);
}

static void Stop(void) {
  if (!atomic_load(&s_recording)) return;
  SDL_LockMutex(s_video.lock);
  atomic_store(&s_recording, false);
  const int64_t behind = (int64_t)((double)s_video.given / kRate * s_video.sound_rate) - s_video.sound_total;
  AddSilence(behind);
  s_video.ending = true;
  const int rate = s_video.sound_rate;
  const int64_t silence = s_video.silence, dropped = s_video.dropped;
  SDL_UnlockMutex(s_video.lock);
  fprintf(stderr,
          "[pascal] video of %.1f s: %d pictures left out, %.0f ms of silence put in, %.0f ms of sound left out\n",
          (double)s_video.given / kRate, s_video.left_out, 1000.0 * (double)silence / rate,
          1000.0 * (double)dropped / rate);
}

static void AddPicture(const SnesDesktopPresentSurface *picture, bool whole) {
  const double seconds = Seconds();
  const int64_t due = (int64_t)(seconds * kRate) + 1 - s_video.given;
  FillSilence(seconds, false);
  if (due <= 0) return;
  SDL_LockMutex(s_video.lock);
  const bool full = s_video.count == kSlots, failed = s_video.failed;
  Picture *to = &s_video.slot[(s_video.first + s_video.count) % kSlots];
  SDL_UnlockMutex(s_video.lock);
  if (failed) {
    Stop();
    return;
  }
  if (full) { /* the next one will count for this one as well */
    s_video.left_out++;
    return;
  }
  if (!(whole ? Copy(to, picture) : Square(to, picture, s_video.width, s_video.height))) return;
  to->times = (int)due;
  s_video.given += due;
  SDL_LockMutex(s_video.lock);
  s_video.count++;
  SDL_UnlockMutex(s_video.lock);
}

/* ---- What the player sees of it ---- */

bool PascalCapture_Busy(void) {
  return s_shot_wanted || s_video_wanted || atomic_load(&s_recording) || atomic_load(&s_saved) ||
         atomic_load(&s_not_saved) || atomic_load(&s_shot_saved) || atomic_load(&s_shot_not_saved) ||
         (uint64_t)SDL_GetTicks() < s_message.until;
}

static void DrawMessages(PascalPaint *p, int taken) {
  if ((uint64_t)SDL_GetTicks() < s_message.until) {
    const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 32, s_message.text) + 60, x = (p->width - w) / 2;
    const float y = taken ? (float)taken + 12 : 40;
    PascalUi_Box(p, kPascalBox_Window, x, y, w, 58, s_message.color);
    PascalPaint_Text(p, kPascalFace_Strong, 32, p->width / 2, y + 9, kPascalAlign_Center, PascalTheme_Text(),
                     s_message.text);
  }
  if (!atomic_load(&s_recording)) return;
  char text[16];
  const int seconds = (int)Seconds();
  snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
  const float y = p->height - 40;
  PascalPaint_Fill(p, 0, y, 116, 40, 0xC0000000);
  if (seconds % 2 == 0) PascalPaint_Spot(p, 22, y + 20, 9, 0xFFFF4040);
  PascalPaint_Text(p, kPascalFace_Strong, 26, 42, y + 5, kPascalAlign_Left, 0xFFFFFFFF, text);
}

void PascalCapture_Picture(SnesDesktopPresentSurface *picture, bool whole, int taken, int window_width,
                           int window_height) {
  static Picture shown;
  if (s_shot_wanted) TakeShot(picture, whole);
  if (s_video_wanted && window_width > 0 && window_height > 0) {
    if (atomic_load(&s_recording)) Stop();
    else Start(window_width, window_height);
  }
  s_shot_wanted = s_video_wanted = false;
  if (atomic_load(&s_recording)) AddPicture(picture, whole);
  if (atomic_exchange(&s_shot_saved, false)) Say("Screenshot saved", PascalTheme_Good());
  if (atomic_exchange(&s_shot_not_saved, false)) Say("Could not save the screenshot", PascalTheme_Bad());
  if (atomic_exchange(&s_saved, false)) Say("Video saved", PascalTheme_Good());
  if (atomic_exchange(&s_not_saved, false)) Say("Could not save the video", PascalTheme_Bad());
  if (!PascalCapture_Busy() || !Copy(&shown, picture)) return;
  PascalPaint paint;
  PascalPaint_On(&paint, shown.pixels, shown.width, shown.height);
  PascalPaint_UseReadable(g_pascal_config.readable_font);
  DrawMessages(&paint, taken);
  picture->pixels = shown.pixels;
  picture->pitch = (size_t)shown.width * sizeof(uint32_t);
}

void PascalCapture_Shot(void) { s_shot_wanted = true; }
void PascalCapture_Video(void) { s_video_wanted = true; }

void PascalCapture_Quit(void) {
  Stop();
  if (s_video.thread) SDL_WaitThread(s_video.thread, NULL);
  if (s_shot_thread) SDL_WaitThread(s_shot_thread, NULL);
  s_video.thread = s_shot_thread = NULL;
}
