#pragma once
#include <stdbool.h>

struct SDL_Window;
union SDL_Event;

/* Asks for the name and the password of the player's account at RetroAchievements, in the settings. Everything that is
 * typed goes here for as long as it lasts. */

typedef enum PascalSignInField { kPascalSignIn_None, kPascalSignIn_Name, kPascalSignIn_Password } PascalSignInField;

void PascalSignIn_Attach(struct SDL_Window *window);
void PascalSignIn_Ask(void);
/* In every turn of the host's loop. */
void PascalSignIn_Poll(void);
/* Leaves it, and forgets the password. */
void PascalSignIn_Stop(void);
/* On to the password, or sends both. */
void PascalSignIn_Enter(void);
PascalSignInField PascalSignIn_Field(void);
const char *PascalSignIn_Name(void);
int PascalSignIn_PasswordLength(void); /* in letters */
bool PascalSignIn_HandleEvent(const union SDL_Event *event);
