#include "ui/presence.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "game/places.h"
#include "patches/game_state.h"
#include "remaster/ui.h"
#include "ui/sandbox.h"

static const char *Place(const PascalGameState *state) {
  int x, y;
  if (state->outdoors) {
    PascalCity_Here(&x, &y);
    return PascalCity_District(x, y);
  }
  return PascalPlaces_Here(&x, &y) ? PascalPlaces_NameAt(x, y) : "";
}

void PascalPresence_Read(PascalPresence *out) {
  enum { kHeroLevel = 0x100A };
  PascalGameState state;
  PascalGameState_Read(&state);
  *out = (PascalPresence){{0}, {0}};
  if (PascalSandbox_IsOn() || !state.in_game) {
    snprintf(out->place, sizeof(out->place), "%s", PascalSandbox_IsOn() ? "Demo Sandbox" : "Title screen");
    return;
  }
  /* Part of the Cathedral is named after the side whose route leads there: "Cathedral: Law". */
  const char *place = Place(&state);
  snprintf(out->place, sizeof(out->place), "%.*s", (int)strcspn(place, ":"), place);
  if (!out->place[0]) snprintf(out->place, sizeof(out->place), "Tokyo");
  char moon[24];
  PascalUi_MoonText(state.moon, moon, sizeof(moon));
  moon[0] = (char)tolower((unsigned char)moon[0]);
  snprintf(out->more, sizeof(out->more), "Level %d, %s", g_ram[kHeroLevel], moon);
}
