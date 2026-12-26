#include "patches/game_state.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "game_rtl.h"

/* WRAM offsets from $7E0000. */
enum {
  kInCity = 0x0404,       /* 0 in first-person areas */
  kMoney = 0x0405,        /* 32-bit */
  kMagnetite = 0x0409,    /* 32-bit */
  kFacing = 0x040D,
  kMoon = 0x040F,         /* phase in the high nibble, steps in the low */
  kHeroName = 0x0410,
  kMapX = 0x070C,
  kMapY = 0x070D,
  kCityX = 0x07F5,        /* top bit is a flag */
  kCityY = 0x07F6,
  kHeroAlignment = 0x101C,
  kTaskBank = 0x1900,     /* resume address of each cooperative task */
  kTaskAddress = 0x190C,
  kVisited = 0x3000,      /* one bit per square, 16 bytes per row, MSB first */
};

/* Where the main game task sleeps while it waits for the player. */
enum {
  kWait_Walking = 0x00C38A,
  kWait_CityMap = 0x0280D6,
  kWait_Menu = 0x00902F,  /* COMP, battle and status menus */
  kWait_List = 0x02C90C,  /* choices inside a text box */
};

static uint32_t Read32(int at) {
  return g_ram[at] | g_ram[at + 1] << 8 | g_ram[at + 2] << 16 |
         (uint32_t)g_ram[at + 3] << 24;
}

/* The game keeps no single "current screen" variable, so remember when it last
 * reached the first of the waits above. Counting guest frames gives the same
 * answer however often this is asked, and a loaded state starts afresh. */
static bool s_exploring;
static int s_last_walked;

static bool IsExploring(void) {
  /* A step or turn is shorter than this, the turn about longest of all. */
  enum { kStepFrames = 64 };
  const int since = snes_frame_counter - s_last_walked;
  if (since < 0 || since > kStepFrames) s_exploring = false;
  for (int task = 0; task < 3; task++) {
    const int at = kTaskAddress + 2 * task;
    switch (g_ram[at] | g_ram[at + 1] << 8 | g_ram[kTaskBank + task] << 16) {
      case kWait_Walking:
        s_exploring = true;
        s_last_walked = snes_frame_counter;
        break;
      case kWait_CityMap:
      case kWait_Menu:
      case kWait_List: s_exploring = false; break;
    }
  }
  return s_exploring;
}

PascalAlignment PascalGameState_AlignmentOf(int value) {
  return value < 0x70 ? kPascalAlignment_Law : value < 0x91 ? kPascalAlignment_Neutral : kPascalAlignment_Chaos;
}

void PascalGameState_Read(PascalGameState *s) {
  s->outdoors = g_ram[kInCity] != 0;
  s->exploring = IsExploring();
  s->in_game = g_ram[kHeroName] != 0x00 && g_ram[kHeroName] != 0xFF;
  s->x = s->outdoors ? g_ram[kCityX] & 0x7F : g_ram[kMapX];
  s->y = g_ram[s->outdoors ? kCityY : kMapY];
  s->facing = g_ram[kFacing] & 3;
  s->moon = g_ram[kMoon] >> 4;
  s->money = Read32(kMoney);
  s->magnetite = Read32(kMagnetite);
  s->alignment_value = g_ram[kHeroAlignment] | g_ram[kHeroAlignment + 1] << 8;
  s->alignment = PascalGameState_AlignmentOf(s->alignment_value);
}

bool PascalGameState_Idle(void) {
  const int at = kTaskAddress + 2; /* the second task runs the scenes */
  const int wait = g_ram[at] | g_ram[at + 1] << 8 | g_ram[kTaskBank + 1] << 16;
  return wait == kWait_Walking || wait == kWait_CityMap;
}

bool PascalGameState_Visited(int x, int y) {
  if (x < 0 || y < 0 || x >= PASCAL_MAP_WIDTH || y >= PASCAL_MAP_HEIGHT) return false;
  return g_ram[kVisited + y * (PASCAL_MAP_WIDTH / 8) + x / 8] & 0x80 >> (x & 7);
}

/* Two bytes per square: the sides, two bits each with north on top, then the
 * kind of square in the low nibble. */
static uint8_t MapByte(int x, int y, int which) {
  return *RomPtr(0x048000 + (y & (PASCAL_MAP_HEIGHT - 1)) * PASCAL_MAP_WIDTH * 2 +
                 (x & (PASCAL_MAP_WIDTH - 1)) * 2 + which);
}

PascalRoom PascalGameState_Room(int x, int y) {
  switch (MapByte(x, y, 1) & 15) {
    case 7: return kPascalRoom_Exit;
    case 8: case 9: return kPascalRoom_Stairs;
    case 12: return kPascalRoom_Lift;
    default: return kPascalRoom_Plain;
  }
}

void PascalGameState_Forget(void) {
  s_exploring = false;
  s_last_walked = 0;
}

void PascalGameState_Rollback(PascalRollback *r) {
  int s[2] = {s_exploring, s_last_walked};
  PascalRollback_Move(r, s, sizeof(s));
  if (r->in && r->ok) s_exploring = s[0] != 0, s_last_walked = s[1];
}
