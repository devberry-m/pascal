#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Achievements of two kinds. Both are rules about the game's memory, which the Recomp Achievements library (libs/)
 * checks once a frame.
 *
 * Those of RecompLauncher: it sends their list when it starts the program, and shows and keeps what is unlocked.
 *
 * Those of RetroAchievements for the original game, in casual mode, for players who sign in with their account there.
 * The launcher learns nothing of them. They only count while the rules of the game are the original ones, see
 * PascalOptions_OtherRules. */

/* Once a frame, before the game runs it. */
void PascalAchievements_Frame(void);
/* In every turn of the host's loop while the game stands still, for what is on its way to or from the server. */
void PascalAchievements_Idle(void);
/* A save file was read. */
void PascalAchievements_SaveLoaded(void);
/* A save state was loaded or a moment rewound to. `resumed`: only to go on where the program was closed. */
void PascalAchievements_StateLoaded(bool resumed);
/* The console was reset. */
void PascalAchievements_Restarted(void);
void PascalAchievements_Quit(void);

/* ---- The account at RetroAchievements ---- */

/* The answer comes later, as a change of these. Only a token is kept, never the password. */
void PascalAchievements_SignIn(const char *name, const char *password);
void PascalAchievements_SignOut(void);
bool PascalAchievements_IsSignedIn(void);
/* The name, or what is still going on, in a few words. */
const char *PascalAchievements_Account(void);
/* A sentence on how things stand, or "". Valid until the next call. */
const char *PascalAchievements_Status(void);

/* ---- Their list, once it is there ---- */

typedef struct PascalAchievement {
  char group[32], title[96], about[256], progress[32]; /* such as "12/30", or "" */
  int points;
  bool unlocked;
} PascalAchievement;

/* The list is read anew when something was unlocked, and by this for the progress. */
void PascalAchievements_Read(void);
int PascalAchievements_Count(void);
const PascalAchievement *PascalAchievements_At(int index);

/* ---- News for the player ---- */

typedef struct PascalToast { char title[128], text[256]; int points, unlocks; } PascalToast;

/* What is to be shown now, or NULL, and how much of its time is over, from 0 to 1. Its time begins with the first
 * call. */
const PascalToast *PascalAchievements_Toast(float *over);
