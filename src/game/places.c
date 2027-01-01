#include "game/places.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"

/* WRAM offsets from $7E0000. */
enum {
  kInCity = 0x0404,        /* 0 in first-person areas */
  kGuardA = 0x0584,        /* while either of the two is not 0, floors cannot hurt the party */
  kGuardB = 0x0588,
  kMapX = 0x070C,
  kMapY = 0x070D,
  kFormerAllies = 0x07E2,  /* demons the party left behind, one byte each, 0xFF for none */
  kFormerAllySlots = 8,
  kCityX = 0x07F5,         /* the top bit is a flag */
  kCityY = 0x07F6,
  kBag = 0x0780,           /* the party's things: item, count */
  kBagSlots = 30,
  kFlags = 0x07C0,         /* the marks of the story: bit n & 7 of byte n >> 3 */
  kParty = 0x0700,         /* who walks in front: offsets into the list below, two bytes each */
  kMembers = 0x1000,       /* 0x60 bytes for everyone: status at 2, alignment at 0x1C */
  kMemberBytes = 0x60,
  kMostMembers = 16,
  kVisited = 0x3000,       /* one bit per square, 16 bytes per row, the leftmost square on top */
  kOpened = 0x3400,        /* one bit per chest, the first one lowest */
};

/* ROM. Every table of events begins with the x and y of its square and ends with a byte $FF. */
enum {
  kRomGrid = 0x048000,     /* two bytes per square: its four sides, then what kind it is */
  kRomBlocks = 0x04C000,   /* for every 4 by 4 squares: number of the place, floor */
  kRomWarps = 0x0792E5,    /* x, y of the target */
  kRomStairs = 0x079478,
  kRomPeople = 0x0798E1,   /* seen from one side: message */
  kRomSigns = 0x079AD6,    /* seen from one side: which writing */
  kRomHoles = 0x079EFD,
  kRomExits = 0x07A264,    /* city x with the top bit set, city y; or two squares, before and after the war */
  kRomRooms = 0x07A40D,    /* message */
  kRomLifts = 0x07A9BA,    /* shaft */
  kRomShafts = 0x07AA1E,   /* pointers to lists of floor, x, y, look */
  kRomChests = 0x07AAC0,   /* seen from one side: look and contents, amount */
  kRomFloorNames = 0x07EF4E, /* three tiles each */
  kRomShops = 0x03A1EA,    /* pointers to a count, less one, and item numbers */
  kRomMessageSets = 0x0396FF, /* pointers to lists of group and number, one list for each set */
  kRomEntrances = 0x02B5C3, /* city x, y, then x, facing and y inside */
  kRomSpots = 0x02C824,    /* city x, y, message */
  kRomDistricts = 0x02AFD3, /* the district of every 8 by 8 city squares */
  kRomPatchesBeforeWar = 0x028C70, /* flag, first and last picture, source: pictures that a flag changes */
  kRomPatchesAfterWar = 0x028C8A,
};

/* The low four bits of a square's second byte. */
enum {
  kSquare_Plain, kSquare_Turner, kSquare_Poison, kSquare_HurtsNotChaos, kSquare_HurtsNotLaw, kSquare_Hole,
  kSquare_Warp, kSquare_Exit, kSquare_Up, kSquare_Down, kSquare_Sign, kSquare_Person, kSquare_Lift,
  kSquare_RoomA, kSquare_RoomB, kSquare_Trigger,
};

enum {
  kFlag_War = 0x2F,          /* the great destruction has happened */
  kFlag_RoppongiOpen = 0x57,
  kFlag_Flood = 0x9E,
  kFlag_Turtle = 0xA2,       /* either lets the party cross the water */
  kFlag_Octopus = 0xA6,
};

enum { kSquares = kPascalMapWidth * kPascalMapHeight };

static const int8_t kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

static uint8_t Rom(uint32_t address) { return *RomPtr(address); }
static int Word(uint32_t address) { return Rom(address) | Rom(address + 1) << 8; }
static bool Flag(int n) { return g_ram[kFlags + (n >> 3 & 31)] >> (n & 7) & 1; }
static bool Inside(int x, int y) { return x >= 0 && y >= 0 && x < kPascalMapWidth && y < kPascalMapHeight; }
static int Sides(int x, int y) { return Rom(kRomGrid + y * 256 + x * 2); }
static int Look(int x, int y) { return Rom(kRomGrid + y * 256 + x * 2 + 1); }
static int Block(int x, int y) { return Word(kRomBlocks + (y >> 2) * 64 + (x >> 2) * 2); }

/* ---- Names ---- */

enum { kMaxNames = 1024, kNameBytes = 16384 };
enum { kKey_Area, kKey_Floor, kKey_Part, kKey_Kind, kKey_Shop, kKey_Sign, kKey_District, kKey_Event };

static struct { uint32_t key; uint16_t at; } s_names[kMaxNames];
static int s_name_count;
static char s_text[kNameBytes];
static int s_text_size;

static const char *const kKindKeys[kPascalPlace_Count] = {
  [kPascalPlace_Exit] = "exit", [kPascalPlace_StairsUp] = "stairs_up", [kPascalPlace_StairsDown] = "stairs_down",
  [kPascalPlace_Lift] = "lift", [kPascalPlace_Warp] = "warp", [kPascalPlace_Hole] = "hole",
  [kPascalPlace_Door] = "door", [kPascalPlace_Turner] = "turner", [kPascalPlace_Poison] = "poison",
  [kPascalPlace_HurtsNotChaos] = "hurts_not_chaos", [kPascalPlace_HurtsNotLaw] = "hurts_not_law",
  [kPascalPlace_Terminal] = "terminal", [kPascalPlace_Healer] = "healer",
  [kPascalPlace_MessianChurch] = "messian_church", [kPascalPlace_GaianTemple] = "gaian_temple",
  [kPascalPlace_CathedralOfShadows] = "shadows", [kPascalPlace_WeaponShop] = "weapon_shop",
  [kPascalPlace_ArmorShop] = "armor_shop", [kPascalPlace_ItemShop] = "item_shop",
  [kPascalPlace_JewelShop] = "jewel_shop", [kPascalPlace_Bar] = "bar", [kPascalPlace_Cafe] = "cafe",
  [kPascalPlace_Person] = "person", [kPascalPlace_Event] = "event", [kPascalPlace_Jewel] = "jewel",
  [kPascalPlace_Chest] = "chest", [kPascalPlace_Trigger] = "trigger", [kPascalPlace_Sign] = "sign",
};

/* The address of a message: a set, then a group of it, then its number there. 0 if it cannot be one. */
static uint32_t MessageAddress(int set, int group, int number) {
  static const uint8_t kGroups[4] = {13, 11, 32, 11};
  if (set < 0 || set > 3 || group >= kGroups[set]) return 0;
  const uint32_t bank = (uint32_t)(8 + set) << 16;
  const int table = Word(bank | 0x8000 | group * 2);
  const int entry = table + number * 2;
  if (table < 0x8000 || entry > 0xFFFE) return 0;
  const int at = Word(bank | (uint32_t)entry);
  return at < 0x8000 ? 0 : bank | (uint32_t)at;
}

/* The same for the numbers that the event tables hold. */
static uint32_t EventAddress(int word, int *group) {
  const int list = Word(kRomMessageSets + (word >> 14) * 2);
  const int at = list + (word & 0x3FFF) * 2;
  if (list < 0x8000 || at > 0xFFFE) return 0;
  *group = Rom(0x030000 | at);
  return MessageAddress(word >> 14, *group, Rom(0x030001 + at));
}

static void AddName(uint32_t key, const char *name) {
  const int size = (int)strlen(name) + 1;
  if (s_name_count == kMaxNames || s_text_size + size > kNameBytes) return;
  memcpy(s_text + s_text_size, name, (size_t)size);
  s_names[s_name_count].key = key;
  s_names[s_name_count++].at = (uint16_t)s_text_size;
  s_text_size += size;
}

static uint32_t Key(int type, int number) { return (uint32_t)type << 28 | (uint32_t)number; }

static void ReadLine(char *line) {
  line[strcspn(line, "\r\n")] = 0;
  char *name = strchr(line, ' ');
  if (line[0] == '#' || !name) return;
  *name++ = 0;
  unsigned a, b, c, d;
  char word[24];
  if (sscanf(line, "area.%2x.%2x", &a, &b) == 2) AddName(Key(kKey_Floor, (int)(b << 8 | a)), name);
  else if (sscanf(line, "area.%2x", &a) == 1) AddName(Key(kKey_Area, (int)a), name);
  else if (sscanf(line, "part.%u-%u.%u-%u", &a, &b, &c, &d) == 4)
    AddName(Key(kKey_Part, (int)((a & 127) | (b & 127) << 7 | (c & 63) << 14 | (d & 63) << 20)), name);
  else if (sscanf(line, "shop.%2x", &a) == 1) AddName(Key(kKey_Shop, (int)a), name);
  else if (sscanf(line, "sign.%2x", &a) == 1) AddName(Key(kKey_Sign, (int)a), name);
  else if (sscanf(line, "district.%2x", &a) == 1) AddName(Key(kKey_District, (int)a), name);
  else if (sscanf(line, "event.%1x.%2x.%2x", &a, &b, &c) == 3)
    AddName(Key(kKey_Event, (int)(MessageAddress((int)a, (int)b, (int)c) & 0xFFFFFF)), name);
  else if (sscanf(line, "kind.%23s", word) == 1)
    for (int kind = 1; kind < kPascalPlace_Count; kind++)
      if (kKindKeys[kind] && !strcmp(kKindKeys[kind], word)) AddName(Key(kKey_Kind, kind), name);
}

static int CompareNames(const void *a, const void *b) {
  const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
  return x < y ? -1 : x > y;
}

/* The name for a key, or NULL. Reads the file at the first call. */
static const char *Name(int type, int number) {
  static bool tried;
  if (!tried) {
    tried = true;
    FILE *file = fopen("translations/en/places.txt", "r");
    char line[128];
    while (file && fgets(line, sizeof(line), file)) ReadLine(line);
    if (file) fclose(file);
    qsort(s_names, (size_t)s_name_count, sizeof(s_names[0]), CompareNames);
  }
  const uint32_t key = Key(type, number);
  int low = 0, high = s_name_count;
  while (low < high) {
    const int middle = (low + high) / 2;
    if (s_names[middle].key < key) low = middle + 1;
    else high = middle;
  }
  return low < s_name_count && s_names[low].key == key ? s_text + s_names[low].at : NULL;
}

static const char *KindName(PascalPlaceKind kind) {
  const char *name = Name(kKey_Kind, kind);
  return name ? name : "";
}

/* ---- The grid ---- */

bool PascalPlaces_Used(int x, int y) { return Inside(x, y) && (Look(x, y) & 0x30) != 0x30; }

bool PascalPlaces_Visited(int x, int y) {
  return Inside(x, y) && g_ram[kVisited + y * 16 + (x >> 3)] >> (7 - (x & 7)) & 1;
}

bool PascalPlaces_Dark(int x, int y) { return PascalPlaces_Used(x, y) && Look(x, y) & 0x80; }

bool PascalPlaces_ComputerWorks(int x, int y) { return !PascalPlaces_Used(x, y) || !(Block(x, y) & 0x80); }

bool PascalPlaces_Here(int *x, int *y) {
  if (g_ram[kInCity] || !PascalPlaces_Used(g_ram[kMapX], g_ram[kMapY])) return false;
  *x = g_ram[kMapX];
  *y = g_ram[kMapY];
  return true;
}

/* The game asks only the square the party stands on whether a side can be passed. The two
 * squares beside a wall do not always agree, and that is how it builds one-way doors. */
static int SideOf(int x, int y, int direction) { return Sides(x, y) >> (6 - 2 * direction) & 3; }

PascalWall PascalPlaces_Side(int x, int y, int direction) {
  enum { kOpen, kWall, kHidden, kDoor };
  direction &= 3;
  if (!PascalPlaces_Used(x, y)) return kPascalWall_Wall;
  const int near = SideOf(x, y, direction);
  const int to_x = x + kStep[direction][0], to_y = y + kStep[direction][1];
  if (!PascalPlaces_Used(to_x, to_y)) return kPascalWall_Wall;
  const int far = SideOf(to_x, to_y, (direction + 2) & 3);
  if (near == kWall) return far == kWall ? kPascalWall_Wall : kPascalWall_OneWayIn;
  if (far == kWall) return kPascalWall_OneWayOut;
  return near == kDoor ? kPascalWall_Door : near == kHidden ? kPascalWall_Hidden : kPascalWall_Open;
}

PascalLook PascalPlaces_LooksLike(int x, int y, int direction) {
  return (PascalLook)SideOf(x & (kPascalMapWidth - 1), y & (kPascalMapHeight - 1), direction & 3);
}

PascalWall PascalPlaces_SideKnown(int x, int y, int direction) {
  const PascalWall wall = PascalPlaces_Side(x, y, direction);
  if (wall != kPascalWall_Hidden && wall != kPascalWall_OneWayIn && wall != kPascalWall_OneWayOut) return wall;
  const int to_x = x + kStep[direction & 3][0], to_y = y + kStep[direction & 3][1];
  if (PascalPlaces_Visited(to_x, to_y) && PascalPlaces_Area(to_x, to_y) == PascalPlaces_Area(x, y)) return wall;
  return wall == kPascalWall_OneWayOut ? kPascalWall_Open : kPascalWall_Wall;
}

/* ---- Areas ---- */

int PascalPlaces_Area(int x, int y) { return PascalPlaces_Used(x, y) ? Block(x, y) & 0xFF3F : kPascalNoArea; }

const char *PascalPlaces_AreaName(int area) {
  if (area < 0 || area > 0xFFFF) return "";
  const char *name = Name(kKey_Floor, area);
  if (!name) name = Name(kKey_Area, area & 0xFF);
  return name ? name : "";
}

const char *PascalPlaces_NameAt(int x, int y) {
  if (!PascalPlaces_Used(x, y)) return "";
  for (int i = 0; i < s_name_count; i++) {
    const uint32_t key = s_names[i].key;
    if (key >> 28 != kKey_Part) continue;
    if (x >= (int)(key & 127) && x <= (int)(key >> 7 & 127) && y >= (int)(key >> 14 & 63) && y <= (int)(key >> 20 & 63))
      return s_text + s_names[i].at;
  }
  return PascalPlaces_AreaName(PascalPlaces_Area(x, y));
}

void PascalPlaces_FloorLabel(int area, char *out, int size) {
  enum { kZero = 0xB3, kNine = 0xBC, kB = 0xBE, kF = 0xC1 };
  if (size <= 0) return;
  int length = 0;
  if (area >= 0 && area <= 0xFFFF) {
    /* The game's own sum, with its eight bits: floors below the ground have the top bit set. */
    const int floor = area >> 8;
    const int at = ((floor * 2 & 0xFF) + (floor & 0x80 ? 0x3C : 0) + floor) & 0x7F;
    for (int i = 0; i < 3 && length < size - 1; i++) {
      const int tile = Rom(kRomFloorNames + at + i);
      if (tile >= kZero && tile <= kNine) out[length++] = (char)('0' + tile - kZero);
      else if (tile == kB || tile == kF) out[length++] = tile == kB ? 'B' : 'F';
    }
  }
  out[length] = 0;
}

int PascalPlaces_Floor(int area) {
  char label[8];
  PascalPlaces_FloorLabel(area, label, sizeof(label));
  return label[0] == 'B' ? -atoi(label + 1) : atoi(label);
}

int PascalPlaces_CurrentFloor(void) {
  int x, y;
  return PascalPlaces_Here(&x, &y) ? PascalPlaces_Floor(PascalPlaces_Area(x, y)) : 0;
}

bool PascalPlaces_AreaBounds(int area, int *left, int *top, int *right, int *bottom) {
  int x0 = kPascalMapWidth, y0 = kPascalMapHeight, x1 = -1, y1 = -1;
  for (int y = 0; area >= 0 && y < kPascalMapHeight; y++)
    for (int x = 0; x < kPascalMapWidth; x++) {
      if (PascalPlaces_Area(x, y) != area) continue;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      y1 = y;
    }
  if (x1 < 0) return false;
  *left = x0, *top = y0, *right = x1, *bottom = y1;
  return true;
}

int PascalPlaces_Floors(int area, int *areas, int max) {
  int count = 0;
  if (area < 0 || max <= 0) return 0;
  /* Areas cover whole blocks, so one look at every block is enough. */
  for (int y = 0; y < kPascalMapHeight; y += 4)
    for (int x = 0; x < kPascalMapWidth; x += 4) {
      const int found = Block(x, y) & 0xFF3F;
      if ((found & 0xFF) != (area & 0xFF)) continue;
      int at = 0;
      const int floor = PascalPlaces_Floor(found);
      while (at < count && areas[at] != found && PascalPlaces_Floor(areas[at]) > floor) at++;
      if ((at < count && areas[at] == found) || count == max) continue;
      memmove(areas + at + 1, areas + at, (size_t)(count - at) * sizeof(*areas));
      areas[at] = found;
      count++;
    }
  return count;
}

bool PascalPlaces_AreaVisited(int area) {
  for (int y = 0; area >= 0 && y < kPascalMapHeight; y++)
    for (int x = 0; x < kPascalMapWidth; x++)
      if (PascalPlaces_Visited(x, y) && PascalPlaces_Area(x, y) == area) return true;
  return false;
}

bool PascalPlaces_WalkedAll(void) {
  enum { kPlaces = 64, kLeast = 60 };
  int squares[kPlaces] = {0};
  bool missing[kPlaces] = {false};
  for (int y = 0; y < kPascalMapHeight; y++)
    for (int x = 0; x < kPascalMapWidth; x++) {
      const int kind = Look(x, y) & 15, place = Block(x, y) & 0x3F;
      if (!PascalPlaces_Used(x, y) || kind == kSquare_Hole || kind == kSquare_Warp) continue;
      squares[place]++;
      if (!PascalPlaces_Visited(x, y)) missing[place] = true;
    }
  for (int i = 0; i < kPlaces; i++)
    if (squares[i] >= kLeast && !missing[i]) return true;
  return false;
}

/* ---- What an event does ---- */

/* Events are small programs, mostly text. This follows one with the marks of the story as they are
 * now and notes who speaks and which service opens, without doing any of it. Where the player or
 * luck decides, it reads on as the game does for "no", and tries "yes" only to see where a door leads. */
typedef struct Event {
  const char *name;   /* with its mark, see places.txt */
  bool nobody, story;
  int scene, host;    /* the picture shown, and who stands in it */
  int shop, bar, number;
  int item, needs;
  PascalWay target;
  int to_x, to_y, to_side;
} Event;

enum {
  kCommand_IfFlag = 0xD2, kCommand_Goto = 0xD3, kCommand_Sprite = 0xD6, kCommand_Scene = 0xD7, kCommand_List = 0xD8,
  kCommand_IfNoItem = 0xDD, kCommand_Item = 0xE1, kCommand_Shop = 0xEA, kCommand_YesNo = 0xF8, kCommand_More = 0xFE,
  kCommand_End = 0xFF,
  /* After kCommand_More. */
  kMore_Service = 0x17, kMore_Go = 0x1A, kMore_GoInside = 0x1B, kMore_Jump = 0x1D, kMore_Choices = 0x30,
  kMore_FormerAlly = 0x41, kMore_Bar = 0x4F,
};

/* How many bytes follow a command. */
static int CommandSize(uint32_t at, int code) {
  static const uint8_t kSizes[0x30] = {
    [0x00] = 1, [0x01] = 1, [0x02] = 2, [0x03] = 1, [0x04] = 1, [0x05] = 1, [0x09] = 4, [0x0A] = 3, [0x0B] = 4,
    [0x0C] = 3, [0x0D] = 2, [0x0E] = 4, [0x10] = 1, [0x11] = 1, [0x13] = 1, [0x14] = 1, [0x15] = 2, [0x17] = 1,
    [0x19] = 2, [0x1A] = 1, [0x1B] = 4, [0x22] = 1, [0x27] = 2, [0x28] = 1, [0x2D] = 1,
  };
  static const uint8_t kMoreSizes[0x73] = {
    [0x00] = 2, [0x01] = 1, [0x02] = 1, [0x03] = 1, [0x04] = 2, [0x05] = 3, [0x06] = 2, [0x07] = 1, [0x08] = 2,
    [0x09] = 1, [0x0A] = 2, [0x0B] = 2, [0x0C] = 1, [0x0D] = 2, [0x13] = 1, [0x14] = 1, [0x15] = 2, [0x16] = 1,
    [0x17] = 1, [0x18] = 1, [0x1A] = 6, [0x1B] = 6, [0x1C] = 1, [0x1D] = 2, [0x1E] = 1, [0x1F] = 1, [0x20] = 1,
    [0x21] = 1, [0x22] = 1, [0x23] = 1, [0x24] = 1, [0x25] = 1, [0x26] = 1, [0x27] = 1, [0x2B] = 1, [0x2C] = 1,
    [0x2D] = 1, [0x2E] = 3, [0x2F] = 2, [0x30] = 1, [0x31] = 1, [0x33] = 2, [0x34] = 1, [0x35] = 1, [0x3A] = 2,
    [0x3C] = 1, [0x3D] = 1, [0x3E] = 2, [0x40] = 1, [0x41] = 2, [0x44] = 1, [0x45] = 2, [0x46] = 1, [0x48] = 1,
    [0x49] = 1, [0x4A] = 1, [0x4B] = 1, [0x4C] = 1, [0x4E] = 1, [0x4F] = 1, [0x51] = 1, [0x52] = 1, [0x56] = 1,
    [0x58] = 2, [0x5B] = 1, [0x5C] = 2, [0x5F] = 1, [0x67] = 1, [0x68] = 1, [0x69] = 1, [0x6A] = 1, [0x6B] = 1,
    [0x6C] = 1, [0x70] = 1, [0x72] = 1,
  };
  if (code < 0xD0) return 0;
  const int first = Rom(at + 1);
  switch (code) {
    case kCommand_Sprite: return Rom(at + 2) ? 4 : 2;
    case kCommand_Scene: return first >= 0x80 && first < 0xFF ? 2 : 1;
    case kCommand_List: return 1 + 2 * (first + 1);
    case kCommand_More:
      if (first == kMore_Choices && Rom(at + 2)) {
        int size = 2;
        while (size < 64 && Rom(at + 1 + (uint32_t)size) != 0xFF) size++;
        return size + 1;
      }
      return 1 + (first < (int)sizeof(kMoreSizes) ? kMoreSizes[first] : 0);
    default: return kSizes[code - 0xD0];
  }
}

static void ReadEvent(int word, Event *event) {
  enum { kMostCommands = 3000 };
  *event = (Event){.scene = -1, .host = -1, .shop = -1, .bar = -1, .number = -1, .item = -1, .needs = -1};
  int group = 0;
  uint32_t at = EventAddress(word, &group);
  bool asked = false;
  for (int count = 0; at && count < kMostCommands; count++) {
    if ((at & 0xFFFF) > 0xFF00) return;
    /* The last name on the way counts, but a thing or person of its own keeps its name. */
    const char *name = asked ? NULL : Name(kKey_Event, (int)at);
    if (name && name[0] == '-') event->nobody = true;
    else if (name && !(event->name && strchr("*=#", event->name[0])))
      event->name = name, event->nobody = false;
    const int code = Rom(at), size = CommandSize(at, code);
    const int a = Rom(at + 1), b = Rom(at + 2), c = Rom(at + 3);
    int jump = -1;
    switch (code) {
      case kCommand_End: return;
      case kCommand_List: return;
      case kCommand_IfFlag:
        event->story = true;
        if (Flag(a)) jump = b;
        break;
      case kCommand_Goto: jump = a; break;
      case kCommand_YesNo:
        if (!asked) jump = a;
        asked = true;
        break;
      case kCommand_Item: event->item = a; break;
      case kCommand_IfNoItem: event->needs = a; break;
      case kCommand_Shop: event->shop = a; return;
      case kCommand_Scene:
        if (asked) break;
        event->scene = a;
        event->host = size == 2 ? b : -1;
        break;
      case kCommand_More:
        if (a == kMore_Service) event->number = b;
        else if (a == kMore_Bar) event->bar = b;
        else if (a == kMore_FormerAlly) {
          /* A demon that was once in the party waits here, unless none was left behind for this place. */
          event->story = true;
          if (b >= kFormerAllySlots || g_ram[kFormerAllies + b] == 0xFF) jump = c;
        }
        else if (a == kMore_Jump) {
          at = EventAddress(b | c << 8, &group);
          continue;
        }
        else if (a == kMore_Go || a == kMore_GoInside) {
          event->target = b & 0x80 ? kPascalWay_City : kPascalWay_Dungeon;
          event->to_x = b & 0x7F;
          event->to_y = b & 0x80 ? c : c & 63;
          event->to_side = b & 0x80 ? -1 : c >> 6;
          return;
        }
        break;
      default: break;
    }
    at = jump < 0 ? at + 1 + (uint32_t)size : MessageAddress((int)(at >> 16) - 8, group, jump);
  }
}

/* ---- What is on a square ---- */

/* The entry of a table for each square, found once: most tables are searched by every square of a map. */
static uint16_t s_entry[kSquares], s_chest[kSquares];

static int TableOf(int kind, int *size) {
  switch (kind) {
    case kSquare_Hole: *size = 6; return kRomHoles;
    case kSquare_Warp: *size = 6; return kRomWarps;
    case kSquare_Exit: *size = 8; return kRomExits;
    case kSquare_Up:
    case kSquare_Down: *size = 6; return kRomStairs;
    case kSquare_Lift: *size = 3; return kRomLifts;
    case kSquare_RoomA:
    case kSquare_RoomB:
    case kSquare_Trigger: *size = 4; return kRomRooms;
    default: *size = 0; return 0;
  }
}

/* Entries are kept as their offset in the bank, 0 where a square has none. */
static void FindEntries(void) {
  enum { kMostEntries = 1000 };
  static const uint8_t kTables[] = {kSquare_Hole, kSquare_Warp, kSquare_Exit, kSquare_Up, kSquare_Lift, kSquare_RoomA};
  static bool done;
  if (done) return;
  done = true;
  for (int i = 0; i < (int)sizeof(kTables); i++) {
    int size, own;
    int at = TableOf(kTables[i], &size);
    for (int n = 0; n < kMostEntries && Rom((uint32_t)at) != 0xFF; n++, at += size) {
      const int x = Rom((uint32_t)at), y = Rom((uint32_t)at + 1);
      if (!PascalPlaces_Used(x, y) || TableOf(Look(x, y) & 15, &own) != TableOf(kTables[i], &own)) continue;
      uint16_t *entry = &s_entry[y * kPascalMapWidth + x];
      if (!*entry) *entry = (uint16_t)at;   /* the game takes the first that fits */
    }
  }
  for (int n = 0, at = kRomChests; n < kMostEntries && Rom((uint32_t)at) != 0xFF; n++, at += 4) {
    const int x = Rom((uint32_t)at), y = Rom((uint32_t)at + 1) & 63;
    if (Inside(x, y) && !s_chest[y * kPascalMapWidth + x]) s_chest[y * kPascalMapWidth + x] = (uint16_t)(n + 1);
  }
}

static PascalPlace Blank(int x, int y, PascalPlaceKind kind) {
  return (PascalPlace){.kind = kind, .name = KindName(kind), .x = x, .y = y, .side = -1, .to_side = -1,
                       .shop = -1, .terminal = -1, .needs = -1, .item = -1};
}

/* Stairs, lifts, warps and holes name no direction: the party goes on looking the way it did. */
static void LeadTo(PascalPlace *place, int x, int y) {
  place->target = kPascalWay_Dungeon;
  place->to_x = x & 127;
  place->to_y = y & 63;
  place->to_side = -1;
}

int PascalPlaces_ShopItems(int shop, uint8_t *items, int max) {
  enum { kShops = 35 };
  if (shop < 0 || shop >= kShops) return 0;
  const int list = Word(kRomShops + (uint32_t)shop * 2);
  if (list < 0x8000 || list > 0xFF00) return 0;
  const int count = Rom(0x030000u | (uint32_t)list) + 1;
  int written = 0;
  for (; written < count && written < max; written++) items[written] = Rom(0x030001u + (uint32_t)(list + written));
  return written;
}

static PascalPlaceKind ShopKind(int shop) {
  enum { kFirstArmor = 0x60, kFirstOther = 0xB0 };
  uint8_t first;
  if (!PascalPlaces_ShopItems(shop, &first, 1)) return kPascalPlace_ItemShop;
  return first < kFirstArmor ? kPascalPlace_WeaponShop :
         first < kFirstOther ? kPascalPlace_ArmorShop : kPascalPlace_ItemShop;
}

static bool Owns(int item) {
  for (int slot = 0; slot < kBagSlots; slot++)
    if (g_ram[kBag + slot * 2] == item && g_ram[kBag + slot * 2 + 1]) return true;
  return false;
}

static PascalPlace EventPlace(int x, int y, int word) {
  enum { kScene_Shadows, kScene_Church, kScene_Temple, kScene_Healer, kScene_Terminal, kHost_Barman = 0x19,
         kHost_Rag = 0x25, kJewels = 1 << 16 | 10 };
  Event event;
  ReadEvent(word, &event);
  int group = 0;
  const uint32_t at = EventAddress(word, &group);
  const int id = at ? (int)((at >> 16) - 8) << 16 | group : -1;
  PascalPlaceKind kind = kPascalPlace_None;
  if (event.shop >= 0) kind = ShopKind(event.shop);
  else if (event.scene == kScene_Shadows) kind = kPascalPlace_CathedralOfShadows;
  else if (event.scene == kScene_Terminal && event.number >= 0) kind = kPascalPlace_Terminal;
  else if (event.scene == kScene_Church && event.number >= 0) kind = kPascalPlace_MessianChurch;
  else if (event.scene == kScene_Temple && event.number >= 0) kind = kPascalPlace_GaianTemple;
  else if (event.scene == kScene_Healer && event.number >= 0) kind = kPascalPlace_Healer;
  else if (event.host == kHost_Rag) kind = kPascalPlace_JewelShop;
  else if (event.bar == 0) kind = kPascalPlace_Cafe;
  else if (event.bar > 0 || event.host == kHost_Barman) kind = kPascalPlace_Bar;
  else if (id == kJewels) kind = kPascalPlace_Jewel;
  PascalPlace place = Blank(x, y, kind);
  place.story = event.story;
  if (kind == kPascalPlace_Jewel) {
    place.item = event.item;
    place.empty = event.item < 0 || Owns(event.item);
    place.secret = true;
  } else {
    place.needs = event.needs;
  }
  if (kind == kPascalPlace_Terminal) place.terminal = event.number;
  if (event.shop >= 0) {
    const char *name = Name(kKey_Shop, event.shop);
    place.shop = event.shop;
    if (name) place.name = name;
  }
  /* A door moves the party on. A talk may move it too, back to where it came from. */
  const char *name = event.name;
  const bool door = name ? name[0] == '#' : event.target != kPascalWay_None;
  const bool thing = name && (name[0] == '*' || name[0] == '+');
  if (name && strchr("*=#+", name[0])) name++;
  if (!kind) {
    place.kind = door ? kPascalPlace_Door : !name && !event.nobody ? kPascalPlace_Trigger :
                 thing ? kPascalPlace_Event : kPascalPlace_Person;
    place.name = name ? name : KindName(place.kind);
    place.empty = event.nobody;
    if (place.kind == kPascalPlace_Trigger) place.secret = true;
    if (place.kind == kPascalPlace_Door && event.target) {
      place.target = event.target;
      place.to_x = event.to_x, place.to_y = event.to_y, place.to_side = event.to_side;
    }
  } else if (kind == kPascalPlace_Jewel && name) {
    place.name = name;
  }
  return place;
}

/* What the square itself does, whichever way the party looks. */
static bool SquarePlace(int x, int y, PascalPlace *out) {
  static const uint8_t kKinds[16] = {
    [kSquare_Turner] = kPascalPlace_Turner, [kSquare_Poison] = kPascalPlace_Poison,
    [kSquare_HurtsNotChaos] = kPascalPlace_HurtsNotChaos, [kSquare_HurtsNotLaw] = kPascalPlace_HurtsNotLaw,
    [kSquare_Hole] = kPascalPlace_Hole, [kSquare_Warp] = kPascalPlace_Warp, [kSquare_Exit] = kPascalPlace_Exit,
    [kSquare_Up] = kPascalPlace_StairsUp, [kSquare_Down] = kPascalPlace_StairsDown, [kSquare_Lift] = kPascalPlace_Lift,
  };
  const int square = Look(x, y) & 15;
  FindEntries();
  const int entry = s_entry[y * kPascalMapWidth + x];
  const uint32_t at = 0x070000u | (uint32_t)entry;
  if (square >= kSquare_RoomA) {
    if (!entry) return false;
    *out = EventPlace(x, y, Word(at + 2));
    if (square == kSquare_Trigger) out->secret = true;
    return true;
  }
  if (!kKinds[square]) return false;
  *out = Blank(x, y, (PascalPlaceKind)kKinds[square]);
  switch (square) {
    case kSquare_Turner: case kSquare_Poison: case kSquare_HurtsNotChaos: case kSquare_HurtsNotLaw:
      out->secret = true;
      break;
    case kSquare_Hole: case kSquare_Warp:
      out->secret = true;
      if (entry) LeadTo(out, Rom(at + 2), Rom(at + 3));
      break;
    case kSquare_Up: case kSquare_Down:
      if (entry) LeadTo(out, Rom(at + 2), Rom(at + 3));
      break;
    case kSquare_Exit:
      if (!entry) break;
      if (Rom(at + 2) & 0x80) {
        out->target = kPascalWay_City;
        out->to_x = Rom(at + 2) & 127;
        out->to_y = Rom(at + 3);
      } else {
        /* Two ways out of the Shinjuku underground lead to a street that the war destroys. */
        out->story = true;
        const uint32_t to = at + (Flag(kFlag_War) ? 5 : 2);
        LeadTo(out, Rom(to), Rom(to + 1));
      }
      break;
    default: break;
  }
  return true;
}

static bool ChestPlace(int x, int y, PascalPlace *out) {
  enum { kItem, kMoney, kMagnetite, kTrap };
  FindEntries();
  const int number = s_chest[y * kPascalMapWidth + x] - 1;
  if (number < 0 || !(Look(x, y) & 0x40)) return false;
  const uint32_t at = kRomChests + (uint32_t)number * 4;
  const int contents = Rom(at + 2) & 15, amount = Rom(at + 3);
  *out = Blank(x, y, kPascalPlace_Chest);
  out->side = Rom(at + 1) >> 6;
  out->secret = true;
  out->empty = g_ram[kOpened + (number >> 3)] >> (number & 7) & 1;
  if (contents == kItem) out->item = amount;
  if (contents == kMoney) out->money = amount * 32;
  if (contents == kMagnetite) out->magnetite = amount * 16;
  out->trapped = contents == kTrap;
  return true;
}

int PascalPlaces_List(int x, int y, PascalPlace *out, int max) {
  enum { kMostEntries = 1000 };
  if (!PascalPlaces_Used(x, y) || max <= 0) return 0;
  int count = SquarePlace(x, y, out) ? 1 : 0;
  const int square = Look(x, y) & 15;
  if (square == kSquare_Person || square == kSquare_Sign) {
    const bool person = square == kSquare_Person;
    const int size = person ? 4 : 3;
    uint32_t at = person ? kRomPeople : kRomSigns;
    int seen = 0;
    for (int n = 0; n < kMostEntries && count < max && Rom(at) != 0xFF; n++, at += (uint32_t)size) {
      const int side = Rom(at + 1) >> 6;
      if (Rom(at) != x || (Rom(at + 1) & 63) != y || seen >> side & 1) continue;
      seen |= 1 << side;
      if (person) {
        out[count] = EventPlace(x, y, Word(at + 2));
      } else {
        enum { kNewSigns = 15, kFirstNew = 4 };
        const int sign = Rom(at + 2);
        out[count] = Blank(x, y, kPascalPlace_Sign);
        /* After the war four signs read differently. */
        const char *name = Name(kKey_Sign, sign < kFirstNew && Flag(kFlag_War) ? sign + kNewSigns : sign);
        if (name) out[count].name = name;
        out[count].story = sign < kFirstNew;
      }
      out[count++].side = side;
    }
  }
  if (count < max && ChestPlace(x, y, &out[count])) count++;
  return count;
}

bool PascalPlaces_At(int x, int y, PascalPlace *out) { return PascalPlaces_List(x, y, out, 1) == 1; }

int PascalPlaces_LiftStops(int x, int y, PascalPlace *out, int max) {
  enum { kShafts = 10, kMostStops = 32 };
  if (!PascalPlaces_Used(x, y) || (Look(x, y) & 15) != kSquare_Lift) return 0;
  FindEntries();
  const int entry = s_entry[y * kPascalMapWidth + x];
  const int shaft = entry ? Rom((0x070000u | (uint32_t)entry) + 2) & 15 : kShafts;
  if (shaft >= kShafts) return 0;
  uint32_t at = 0x070000u | (uint32_t)Word(kRomShafts + (uint32_t)shaft * 2);
  if ((at & 0xFFFF) < 0x8000 || (at & 0xFFFF) > 0xFF00) return 0;
  int count = 0;
  for (int n = 0; n < kMostStops && count < max && Rom(at) != 0xFF; n++, at += 4) {
    out[count] = Blank(x, y, kPascalPlace_Lift);
    LeadTo(&out[count++], Rom(at + 1), Rom(at + 2));
  }
  return count;
}

/* ---- Walking ---- */

/* The floors that hurt spare those who lean far enough to one side. They look at everyone in the
 * party, up to the first who is down, and take a quarter of the health of each of the others. */
static bool Hurts(int square) {
  enum { kPlaces = 6, kDown = 0xC000, kChaosFrom = 0x91, kLawBelow = 0x70 };
  for (int place = 0; place < kPlaces; place++) {
    const int member = g_ram[kParty + place * 2] | g_ram[kParty + place * 2 + 1] << 8;
    if (member >= kMostMembers * kMemberBytes || member % kMemberBytes) break;
    const uint8_t *it = &g_ram[kMembers + member];
    if ((it[2] | it[3] << 8) & kDown) break;
    const int alignment = it[0x1C] | it[0x1D] << 8;
    if (square == kSquare_HurtsNotChaos ? alignment < kChaosFrom : alignment >= kLawBelow) return true;
  }
  return false;
}

/* True if the party had better not step here on its way to somewhere else. */
static bool Avoid(int x, int y, bool past_events) {
  const bool guarded = g_ram[kGuardA] || g_ram[kGuardA + 1] || g_ram[kGuardB] || g_ram[kGuardB + 1];
  const int square = Look(x, y) & 15;
  switch (square) {
    case kSquare_Plain: case kSquare_Sign: case kSquare_Person: return false;
    case kSquare_Poison: return !guarded;
    case kSquare_HurtsNotChaos: case kSquare_HurtsNotLaw: return !guarded && Hurts(square);
    case kSquare_RoomA: case kSquare_RoomB: case kSquare_Trigger: return !past_events;
    default: return true;
  }
}

/* True if someone stands at this side of the square and speaks to a party that looks that way. */
static bool SpokenTo(int x, int y, int side) {
  enum { kMostPeople = 300 };
  if ((Look(x, y) & 15) != kSquare_Person) return false;
  uint32_t at = kRomPeople;
  for (int n = 0; n < kMostPeople && Rom(at) != 0xFF; n++, at += 4)
    if (Rom(at) == x && Rom(at + 1) == (side << 6 | y)) return true;
  return false;
}

/* A party that stands on a square and looks to one of four sides. */
enum { kStates = kSquares * 4 };
static uint8_t s_came[kStates];  /* the side it looked to one step earlier, plus 1 */
static uint16_t s_spent[kStates]; /* the time until then */

/* The time of a turn before a step, compared with the step itself. Coming to a door only to turn away from it looks
 * like a mistake, so that counts a little too. */
enum { kStepTime = 4, kTurnTime = 6, kDoorTime = 3 };
static int TurnTime(int x, int y, int from, int to) {
  if (from == to) return 0;
  const int door = PascalPlaces_Side(x, y, from) == kPascalWall_Door ? kDoorTime : 0;
  return door + ((from ^ to) == 2 ? 2 * kTurnTime : kTurnTime);
}

/* Finds the quickest way to every square within reach. The queue holds a state once at most. */
static void Search(int start, int facing, bool visited_only, int goal, bool past_people, bool past_events) {
  static uint16_t queue[kStates];
  static bool queued[kStates];
  const int area = PascalPlaces_Area(start % kPascalMapWidth, start / kPascalMapWidth);
  memset(s_spent, 0xFF, sizeof(s_spent));
  int head = 0, tail = 0, count = 0;
  for (int side = 0; side < 4; side++) {
    if (facing >= 0 && side != facing) continue;
    s_spent[start * 4 + side] = 0;
    queue[tail++] = (uint16_t)(start * 4 + side);
    count++;
  }
  while (count) {
    const int state = queue[head], at = state / 4, looks = state & 3;
    head = (head + 1) % kStates, count--, queued[state] = false;
    if (at == goal) continue;
    const int x = at % kPascalMapWidth, y = at / kPascalMapWidth;
    for (int side = 0; side < 4; side++) {
      const PascalWall way = PascalPlaces_Side(x, y, side);
      if (way == kPascalWall_Wall || way == kPascalWall_OneWayIn) continue;
      const int nx = x + kStep[side][0], ny = y + kStep[side][1], next = ny * kPascalMapWidth + nx;
      const int spent = s_spent[state] + kStepTime + (at == start && facing < 0 ? 0 : TurnTime(x, y, looks, side));
      /* Two floors touch in a few places; the game shows them as one, but a map does not. */
      if (spent >= s_spent[next * 4 + side] || PascalPlaces_Area(nx, ny) != area) continue;
      if (visited_only && !PascalPlaces_Visited(nx, ny)) continue; /* the goal too: it may be a hole */
      if (next != goal && Avoid(nx, ny, past_events)) continue;
      if (!past_people && (SpokenTo(x, y, side) || (next != goal && SpokenTo(nx, ny, side)))) continue;
      const int to = next * 4 + side;
      s_came[to] = (uint8_t)(looks + 1), s_spent[to] = (uint16_t)spent;
      if (queued[to]) continue;
      queued[to] = true, queue[tail] = (uint16_t)to, tail = (tail + 1) % kStates, count++;
    }
  }
}

/* The quickest way to arrive at a square: the state there, or -1. */
static int Arrival(int goal) {
  int best = -1;
  for (int state = goal * 4; state < goal * 4 + 4; state++)
    if (s_spent[state] != 0xFFFF && (best < 0 || s_spent[state] < s_spent[best])) best = state;
  return best;
}

int PascalPlaces_Route(int from_x, int from_y, int to_x, int to_y, uint8_t *directions, int max, bool visited_only) {
  enum { kPartyFacing = 0x040D };
  if (!PascalPlaces_Used(from_x, from_y) || !PascalPlaces_Used(to_x, to_y)) return -1;
  if (PascalPlaces_Area(from_x, from_y) != PascalPlaces_Area(to_x, to_y)) return -1;
  const int start = from_y * kPascalMapWidth + from_x, goal = to_y * kPascalMapWidth + to_x;
  if (start == goal) return 0;
  int x, y;
  const int facing = PascalPlaces_Here(&x, &y) && x == from_x && y == from_y ? g_ram[kPartyFacing] & 3 : -1;
  /* Best where nobody speaks and nothing happens, then past people, then past the squares of the story as well,
   * such as a door that asks before it opens. */
  int end = -1;
  for (int care = 0; care < 3 && end < 0; care++) {
    Search(start, facing, visited_only, goal, care > 0, care > 1);
    end = Arrival(goal);
  }
  if (end < 0) return -1;
  int length = 0;
  for (int pass = 0; pass < 2; pass++) {
    int left = length;
    for (int at = end; at / 4 != start;) {
      const int side = at & 3;
      if (!pass) length++;
      else if (--left < max) directions[left] = (uint8_t)side;
      at = (at / 4 - kStep[side][0] - kStep[side][1] * kPascalMapWidth) * 4 + s_came[at] - 1;
    }
  }
  return length;
}

/* ---- The city ---- */

/* How the party walks on a square: on a road that leads up and down, sideways, both ways or slanted,
 * on open ground, on a lane between buildings, or where something happens. */
enum {
  kWalk_None, kWalk_Upright, kWalk_Level, kWalk_Crossing, kWalk_Rising, kWalk_Falling, kWalk_Ground, kWalk_Lane,
  kWalk_Spot, kWalk_Entrance, kWalk_Sea,
};

/* What the pictures show, looked at one by one. Everything that is not listed is a building. */
typedef struct Pictures { uint16_t first, last; uint8_t kind; } Pictures;

static const Pictures kBeforeWar[] = {
  {0x001, 0x001, kPascalCity_Ground}, {0x009, 0x00E, kPascalCity_Ground},
  {0x04E, 0x057, kPascalCity_Railway}, {0x058, 0x06E, kPascalCity_Water}, {0x070, 0x071, kPascalCity_Water},
  {0x07A, 0x087, kPascalCity_Ground}, {0x08A, 0x08D, kPascalCity_Ground}, {0x08E, 0x08F, kPascalCity_Water},
  {0x096, 0x097, kPascalCity_Railway}, {0x09E, 0x0B7, kPascalCity_Railway}, {0x0BB, 0x0BF, kPascalCity_Railway},
  {0x0C7, 0x0C7, kPascalCity_Railway},
};

static const Pictures kAfterWar[] = {
  {0x000, 0x001, kPascalCity_Ground}, {0x002, 0x008, kPascalCity_Road}, {0x009, 0x009, kPascalCity_Ground},
  {0x00A, 0x00A, kPascalCity_Road}, {0x00B, 0x00C, kPascalCity_Ground}, {0x00D, 0x00D, kPascalCity_Road},
  {0x00E, 0x00E, kPascalCity_Ground}, {0x010, 0x01C, kPascalCity_Road}, {0x032, 0x037, kPascalCity_Road},
  {0x038, 0x03A, kPascalCity_Rubble}, {0x03B, 0x03C, kPascalCity_Road}, {0x040, 0x05F, kPascalCity_Water},
  {0x060, 0x064, kPascalCity_Rubble}, {0x067, 0x069, kPascalCity_Rubble}, {0x06C, 0x06E, kPascalCity_Rubble},
  {0x070, 0x077, kPascalCity_Rubble}, {0x079, 0x07F, kPascalCity_Ground}, {0x080, 0x081, kPascalCity_Rubble},
  {0x082, 0x087, kPascalCity_Ground}, {0x088, 0x089, kPascalCity_Rubble}, {0x08A, 0x08C, kPascalCity_Ground},
  {0x08D, 0x08F, kPascalCity_Rubble}, {0x090, 0x091, kPascalCity_Railway}, {0x092, 0x093, kPascalCity_Rubble},
  {0x09A, 0x0A7, kPascalCity_Ground}, {0x0A8, 0x0E6, kPascalCity_Railway}, {0x0E8, 0x0F2, kPascalCity_Ground},
  {0x0F3, 0x107, kPascalCity_Water}, {0x113, 0x126, kPascalCity_Ground}, {0x13F, 0x13F, kPascalCity_Ground},
  {0x147, 0x147, kPascalCity_Rubble}, {0x148, 0x149, kPascalCity_Ground}, {0x14A, 0x14B, kPascalCity_Rubble},
  {0x14E, 0x14E, kPascalCity_Ground}, {0x151, 0x151, kPascalCity_Ground}, {0x152, 0x152, kPascalCity_Railway},
  {0x153, 0x153, kPascalCity_Rubble}, {0x154, 0x154, kPascalCity_Ground}, {0x155, 0x156, kPascalCity_Rubble},
  {0x157, 0x157, kPascalCity_Ground}, {0x15F, 0x15F, kPascalCity_Rubble}, {0x162, 0x165, kPascalCity_Road},
  {0x166, 0x167, kPascalCity_Rubble}, {0x168, 0x168, kPascalCity_Ground}, {0x169, 0x169, kPascalCity_Rubble},
  {0x16A, 0x16B, kPascalCity_Railway}, {0x16D, 0x16E, kPascalCity_Railway}, {0x16F, 0x170, kPascalCity_Rubble},
  {0x171, 0x176, kPascalCity_Ground}, {0x177, 0x177, kPascalCity_Rubble}, {0x179, 0x17A, kPascalCity_Road},
  {0x180, 0x180, kPascalCity_Ground}, {0x181, 0x183, kPascalCity_Road}, {0x186, 0x189, kPascalCity_Road},
  {0x18D, 0x190, kPascalCity_Railway}, {0x191, 0x192, kPascalCity_Rubble}, {0x193, 0x194, kPascalCity_Ground},
  {0x195, 0x195, kPascalCity_Rubble}, {0x196, 0x196, kPascalCity_Ground}, {0x197, 0x198, kPascalCity_Rubble},
  {0x19A, 0x19B, kPascalCity_Railway}, {0x19C, 0x19C, kPascalCity_Rubble}, {0x19D, 0x19E, kPascalCity_Ground},
  {0x19F, 0x1A2, kPascalCity_Road}, {0x1A3, 0x1A5, kPascalCity_Rubble}, {0x1A6, 0x1A6, kPascalCity_Ground},
  {0x1A7, 0x1A8, kPascalCity_Rubble}, {0x1A9, 0x1AC, kPascalCity_Railway}, {0x1AD, 0x1AD, kPascalCity_Ground},
  {0x1AE, 0x1B1, kPascalCity_Road}, {0x1B6, 0x1B7, kPascalCity_Railway}, {0x1B8, 0x1B8, kPascalCity_Ground},
  {0x1B9, 0x1B9, kPascalCity_Rubble}, {0x1BB, 0x1BB, kPascalCity_Ground}, {0x1BC, 0x1BD, kPascalCity_Railway},
  {0x1BF, 0x1BF, kPascalCity_Rubble}, {0x1C1, 0x1C1, kPascalCity_Ground}, {0x1C2, 0x1C2, kPascalCity_Rubble},
  {0x1C3, 0x1C3, kPascalCity_Ground}, {0x1C4, 0x1C5, kPascalCity_Rubble}, {0x1C6, 0x1C7, kPascalCity_Ground},
  {0x1C8, 0x1CA, kPascalCity_Rubble}, {0x1CB, 0x1CB, kPascalCity_Ground}, {0x1CC, 0x1CC, kPascalCity_Rubble},
  {0x1CF, 0x1D0, kPascalCity_Railway}, {0x1D1, 0x1D1, kPascalCity_Rubble}, {0x1D2, 0x1D2, kPascalCity_Railway},
  {0x1D9, 0x1E1, kPascalCity_Water}, {0x1E3, 0x1E4, kPascalCity_Road},
};

static PascalCityKind CityGround(int picture, int walk) {
  const bool before = PascalCity_World() == kPascalWorld_BeforeWar;
  if (walk > kWalk_None && walk < kWalk_Spot && walk != kWalk_Ground) return kPascalCity_Road;
  const Pictures *list = before ? kBeforeWar : kAfterWar;
  const int count = (int)(before ? sizeof(kBeforeWar) : sizeof(kAfterWar)) / (int)sizeof(*list);
  PascalCityKind kind = kPascalCity_Buildings;
  for (int i = 0; i < count; i++)
    if (picture >= list[i].first && picture <= list[i].last) kind = (PascalCityKind)list[i].kind;
  /* A shore, or the foot of a bridge, that one can stand on is mostly land. */
  if (walk == kWalk_Ground && (kind == kPascalCity_Water || kind == kPascalCity_Railway)) return kPascalCity_Ground;
  return kind;
}

/* The map is packed three deep: big squares of 2 by 2 city squares, the four pictures of each,
 * and how the party can walk over each picture. This keeps the unpacked map of one world. */
enum {
  kCityWidth = 128, kBeforeWarTop = 128, kBeforeWarBottom = 175, kAfterWarBottom = 111, kAfterWarWidth = 112,
  kMostBig = 8192, kMostPictures = 4096, kPictures = 512,
};
static uint16_t s_big[kMostBig], s_picture[kMostPictures];
static uint8_t s_walk[kPictures];
static int s_city_key = -1;

/* Kinds of ground under the party's feet, as the game counts them. Roads are 1 to 7. */

PascalWorld PascalCity_World(void) {
  return !Flag(kFlag_War) ? kPascalWorld_BeforeWar : !Flag(kFlag_RoppongiOpen) ? kPascalWorld_Ruins :
         !Flag(kFlag_Flood) ? kPascalWorld_RoppongiOpen : kPascalWorld_Flood;
}

/* Numbers of 9 or 10 bits, packed one after the other in whole groups of bytes. The word before them
 * tells how many there are. */
static void Unpack(uint32_t from, int bits, uint16_t *out, int max) {
  const int size = Word(from), group = bits == 9 ? 9 : 5, values = group * 8 / bits;
  const int groups = bits == 9 ? (size >> 4) + 1 : size >> 3;
  from += 2;
  memset(out, 0, (size_t)max * sizeof(*out));
  for (int i = 0; i < groups && (i + 1) * values <= max; i++, from += (uint32_t)group) {
    if ((from & 0xFFFF) + (uint32_t)group > 0xFFFF) return;
    uint32_t held = 0;
    int count = 0, next = 0;
    for (int byte = 0; byte < group; byte++) {
      held = held << 8 | Rom(from + (uint32_t)byte);
      count += 8;
      while (count >= bits) {
        count -= bits;
        out[i * values + next++] = (uint16_t)(held >> count & ((1u << bits) - 1));
      }
    }
  }
}

static void LoadCity(void) {
  enum { kMostPatches = 16 };
  /* Pictures of the big squares, the map, ways to walk, and the changed ways: before and after the war. */
  static const uint32_t kSources[2][4] = {
    {0x0587E0, 0x058E88, 0x058700, 0x05963C}, {0x05A830, 0x05B668, 0x05A632, 0x05E35C},
  };
  const bool after = Flag(kFlag_War);
  const uint32_t patches = after ? kRomPatchesAfterWar : kRomPatchesBeforeWar;
  int key = after;
  for (int i = 0; i < kMostPatches && Word(patches + (uint32_t)i * 8) != 0xFFFF; i++)
    if (Flag(Word(patches + (uint32_t)i * 8) & 0xFF)) key |= 2 << i;
  if (key == s_city_key) return;
  if (s_city_key < 0 || (s_city_key & 1) != after) {
    Unpack(kSources[after][0], 9, s_picture, kMostPictures);
    Unpack(kSources[after][1], 10, s_big, kMostBig);
  }
  s_city_key = key;
  for (int i = 0; i < kPictures; i++) s_walk[i] = Rom(kSources[after][2] + (uint32_t)i);
  for (int i = 0; i < kMostPatches; i++) {
    const uint32_t patch = patches + (uint32_t)i * 8;
    if (Word(patch) == 0xFFFF) break;
    if (!(key >> (i + 1) & 1)) continue;
    const int first = Word(patch + 2), end = Word(patch + 4), source = Word(patch + 6);
    for (int at = first; at < end && at < kPictures; at++)
      s_walk[at] = Rom(kSources[after][3] + (uint32_t)(source + at - first));
  }
}

void PascalCity_Bounds(int *left, int *top, int *right, int *bottom) {
  const bool before = !Flag(kFlag_War);
  *left = 0, *right = (before ? kCityWidth : kAfterWarWidth) - 1;
  *top = before ? kBeforeWarTop : 0, *bottom = before ? kBeforeWarBottom : kAfterWarBottom;
}

void PascalCity_Here(int *x, int *y) {
  *x = g_ram[kCityX] & 127;
  *y = g_ram[kCityY];
}

/* The number of the picture on a square, or -1 outside the map. */
static int CityPicture(int x, int y) {
  int left, top, right, bottom;
  PascalCity_Bounds(&left, &top, &right, &bottom);
  if (x < left || x > right || y < top || y > bottom) return -1;
  LoadCity();
  /* The map after the war is stored twice, the second time under water. */
  const int row = ((y - top) >> 1) + (PascalCity_World() == kPascalWorld_Flood ? 64 : 0);
  return s_picture[s_big[row * 64 + (x >> 1)] * 4 + (y & 1) * 2 + (x & 1)];
}

PascalCityTile PascalCity_Tile(int x, int y) {
  PascalCityTile tile = {kPascalCity_None, false, false, 0};
  const int picture = CityPicture(x, y);
  if (picture < 0 || (!picture && PascalCity_World() == kPascalWorld_BeforeWar)) return tile;
  const int walk = s_walk[picture] & 15;
  tile.picture = (uint16_t)picture;
  tile.sea_route = walk == kWalk_Sea;
  tile.walkable = (walk != kWalk_None && walk <= kWalk_Entrance) ||
                  (tile.sea_route && (Flag(kFlag_Turtle) || Flag(kFlag_Octopus)));
  tile.kind = walk == kWalk_Entrance ? kPascalCity_Entrance : walk == kWalk_Spot ? kPascalCity_Spot :
              walk == kWalk_Sea ? kPascalCity_Water : CityGround(picture, walk);
  return tile;
}

int PascalCity_DistrictNumber(int x, int y) {
  return CityPicture(x, y) < 0 ? -1 : Rom(kRomDistricts + (uint32_t)((y & 0xF8) * 2 + (x >> 3)));
}

const char *PascalCity_District(int x, int y) {
  const int number = PascalCity_DistrictNumber(x, y);
  const char *name = number < 0 ? NULL : Name(kKey_District, number);
  return name ? name : "";
}

bool PascalCity_SpotAt(int x, int y, PascalPlace *out) {
  enum { kMostSpots = 200 };
  if (PascalCity_Tile(x, y).kind != kPascalCity_Spot) return false;
  uint32_t at = kRomSpots;
  for (int i = 0; i < kMostSpots && Rom(at) != 0xFF; i++, at += 4) {
    if (Rom(at) != x || Rom(at + 1) != y) continue;
    *out = EventPlace(x, y, Word(at + 2));
    return true;
  }
  return false;
}

static const int8_t kMove[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};

/* How the party can walk on a square. */
static int Walk(int x, int y) {
  const int picture = CityPicture(x, y);
  return picture < 0 ? kWalk_None : s_walk[picture] & 15;
}

/* The game's rules for one step in the city: the direction in which the party moves when the player
 * presses up, right, down or left (0 to 3), counted clockwise in eighths from north, or -1. Roads only
 * lead along themselves, and a diagonal one turns two buttons into the same step. */
static int CityStep(int x, int y, int pressed) {
#define AT(direction) Walk(x + kMove[direction][0], y + kMove[direction][1])
#define IN(walk, set) ((set) >> (walk) & 1)
  enum {
    kStops = 1 << kWalk_Crossing | 1 << kWalk_Ground | 1 << kWalk_Spot | 1 << kWalk_Entrance,
    kUpDown = 1 << kWalk_Upright | 1 << kWalk_Crossing | 1 << kWalk_Ground | 1 << kWalk_Spot | 1 << kWalk_Sea,
    kLeftRight = 1 << kWalk_Level | 1 << kWalk_Crossing | 1 << kWalk_Ground | 1 << kWalk_Spot | 1 << kWalk_Entrance |
                 1 << kWalk_Sea,
    kFromLane = kUpDown | 1 << kWalk_Level,
    kFromStop = 1 << kWalk_Crossing | 1 << kWalk_Ground | 1 << kWalk_Lane | 1 << kWalk_Sea,
  };
  const int along = pressed & 1 ? kWalk_Level : kWalk_Upright, ahead = pressed * 2, next = AT(ahead);
  switch (Walk(x, y)) {
    case kWalk_Upright: return along == kWalk_Upright && IN(next, kUpDown) ? ahead : -1;
    case kWalk_Level: return along == kWalk_Level && IN(next, kLeftRight) ? ahead : -1;
    case kWalk_Crossing:
      if (IN(next, kStops) || next == along) return ahead;
      /* Nothing straight on: a diagonal road to either side will do. */
      for (int i = 0; i < 2; i++) {
        const int side = (ahead + (i ? 1 : 7)) & 7, found = AT(side);
        if (found == kWalk_Crossing || found == (side == 1 || side == 5 ? kWalk_Rising : kWalk_Falling)) return side;
      }
      return -1;
    case kWalk_Rising: {
      const int way = pressed < 2 ? 1 : 5, found = AT(way);
      return found == kWalk_Rising || found == kWalk_Crossing || found == kWalk_Sea ? way : -1;
    }
    case kWalk_Falling: {
      const int way = pressed == 0 || pressed == 3 ? 7 : 3, found = AT(way);
      return found == kWalk_Falling || found == kWalk_Crossing || found == kWalk_Sea ? way : -1;
    }
    case kWalk_Ground:
      return IN(next, kStops) || (next == kWalk_Sea && (Flag(kFlag_Turtle) || Flag(kFlag_Octopus))) ? ahead : -1;
    case kWalk_Sea: return IN(next, kStops) || next == kWalk_Sea ? ahead : -1;
    case kWalk_Lane: return IN(next, kFromLane) ? ahead : -1;
    case kWalk_Spot:
    case kWalk_Entrance: return IN(next, kFromStop) || next == along ? ahead : -1;
    default: return -1;
  }
#undef AT
#undef IN
}

/* Walks out from a square over all streets, up to a goal if there is one, and notes the button that
 * led into every square, plus 1. Squares where something happens end the walk. */
enum { kCityRows = 256, kCityStart = 5 };
static uint8_t s_reached[kCityRows * kCityWidth];

static void WalkCity(int from_x, int from_y, int goal) {
  static uint16_t queue[kCityRows * kCityWidth];
  const int start = from_y * kCityWidth + from_x;
  memset(s_reached, 0, sizeof(s_reached));
  s_reached[start] = kCityStart;
  queue[0] = (uint16_t)start;
  for (int head = 0, tail = 1; head < tail; head++) {
    const int x = queue[head] % kCityWidth, y = queue[head] / kCityWidth, walk = Walk(x, y);
    if (queue[head] == goal) return;
    if (head && (walk == kWalk_Spot || walk == kWalk_Entrance)) continue;
    for (int pressed = 0; pressed < 4; pressed++) {
      const int way = CityStep(x, y, pressed);
      if (way < 0) continue;
      const int next = (y + kMove[way][1]) * kCityWidth + x + kMove[way][0];
      if (s_reached[next]) continue;
      s_reached[next] = (uint8_t)(1 + pressed + way * 8);
      queue[tail++] = (uint16_t)next;
    }
  }
}

int PascalCity_Route(int from_x, int from_y, int to_x, int to_y, uint8_t *directions, int max) {
  if (CityPicture(from_x, from_y) < 0 || CityPicture(to_x, to_y) < 0) return -1;
  const int start = from_y * kCityWidth + from_x, goal = to_y * kCityWidth + to_x;
  WalkCity(from_x, from_y, goal);
  if (!s_reached[goal]) return -1;
  int length = 0;
  for (int pass = 0; pass < 2; pass++) {
    int left = length;
    for (int at = goal; at != start;) {
      const int step = s_reached[at] - 1, way = step >> 3;
      if (!pass) length++;
      else if (--left < max) directions[left] = (uint8_t)(step & 3);
      at -= kMove[way][0] + kMove[way][1] * kCityWidth;
    }
  }
  return length;
}

int PascalCity_Entrances(PascalEntrance *out, int max) {
  enum { kMostEntrances = 200 };
  int count = 0, here_x, here_y;
  PascalCity_Here(&here_x, &here_y);
  /* Where the party has never been outside, or not since the city changed, nothing can be said. */
  const bool known = Walk(here_x, here_y) != kWalk_None;
  if (known) WalkCity(here_x, here_y, -1);
  uint32_t at = kRomEntrances;
  for (int i = 0; i < kMostEntrances && count < max && Rom(at) != 0xFF; i++, at += 8) {
    PascalEntrance entrance = {.x = Rom(at), .y = Rom(at + 1), .to_x = Rom(at + 2) & 127, .to_y = Rom(at + 3) & 63,
                               .to_side = Rom(at + 3) >> 6};
    const PascalCityTile tile = PascalCity_Tile(entrance.x, entrance.y);
    if (tile.kind == kPascalCity_None) continue;
    entrance.area = PascalPlaces_Area(entrance.to_x, entrance.to_y);
    entrance.name = PascalPlaces_NameAt(entrance.to_x, entrance.to_y);
    entrance.visited = PascalPlaces_Visited(entrance.to_x, entrance.to_y);
    entrance.open = tile.kind == kPascalCity_Entrance;
    PascalPlace spot;
    /* Two doors ask first: the way in is then part of an event. */
    if (PascalCity_SpotAt(entrance.x, entrance.y, &spot))
      entrance.open = spot.target == kPascalWay_Dungeon && spot.to_x == entrance.to_x && spot.to_y == entrance.to_y &&
                      (spot.needs < 0 || Owns(spot.needs));
    entrance.reachable = known && s_reached[entrance.y * kCityWidth + entrance.x];
    out[count++] = entrance;
  }
  return count;
}
