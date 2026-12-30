#include "ui/music.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "remaster/book.h"
#include "desktop/sdl_compat.h"
#include "snes/apu.h"
#include "snes/snes.h"
#include "ui/settings_menu.h"

static bool s_held;

bool PascalMusic_Plays(void) { return PascalBook_IsOpen() || PascalMenu_HoldsGame(); }
bool PascalMusic_IsHeld(void) { return s_held; }

void PascalMusic_Hold(bool held) {
  if (held == s_held) return;
  RtlApuLock();
  s_held = held;
  RtlApuUnlock();
}

/* The console's sound chip is a computer of its own that plays a song until it is told otherwise. So it gets the time
 * that has passed, and the game's processor does not. Its clock is then put back: the two have to agree on when
 * something is said, or the chip would wait until the game has caught up. */
void PascalMusic_Update(bool paused) {
  enum { kPerSecond = 1025280, kLongest = 100 }; /* cycles of the chip; ms to make up for after a delay */
  static uint64_t last, remainder;
  static bool playing;
  const uint64_t now = (uint64_t)SDL_GetTicks();
  const bool plays = paused && PascalBook_IsOpen() && g_snes && g_snes->apu;
  if (!plays) remainder = 0;
  if (plays && playing && now > last) {
    const uint64_t passed = now - last < kLongest ? now - last : kLongest;
    const uint64_t total = passed * kPerSecond + remainder;
    const uint32_t cycles = (uint32_t)(total / 1000);
    remainder = total % 1000;
    RtlApuLock();
    Apu *apu = g_snes->apu;
    uint64_t clock = apu->portClock;
    const bool had_queued = apu->portQHead != apu->portQTail;
    apu_runCycles(apu, cycles);
    if (had_queued && apu->portLastTarget > clock)
      clock = apu->portClock < apu->portLastTarget ? apu->portClock : apu->portLastTarget;
    apu->portClock = clock;
    RtlApuUnlock();
  }
  playing = plays, last = now;
}
