#include "patches/auto_walk.h"

#include <stdint.h>
#include <stdlib.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/places.h"
#include "game_rtl.h"
#include "patches/game_state.h"

enum { kButton_Up = 0x0800, kButton_Down = 0x0400, kButton_Left = 0x0200, kButton_Right = 0x0100 };
enum { kMode = 0x0400, kInBattle = 0x0040, kInCity = 0x0404, kFacing = 0x040D };

static struct {
  bool on, city, has_goal;
  int goal_x, goal_y;
  int x, y, direction; /* where the party was last seen standing, and the way it was sent */
  int left;            /* steps to go when it last stood still */
  int held, away;      /* frames the button is down, and frames since the party stood still */
  PascalWalkEnd end;
} s_walk;

static bool Position(int *x, int *y) {
  if (!s_walk.city) return PascalPlaces_Here(x, y);
  PascalCity_Here(x, y);
  return true;
}

static bool Outdoors(void) {
  PascalGameState state;
  PascalGameState_Read(&state);
  return state.outdoors;
}

/* The next direction to the goal, 0 to 3 from north, or -1. */
static int Next(int x, int y) {
  static uint8_t way[1024];
  const int length = s_walk.city ? PascalCity_Route(x, y, s_walk.goal_x, s_walk.goal_y, way, sizeof(way))
                                 : PascalPlaces_Route(x, y, s_walk.goal_x, s_walk.goal_y, way, sizeof(way), true);
  s_walk.left = length;
  return length > 0 ? way[0] : -1;
}

/* What happens on the last step, such as stairs that lead on, is what the player came for. */
static void End(PascalWalkEnd end) {
  s_walk.on = false;
  s_walk.end = end == kPascalWalkEnd_Interrupted && s_walk.left <= 1 ? kPascalWalkEnd_Arrived : end;
  if (s_walk.end == kPascalWalkEnd_Arrived) s_walk.has_goal = false;
}

/* Without the map nobody could choose a goal or see one. */
static bool IsOffered(void) {
  return g_pascal_config.auto_walk && PascalConfig_IsWide() && g_pascal_config.area_map != kPascalAreaMap_Off;
}

bool PascalWalk_Active(void) { return s_walk.on; }

void PascalWalk_Forget(void) { s_walk.on = s_walk.has_goal = false, s_walk.end = kPascalWalkEnd_None; }

void PascalWalk_Interrupt(void) {
  if (s_walk.on) End(kPascalWalkEnd_Interrupted);
}

PascalWalkEnd PascalWalk_TakeEnd(void) {
  const PascalWalkEnd end = s_walk.end;
  s_walk.end = kPascalWalkEnd_None;
  return end;
}

bool PascalWalk_Resume(void) {
  int x, y;
  if (!IsOffered() || !s_walk.has_goal || Outdoors() != s_walk.city || !Position(&x, &y) || Next(x, y) < 0) return false;
  s_walk.on = true, s_walk.end = kPascalWalkEnd_None;
  s_walk.x = x, s_walk.y = y, s_walk.direction = -1, s_walk.held = s_walk.away = 0;
  return true;
}

bool PascalWalk_Start(int x, int y) {
  s_walk.has_goal = true, s_walk.city = Outdoors(), s_walk.goal_x = x, s_walk.goal_y = y;
  return PascalWalk_Resume();
}

static int Buttons(void) {
  enum { kLongestPause = 900, kLongestPress = 40 }; /* crossing the sea takes a while */
  static const int kPress[4] = {kButton_Up, kButton_Right, kButton_Down, kButton_Left};
  static const int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  int x, y;
  if (g_ram[kMode] & kInBattle || Outdoors() != s_walk.city) return End(kPascalWalkEnd_Interrupted), 0;
  if (!PascalGameState_Idle()) {
    s_walk.held = 0;
    if (++s_walk.away > kLongestPause) End(kPascalWalkEnd_Interrupted);
    return 0;
  }
  s_walk.away = 0;
  if (!Position(&x, &y)) return End(kPascalWalkEnd_Interrupted), 0;
  if (x == s_walk.goal_x && y == s_walk.goal_y) return s_walk.left = 0, End(kPascalWalkEnd_Arrived), 0;
  if (x != s_walk.x || y != s_walk.y) {
    /* Streets bend, but no step leads far away, and in a dungeon it is known where it leads. */
    const int dx = x - s_walk.x, dy = y - s_walk.y;
    const bool expected = s_walk.direction >= 0 && (s_walk.city ? abs(dx) <= 2 && abs(dy) <= 2
                                                                : dx == kStep[s_walk.direction][0] &&
                                                                    dy == kStep[s_walk.direction][1]);
    if (!expected) return End(kPascalWalkEnd_Interrupted), 0;
    s_walk.x = x, s_walk.y = y, s_walk.held = 0;
  }
  const int direction = Next(x, y);
  if (direction < 0 || ++s_walk.held > kLongestPress) return End(kPascalWalkEnd_NoWay), 0;
  s_walk.direction = direction;
  if (s_walk.city) return kPress[direction];
  return kPress[(direction - (g_ram[kFacing] & 3)) & 3]; /* ahead, to the right, around, to the left */
}

uint16_t PascalWalk_Buttons(uint16_t pressed) {
  if (!IsOffered()) s_walk.on = false; /* just switched off */
  if (!s_walk.on) return pressed;
  if (!pressed) return (uint16_t)Buttons();
  End(kPascalWalkEnd_Player);
  return pressed;
}

void PascalWalk_Rollback(PascalRollback *r) {
  typedef struct Saved {
    int goal_x, goal_y, x, y, direction, left, held, away, end;
    uint8_t on, city, has_goal, spare;
  } Saved;
  Saved s = {s_walk.goal_x, s_walk.goal_y, s_walk.x, s_walk.y, s_walk.direction,
             s_walk.left, s_walk.held, s_walk.away, (int)s_walk.end,
             s_walk.on, s_walk.city, s_walk.has_goal, 0};
  PascalRollback_Move(r, &s, sizeof(s));
  if (r->in && r->ok) {
    s_walk.goal_x = s.goal_x, s_walk.goal_y = s.goal_y;
    s_walk.x = s.x, s_walk.y = s.y, s_walk.direction = s.direction;
    s_walk.left = s.left, s_walk.held = s.held, s_walk.away = s.away;
    s_walk.end = (PascalWalkEnd)s.end;
    s_walk.on = s.on != 0, s_walk.city = s.city != 0, s_walk.has_goal = s.has_goal != 0;
  }
}
