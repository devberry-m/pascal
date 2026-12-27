#pragma once
#include <stdbool.h>
#include <stdint.h>

/* What the player taps on a second screen, done with the game's own buttons: the cursor goes there step by step, and
 * then the choice is confirmed. Any button of the player ends it. */

struct PascalPage;

typedef enum PascalTapKind {
  kPascalTap_Nothing,
  kPascalTap_Own,    /* nothing of the game's: `index` means something to who drew it */
  kPascalTap_Press,  /* a button of the console, its bit in `index` */
  kPascalTap_Button, /* a button on the page */
  kPascalTap_Row,    /* a line of the open list */
} PascalTapKind;

typedef struct PascalTap {
  PascalTapKind kind;
  int index;
  int first, last; /* of a line, these columns, or -1 */
} PascalTap;

enum { kPascalPress_A = 0x0080, kPascalPress_B = 0x8000 };

/* With `confirm` the choice is also made, not only looked at. */
void PascalTap_Start(PascalTap tap, bool confirm);
bool PascalTap_Active(void);
/* Whether the game's cursor is there already. */
bool PascalTap_IsChosen(PascalTap tap);
/* Where the cursor is. To be called with every page that is read. */
void PascalTap_See(const struct PascalPage *page);
/* The buttons the game is to see, from those of the player. To be called once a frame. */
uint16_t PascalTap_Buttons(uint16_t pressed);
void PascalTap_Forget(void);
struct PascalRollback;
void PascalTap_Rollback(struct PascalRollback *r);
