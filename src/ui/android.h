#pragma once
#include <stddef.h>

/* To be called before the host starts: the launcher then asks for files the way Android does. */
void PascalAndroid_Start(void);
/* When the game ends: lets go of the controllers. */
void PascalAndroid_Stop(void);
/* Sends a request to a server, with POST if there is `post`. Calls `done` once, from another thread; `status` is -1
 * without an answer. */
void PascalAndroid_Request(const char *url, const char *post, const char *type, const char *agent,
                           void (*done)(void *token, int status, const char *body, size_t length), void *token,
                           void *unused);
