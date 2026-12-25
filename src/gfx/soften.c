#include "gfx/soften.h"

#include <stddef.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "recomp_flash_guard.h"

void PascalSoften_Apply(PascalSoften place, uint32_t *pixels, int width, int height, int pitch) {
  enum { kGap = 60 }; /* after so many frames the last picture is of something else */
  static RecompFlashGuard *guards[kPascalSoften_Count];
  static int shown[kPascalSoften_Count];
  RecompFlashGuard **guard = &guards[place];
  if (!g_pascal_config.less_flashing) {
    recomp_flash_guard_reset(*guard);
    return;
  }
  if (!*guard && !(*guard = recomp_flash_guard_create())) return;
  const int since = snes_frame_counter - shown[place];
  if (since < 0 || since > kGap) recomp_flash_guard_reset(*guard);
  shown[place] = snes_frame_counter;
  recomp_flash_guard_apply(*guard, pixels, width, height, (size_t)pitch * sizeof(*pixels));
}
