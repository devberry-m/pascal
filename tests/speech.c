/* Build once as libspeechd and once as a client. The service becomes available on the second attempt. */
#include <stdio.h>

#ifdef TEST_SERVICE
void *spd_open(const char *client, const char *connection, const char *user, int mode) {
  static int calls;
  (void)client, (void)connection, (void)user, (void)mode;
  if (++calls > 1) return &calls;
  puts("unavailable");
  fflush(stdout);
  return NULL;
}

int spd_say(void *connection, int priority, const char *text) {
  (void)connection, (void)priority;
  puts(text);
  fflush(stdout);
  return 0;
}

int spd_cancel(void *connection) { (void)connection; return 0; }
#else
#include "config/runtime_config.h"
#include "ui/speech.h"

PascalRuntimeConfig g_pascal_config;

int main(void) {
  g_pascal_config.speech = 1;
  PascalSpeech_Say("current phrase");
  /* The test ends as soon as the service has spoken. */
  while (getchar() != EOF) {}
  return 0;
}
#endif
