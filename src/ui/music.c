#include "ui/music.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "remaster/book.h"
#include "desktop/sdl_compat.h"
#include "snes/apu.h"
#include "snes/snes.h"

bool PascalMusic_Plays(void) { return PascalBook_IsOpen(); }

/* The console's sound chip is a computer of its own that plays a song until it is told otherwise. So it gets the time
 * that has passed, and the game's processor does not. Its clock is then put back: the two have to agree on when
 * something is said, or the chip would wait until the game has caught up. */
void PascalMusic_Update(bool paused) {
  enum { kPerSecond = 1025280, kLongest = 100 }; /* cycles of the chip; ms to make up for after a delay */
  static uint64_t last;
  static bool playing;
  const uint64_t now = (uint64_t)SDL_GetTicks();
  const bool plays = paused && PascalMusic_Plays();
  if (plays && playing && now > last) {
    const uint64_t passed = now - last < kLongest ? now - last : kLongest;
    const uint32_t cycles = (uint32_t)(passed * kPerSecond / 1000);
    RtlApuLock();
    const uint64_t clock = g_snes->apu->portClock;
    apu_runCycles(g_snes->apu, cycles);
    g_snes->apu->portClock = clock;
    RtlApuUnlock();
  }
  playing = plays, last = now;
}
