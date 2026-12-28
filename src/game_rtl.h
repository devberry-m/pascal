#ifndef GAME_RTL_H
#define GAME_RTL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "common_cpu_infra.h"

/* One frame of Pascal. See game_rtl.c — this is the port. */
void GameRunOneFrame(void);
void GameDrawPpuFrame(void);
void GameSessionReset(void);
/* Before the program ends: a save that the player has said "Yes" to is brought to its end. */
void GameFinishSaving(void);

typedef struct PascalRollback {
    uint8_t *out;
    const uint8_t *in;
    size_t at, size;
    bool ok;
} PascalRollback;

static inline void PascalRollback_Put(PascalRollback *r, const void *data, size_t bytes)
{
    if (r->out) {
        if (!r->ok || bytes > r->size - r->at) { r->ok = false; return; }
        memcpy(r->out + r->at, data, bytes);
    }
    r->at += bytes;
}

static inline void PascalRollback_Get(PascalRollback *r, void *data, size_t bytes)
{
    if (!r->ok || bytes > r->size - r->at) { r->ok = false; return; }
    memcpy(data, r->in + r->at, bytes);
    r->at += bytes;
}

static inline void PascalRollback_Move(PascalRollback *r, void *data, size_t bytes)
{
    if (r->in) PascalRollback_Get(r, data, bytes);
    else PascalRollback_Put(r, data, bytes);
}

extern const RtlGameInfo kGameInfo;

#endif /* GAME_RTL_H */
