#include "gfx/soften.h"

#include <stddef.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "recomp_flash_guard.h"

static RecompFlashGuard *s_guards[kPascalSoften_Count];
static int s_shown[kPascalSoften_Count];

void PascalSoften_Forget(void) {
  for (int i = 0; i < kPascalSoften_Count; i++) {
    recomp_flash_guard_reset(s_guards[i]);
    s_shown[i] = 0;
  }
}

void PascalSoften_Apply(PascalSoften place, uint32_t *pixels, int width, int height, int pitch) {
  enum { kGap = 60 }; /* after so many frames the last picture is of something else */
  RecompFlashGuard **guard = &s_guards[place];
  if (!g_pascal_config.less_flashing) {
    recomp_flash_guard_reset(*guard);
    return;
  }
  if (!*guard && !(*guard = recomp_flash_guard_create())) return;
  const int since = snes_frame_counter - s_shown[place];
  if (since < 0 || since > kGap) recomp_flash_guard_reset(*guard);
  s_shown[place] = snes_frame_counter;
  recomp_flash_guard_apply(*guard, pixels, width, height, (size_t)pitch * sizeof(*pixels));
}
