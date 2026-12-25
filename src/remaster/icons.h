#pragma once
#include "remaster/paint.h"

/* Small pictures made of dots: the marks on the maps and in lists, and the moon. */
typedef enum PascalIcon {
  kPascalIcon_None,
  kPascalIcon_Exit,
  kPascalIcon_StairsUp,
  kPascalIcon_StairsDown,
  kPascalIcon_Lift,
  kPascalIcon_Warp,
  kPascalIcon_Hole,
  kPascalIcon_Turner,
  kPascalIcon_Poison,
  kPascalIcon_Hurts,
  kPascalIcon_Terminal,
  kPascalIcon_Heart,
  kPascalIcon_Cross,
  kPascalIcon_Torii,
  kPascalIcon_Star,
  kPascalIcon_Sword,
  kPascalIcon_Shield,
  kPascalIcon_Bottle,
  kPascalIcon_Gem,
  kPascalIcon_Mug,
  kPascalIcon_Cup,
  kPascalIcon_Person,
  kPascalIcon_Event,
  kPascalIcon_Chest,
  kPascalIcon_Quest,
  kPascalIcon_SideQuest,
  kPascalIcon_Done,
  kPascalIcon_Entrance,
  kPascalIcon_Here,
  kPascalIcon_Arrow,
  kPascalIcon_Up,
  kPascalIcon_Down,
  kPascalIcon_Bead,
  kPascalIcon_Needle,
} PascalIcon;

/* Around x, y and about `size` across, in whole pixels. */
void PascalIcon_Draw(PascalPaint *p, PascalIcon icon, float x, float y, float size, uint32_t color);
/* The same after so many quarter turns to the right. */
void PascalIcon_DrawTurned(PascalPaint *p, PascalIcon icon, float x, float y, float size, uint32_t color, int turns);
/* `phase` as the game counts: 0 new, 8 full, 15 the last. */
void PascalIcon_Moon(PascalPaint *p, float x, float y, float size, int phase);
