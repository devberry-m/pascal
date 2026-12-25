#pragma once
#include "patches/game_state.h"
#include "ui/canvas.h"

/* Overlay colours, which follow the high contrast setting. */
uint32_t PascalPanel_Back(void);
uint32_t PascalPanel_Text(void);
uint32_t PascalPanel_Dim(void);

/* Full-screen map of the area around the player that they have visited. */
void PascalAutomap_Draw(PascalCanvas *c, const PascalGameState *s);
/* What the item under the cursor of the equipment list would change. False when that list is
 * not open. `out` has room for all figures, changed or not. */
enum { kPascalStatChanges = 10 };
typedef struct PascalStatChange {
  const char *name;
  int now, then;
} PascalStatChange;
bool PascalStatPreview_Read(PascalStatChange *out);
/* The same for any piece of equipment on one of the four people, given by the offset of their record. */
void PascalStatPreview_Try(int record, int item, PascalStatChange *out);
/* In the equipment list: what the item under the cursor would change. False when
 * that list is not open. */
bool PascalStatPreview_Draw(PascalCanvas *c);
