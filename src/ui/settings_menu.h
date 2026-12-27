#pragma once
#include <stdbool.h>

#include "config/options.h"

union SDL_Event;

/* The settings menu, opened and closed with Esc or a controller (menu_pad.h), and the page with the presets, which
 * also greets a new player. The game is paused while either is open. remaster/options.h draws them. */

typedef enum PascalPress {
  kPascalPress_Up, kPascalPress_Down, kPascalPress_Left, kPascalPress_Right,
  kPascalPress_Previous, kPascalPress_Next, /* group */
  kPascalPress_Accept, kPascalPress_Back,
} PascalPress;

/* Where the cursor is. */
typedef enum PascalMenuPlace {
  kPascalMenuPlace_Groups, kPascalMenuPlace_Rows, kPascalMenuPlace_Buttons,        /* of the settings */
  kPascalMenuPlace_Language, kPascalMenuPlace_Cards, kPascalMenuPlace_CardButtons, /* of the presets */
} PascalMenuPlace;

/* What a click hits. `by` is a step of the value, or 0. */
typedef struct PascalMenuTarget {
  PascalMenuPlace place;
  int index; /* the group, row, card or button */
  int by;
  bool around;
} PascalMenuTarget;

enum { kPascalMenuButtons = 4 };

typedef struct PascalMenuView {
  bool presets;              /* the page with the presets, not the settings */
  bool begun;                 /* the game is running; false for a new player */
  bool chosen;                /* there is a preset in force; false until a new player has chosen one */
  PascalMenuPlace place;
  PascalGroup group;
  int row;                    /* in the group */
  PascalPreset card;         /* the one looked at */
  int button;                 /* the one under the cursor, if it is there */
  int buttons;
  const char *names[kPascalMenuButtons];
  bool sandbox;               /* the Demo Sandbox is running */
  const char *about;          /* what the button under the cursor does, if that needs saying, or NULL */
  const char *question; /* what the option in this row asks before it changes, or NULL */
} PascalMenuView;

bool PascalMenu_IsOpen(void);
bool PascalMenu_Open(void);
void PascalMenu_Close(void);
void PascalMenu_View(PascalMenuView *out);
/* One press while the menu is open. */
void PascalMenu_Press(PascalPress press);
bool PascalMenu_HandleEvent(const union SDL_Event *event);
/* Host hook: nonzero asks the host to switch between paused and running. */
int PascalMenu_PollPause(int paused);
/* Reads out what the cursor is on. To be called for every picture that shows the menu. */
void PascalMenu_Speak(void);
