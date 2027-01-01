#include "ui/discord.h"

#include "ui/presence.h"

#if defined(PASCAL_DISCORD_APPLICATION) && !defined(__ANDROID__)

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#include "config/runtime_config.h"
#include "sdl_compat.h"

/* https://docs.discord.com/developers/topics/rpc: each message is a kind and a length, four bytes each with the lowest
 * first, and then that many bytes of JSON. */
enum { kHandshake, kFrame, kClose, kPing, kPong };
enum { kHead = 8, kMost = 4096, kNames = 10 /* discord-ipc-0 to 9 */ };

/* ---- The line to Discord. Nothing here ever waits. ---- */

#ifdef _WIN32
static HANDLE s_line = INVALID_HANDLE_VALUE;
static bool IsOpen(void) { return s_line != INVALID_HANDLE_VALUE; }
static void Close(void) {
  if (IsOpen()) CloseHandle(s_line);
  s_line = INVALID_HANDLE_VALUE;
}
static bool Open(void) {
  for (int i = 0; i < kNames && !IsOpen(); i++) {
    char path[64];
    DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
    snprintf(path, sizeof(path), "\\\\.\\pipe\\discord-ipc-%d", i);
    s_line = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (IsOpen() && !SetNamedPipeHandleState(s_line, &mode, NULL, NULL)) Close();
  }
  return IsOpen();
}
static bool Write(const void *data, int size) {
  DWORD sent = 0;
  return WriteFile(s_line, data, (DWORD)size, &sent, NULL) && sent == (DWORD)size;
}
/* How much came, 0 for nothing yet, -1 if the line is gone. */
static int Read(void *data, int size) {
  DWORD there = 0, got = 0;
  if (!PeekNamedPipe(s_line, NULL, 0, NULL, &there, NULL)) return -1;
  if (!there) return 0;
  return ReadFile(s_line, data, (DWORD)size, &got, NULL) ? (int)got : -1;
}
static unsigned long Process(void) { return GetCurrentProcessId(); }
#else
static int s_line = -1;
static bool IsOpen(void) { return s_line >= 0; }
static void Close(void) {
  if (IsOpen()) close(s_line);
  s_line = -1;
}
static bool OpenAt(const char *folder, const char *inside) {
  for (int i = 0; i < kNames; i++) {
    struct sockaddr_un to = {.sun_family = AF_UNIX};
    const int size = snprintf(to.sun_path, sizeof(to.sun_path), "%s/%sdiscord-ipc-%d", folder, inside, i);
    if (size < 0 || size >= (int)sizeof(to.sun_path) || access(to.sun_path, W_OK)) continue;
    s_line = socket(AF_UNIX, SOCK_STREAM, 0);
    if (!IsOpen()) return false;
    fcntl(s_line, F_SETFL, fcntl(s_line, F_GETFL) | O_NONBLOCK);
    fcntl(s_line, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    setsockopt(s_line, SOL_SOCKET, SO_NOSIGPIPE, &(int){1}, sizeof(int));
#endif
    if (!connect(s_line, (struct sockaddr *)&to, sizeof(to))) return true;
    Close();
  }
  return false;
}
static bool Open(void) {
  static const char *const kFolders[] = {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"};
  static const char *const kInside[] = {"", "app/com.discordapp.Discord/", "snap.discord/"}; /* Flatpak and Snap */
  const char *folder = NULL;
  for (size_t i = 0; i < sizeof(kFolders) / sizeof(*kFolders) && !(folder && *folder); i++) folder = getenv(kFolders[i]);
  if (!folder || !*folder) folder = "/tmp";
  for (size_t i = 0; i < sizeof(kInside) / sizeof(*kInside); i++)
    if (OpenAt(folder, kInside[i])) return true;
  return false;
}
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static bool Write(const void *data, int size) { return send(s_line, data, (size_t)size, MSG_NOSIGNAL) == size; }
static int Read(void *data, int size) {
  const ssize_t got = recv(s_line, data, (size_t)size, 0);
  return got > 0 ? (int)got : got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
}
static unsigned long Process(void) { return (unsigned long)getpid(); }
#endif

static bool Send(int kind, const char *json, int length) {
  uint8_t message[kHead + kMost];
  if (length < 0 || length > kMost) return false;
  for (int i = 0; i < 4; i++) message[i] = (uint8_t)(kind >> 8 * i), message[4 + i] = (uint8_t)(length >> 8 * i);
  memcpy(message + kHead, json, (size_t)length);
  return Write(message, kHead + length);
}

/* ---- What is said ---- */

static bool s_ready; /* Discord has greeted back */
static int s_have;   /* bytes of a message that is still coming */

/* Discord answers every message. Only the greeting, a ping and the end matter. False if the line is of no use. */
static bool Listen(void) {
  static uint8_t in[kHead + kMost];
  for (;;) {
    const int got = Read(in + s_have, (int)sizeof(in) - s_have);
    if (got <= 0) return !got;
    s_have += got;
    while (s_have >= kHead) {
      const uint32_t length = in[4] | in[5] << 8 | in[6] << 16 | (uint32_t)in[7] << 24;
      if (length > kMost || in[0] == kClose) return false;
      const int whole = kHead + (int)length;
      if (s_have < whole) break;
      if (in[0] == kPing && !Send(kPong, (const char *)in + kHead, (int)length)) return false;
      if (in[0] == kFrame) s_ready = true;
      memmove(in, in + whole, (size_t)(s_have - whole));
      s_have -= whole;
    }
  }
}

static void Quoted(char *out, size_t size, const char *text) {
  size_t used = 0;
  for (; *text && used + 3 < size; text++) {
    if ((unsigned char)*text < ' ') continue;
    if (*text == '"' || *text == '\\') out[used++] = '\\';
    out[used++] = *text;
  }
  out[used] = 0;
}

static bool SendPresence(const PascalPresence *p) {
  static time_t start;
  static unsigned number;
  char json[1024], place[160], more[160], state[180] = "";
  if (!start) start = time(NULL);
  Quoted(place, sizeof(place), p->place);
  Quoted(more, sizeof(more), p->more);
  if (more[0]) snprintf(state, sizeof(state), "\"state\":\"%s\",", more);
  const int length = snprintf(json, sizeof(json),
      "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"details\":\"%s\",%s"
      "\"timestamps\":{\"start\":%lld},\"assets\":{\"large_image\":\"pascal\",\"large_text\":\"Pascal\"}}},"
      "\"nonce\":\"%u\"}", Process(), place, state, (long long)start, ++number);
  return length < (int)sizeof(json) && Send(kFrame, json, length);
}

void PascalDiscord_Quit(void) {
  Close(); /* Discord then takes the status away */
  s_ready = false, s_have = 0;
}

void PascalDiscord_Show(const PascalPresence *presence) {
  enum { kPause = 15000 };
  static PascalPresence shown;
  static uint32_t last;
  if (!g_pascal_config.discord_status) {
    if (IsOpen()) PascalDiscord_Quit();
    last = 0;
    return;
  }
  const uint32_t now = (uint32_t)SDL_GetTicks();
  if (IsOpen() && !Listen()) PascalDiscord_Quit();
  if (IsOpen() && !s_ready) return; /* no greeting yet */
  if (last && now - last < kPause && (!IsOpen() || shown.place[0])) return;
  if (!IsOpen()) {
    static const char kHello[] = "{\"v\":1,\"client_id\":\"" PASCAL_DISCORD_APPLICATION "\"}";
    last = now ? now : 1;
    memset(&shown, 0, sizeof(shown));
    if (Open() && !Send(kHandshake, kHello, (int)sizeof(kHello) - 1)) PascalDiscord_Quit();
    return;
  }
  if (!memcmp(&shown, presence, sizeof(shown))) return;
  last = now ? now : 1;
  if (SendPresence(presence)) shown = *presence;
  else PascalDiscord_Quit();
}

#else

void PascalDiscord_Show(const PascalPresence *presence) { (void)presence; }
void PascalDiscord_Quit(void) {}

#endif
