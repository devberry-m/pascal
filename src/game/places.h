#pragma once
#include <stdbool.h>
#include <stdint.h>

/* What is where: the squares of every building and dungeon, what stands on them, and the city.
 * Nothing here changes the game's memory, and everything may be called on any frame.
 *
 * All dungeons share one grid of 128 by 64 squares. An area is one floor of one place on it.
 * Directions are 0 north, 1 east, 2 south, 3 west, as in the game.
 * The names come from translations/en/places.txt; without that file they are empty, never NULL.
 *
 * Much of this is hidden from the player in the original. Show it only for squares that
 * PascalPlaces_Visited() knows, or a map gives away traps, one-way walls and events. */

enum { kPascalMapWidth = 128, kPascalMapHeight = 64, kPascalNoArea = -1 };

/* ---- The grid ---- */

/* False for the filling between the floors. */
bool PascalPlaces_Used(int x, int y);
/* The game's own record of where the party has been. It writes nothing down in dreams. */
bool PascalPlaces_Visited(int x, int y);
/* Unlit: the player sees nothing but black here. */
bool PascalPlaces_Dark(int x, int y);
/* False where the hero's computer does not work, so no demon can be called or sent back. */
bool PascalPlaces_ComputerWorks(int x, int y);
/* The square the party stands on. False on the city map. */
bool PascalPlaces_Here(int *x, int *y);

typedef enum PascalWall {
  kPascalWall_Open,
  kPascalWall_Wall,
  kPascalWall_Door,
  kPascalWall_Hidden,     /* looks like a wall, but the party can walk through it: always into a hole or warp */
  kPascalWall_OneWayOut,  /* the party can leave here, but not come back */
  kPascalWall_OneWayIn,   /* a wall from this square, but the party can come in through it */
} PascalWall;
PascalWall PascalPlaces_Side(int x, int y, int direction);
/* What the view shows on that side, judged from this square alone, as the game does. */
typedef enum PascalLook { kPascalLook_Open, kPascalLook_Wall, kPascalLook_Hidden, kPascalLook_Door } PascalLook;
PascalLook PascalPlaces_LooksLike(int x, int y, int direction);

/* A side as the player knows it: a passage nobody has used looks like a wall, and a one-way door like an open side. */
PascalWall PascalPlaces_SideKnown(int x, int y, int direction);

/* ---- Areas ---- */

/* The area of a square, or kPascalNoArea. Squares of an area lie together, except in a few places
 * where one floor is split into parts far from each other. */
int PascalPlaces_Area(int x, int y);
const char *PascalPlaces_AreaName(int area);
/* The name for one square: a few areas hold two places, such as the hero's home and the neighbor's. */
const char *PascalPlaces_NameAt(int x, int y);
/* The floor as the game writes it: "B1", "2F", "45F". out holds at least 5 characters. */
void PascalPlaces_FloorLabel(int area, char *out, int size);
/* Floors count from 1 above the ground and from -1 below it. */
int PascalPlaces_Floor(int area);
/* The floor the party is on, or 0 on the city map. */
int PascalPlaces_CurrentFloor(void);
/* The smallest box around all squares of an area, both ends included. */
bool PascalPlaces_AreaBounds(int area, int *left, int *top, int *right, int *bottom);
/* All floors of the same place, from the top down. Returns their number. */
int PascalPlaces_Floors(int area, int *areas, int max);
/* True once the party has been on any square of the area. */
bool PascalPlaces_AreaVisited(int area);
/* True once the party has walked every square of a place, on all its floors. Small places do not count, and holes and
 * warps, which nobody sees before stepping on them, may be left out. */
bool PascalPlaces_WalkedAll(void);

/* ---- What is on a square ---- */

typedef enum PascalPlaceKind {
  kPascalPlace_None,
  /* Ways to somewhere else. */
  kPascalPlace_Exit,
  kPascalPlace_StairsUp,
  kPascalPlace_StairsDown,
  kPascalPlace_Lift,
  kPascalPlace_Warp,
  kPascalPlace_Hole,
  kPascalPlace_Door,          /* a door that asks, or that something keeps shut */
  /* Floors that do something to the party. */
  kPascalPlace_Turner,        /* turns it in some direction */
  kPascalPlace_Poison,
  kPascalPlace_HurtsNotChaos, /* hurts everyone in the party who does not lean to chaos */
  kPascalPlace_HurtsNotLaw,
  /* Services. */
  kPascalPlace_Terminal,
  kPascalPlace_Healer,
  kPascalPlace_MessianChurch,
  kPascalPlace_GaianTemple,
  kPascalPlace_CathedralOfShadows,
  kPascalPlace_WeaponShop,
  kPascalPlace_ArmorShop,
  kPascalPlace_ItemShop,
  kPascalPlace_JewelShop,
  kPascalPlace_Bar,
  kPascalPlace_Cafe,
  /* People and things. */
  kPascalPlace_Person,
  kPascalPlace_Event,
  kPascalPlace_Jewel,         /* one jewel, there as long as the party does not own its kind */
  kPascalPlace_Chest,
  kPascalPlace_Trigger,       /* nothing to see: the story takes note that the party came by */
  kPascalPlace_Sign,          /* the writing on a door, read from this square */
  kPascalPlace_Count
} PascalPlaceKind;

typedef enum PascalWay { kPascalWay_None, kPascalWay_Dungeon, kPascalWay_City } PascalWay;

typedef struct PascalPlace {
  PascalPlaceKind kind;
  const char *name;
  int x, y;
  int side;          /* only when the party looks in this direction, or -1 */
  bool secret;       /* the game gives no hint of it before the party steps on it */
  bool story;        /* what is here changes with the story; everything below holds for now */
  bool empty;        /* nobody is here any more, or the chest is open */
  PascalWay target;  /* where it leads: a square, or a crossing in the city */
  int to_x, to_y;
  int to_side;       /* where the party looks then, or -1: it keeps its direction */
  int shop;          /* the game's number of the shop, or -1 */
  int terminal;      /* index into terminal.XX of names.txt, or -1 */
  int needs;         /* the item without which it stays shut, or -1 */
  int item;          /* chest or jewel: the item, or -1 */
  int money, magnetite; /* chest: what else may be in it */
  bool trapped;      /* chest: holds a trap */
} PascalPlace;

/* The main thing on a square. False if there is nothing. */
bool PascalPlaces_At(int x, int y, PascalPlace *out);
/* Everything on a square: a chest may lie beside something else, and people may stand on several
 * sides. The main thing comes first. Returns the number of entries written. */
int PascalPlaces_List(int x, int y, PascalPlace *out, int max);
/* The stops of the lift on this square, from the top down, in kPascalWay_Dungeon form. The targets are
 * the lift's own squares; the party then steps out on to the square in front. */
int PascalPlaces_LiftStops(int x, int y, PascalPlace *out, int max);

/* What a shop sells: item numbers. Returns how many were written. */
int PascalPlaces_ShopItems(int shop, uint8_t *items, int max);

/* The quickest walk between two squares of one floor, through open sides, doors and known hidden passages; turns take
 * time as well, from the way the party looks if it stands on the first square. It keeps off squares that do something
 * to
 * the party, other than the goal, and passes people without looking at them, and squares where the story does
 * something,
 * where it can. With visited_only, it uses only squares the party has been on, the goal included. Directions
 * are sides, 0 to 3 from north. Writes up to max of them and returns the length, or -1. */
int PascalPlaces_Route(int from_x, int from_y, int to_x, int to_y, uint8_t *directions, int max, bool visited_only);

/* ---- The city ---- */

/* City squares have the coordinates the game uses. Before the war, y runs from 128 to 175;
 * afterwards from 0 to 111, and the flood keeps the coordinates. */
typedef enum PascalWorld {
  kPascalWorld_BeforeWar, kPascalWorld_Ruins, kPascalWorld_RoppongiOpen, kPascalWorld_Flood
} PascalWorld;
PascalWorld PascalCity_World(void);
void PascalCity_Bounds(int *left, int *top, int *right, int *bottom);
/* The party's square. It keeps the last one while the party is inside. */
void PascalCity_Here(int *x, int *y);

typedef enum PascalCityKind {
  kPascalCity_None,      /* outside the map */
  kPascalCity_Ground,    /* open land, woods and hills */
  kPascalCity_Buildings,
  kPascalCity_Railway,   /* and raised roads */
  kPascalCity_Rubble,    /* and ruined houses */
  kPascalCity_Water,
  kPascalCity_Road,
  kPascalCity_Entrance,
  kPascalCity_Spot,      /* something happens here */
} PascalCityKind;

typedef struct PascalCityTile {
  PascalCityKind kind;
  bool walkable;         /* the party can stand on it now */
  bool sea_route;        /* water that only the party's mount can cross */
  uint16_t picture;      /* the game's number for the picture of this square */
} PascalCityTile;
PascalCityTile PascalCity_Tile(int x, int y);
/* The name of the district, as the game shows it, in modern spelling. */
const char *PascalCity_District(int x, int y);
/* The game's number for it, or -1 outside the map. */
int PascalCity_DistrictNumber(int x, int y);

typedef struct PascalEntrance {
  int x, y;
  int to_x, to_y, to_side;
  int area;
  const char *name;
  bool open;             /* false while the story, a missing item or the flood keeps it shut */
  bool reachable;        /* streets lead there from the party's square, open or not */
  bool visited;          /* the party has been on the square behind it */
} PascalEntrance;
/* All ways into buildings on the map of today, shut ones included. Returns their number. */
int PascalCity_Entrances(PascalEntrance *out, int max);
/* The shortest walk through the city that keeps off entrances and squares where something happens, other
 * than the goal: which of up, right, down and left (0 to 3) to press for every step. Streets bend, so a
 * step may go diagonally. Writes up to max directions and returns the length, or -1. */
int PascalCity_Route(int from_x, int from_y, int to_x, int to_y, uint8_t *directions, int max);
/* What happens on a kPascalCity_Spot square. */
bool PascalCity_SpotAt(int x, int y, PascalPlace *out);
