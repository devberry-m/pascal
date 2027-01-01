#include "ui/achievements.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/options.h"
#include "mod_runtime.h"
#include "patches/run.h"
#include "rl_achievements.h"
#include "rl_retroachievements.h"
#include "script/patch_file.h"
#include "sdl_compat.h"
#include "ui/deeds.h"
#include "ui/discord.h"
#include "ui/presence.h"
#ifdef __ANDROID__
#include "ui/android.h"
#endif
#include "ui/sandbox.h"
#include "ui/speech.h"

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

static bool s_started, s_enabled;            /* the library, and in it the part for RetroAchievements */
static bool s_modded;                        /* a mod is on that is not ours */
static bool s_held;                          /* RetroAchievements checks nothing for now */
static bool s_casual;                        /* the launcher knows that this session does not count as ranked */
static bool s_save_loaded, s_went_back;      /* since the last frame */
static bool s_entered;                       /* the player has just signed in by hand */
static char s_trouble[256];                  /* why signing in or loading the list did not work */

/* ---- News ---- */

enum { kToasts = 4, kToastTime = 5000 };
static PascalToast s_toasts[kToasts];
static int s_toast_count;
static uint32_t s_toast_start; /* 0: not shown yet */

static void Announce(const char *title, const char *text, int points, int unlocks) {
  if (s_toast_count == kToasts) { /* an old save can earn many at once: the last place counts them */
    PascalToast *last = &s_toasts[kToasts - 1];
    if (!unlocks) return;
    last->points += points, last->unlocks += unlocks;
    snprintf(last->title, sizeof(last->title), "%d more achievement%s", last->unlocks, last->unlocks > 1 ? "s" : "");
    snprintf(last->text, sizeof(last->text), "RetroAchievements  \xC2\xB7  The settings have the list");
    return;
  }
  PascalToast *t = &s_toasts[s_toast_count++];
  snprintf(t->title, sizeof(t->title), "%s", title);
  snprintf(t->text, sizeof(t->text), "%s", text);
  t->points = points, t->unlocks = unlocks;
}

static void Tell(const char *text) { Announce("RetroAchievements", text, 0, 0); }

const PascalToast *PascalAchievements_Toast(float *over) {
  if (!s_toast_count) return NULL;
  const uint32_t now = (uint32_t)SDL_GetTicks();
  if (!s_toast_start) {
    char spoken[sizeof(PascalToast)];
    s_toast_start = now ? now : 1;
    snprintf(spoken, sizeof(spoken), "%s. %s", s_toasts[0].title, s_toasts[0].text);
    PascalSpeech_Say(spoken);
  }
  if (now - s_toast_start < kToastTime) {
    *over = (float)(now - s_toast_start) / kToastTime;
    return &s_toasts[0];
  }
  memmove(s_toasts, s_toasts + 1, (size_t)--s_toast_count * sizeof(*s_toasts));
  s_toast_start = 0;
  return NULL;
}

/* ---- The list ---- */

static PascalAchievement *s_list;
static int s_count, s_room;
static bool s_old = true; /* what is in there */

static void Add(const rl_ra_achievement_t *from, void *unused) {
  (void)unused;
  if (s_count == s_room) {
    const int room = s_room ? 2 * s_room : 128;
    PascalAchievement *list = realloc(s_list, (size_t)room * sizeof(*list));
    if (!list) return;
    s_list = list, s_room = room;
  }
  PascalAchievement *a = &s_list[s_count++];
  snprintf(a->group, sizeof(a->group), "%s", from->group);
  snprintf(a->title, sizeof(a->title), "%s", from->title);
  snprintf(a->about, sizeof(a->about), "%s", from->description);
  snprintf(a->progress, sizeof(a->progress), "%s", from->progress);
  a->points = (int)from->points, a->unlocked = from->unlocked != 0;
}

void PascalAchievements_Read(void) { s_old = true; }

int PascalAchievements_Count(void) {
  if (s_old) {
    s_old = false, s_count = 0;
    rl_ra_list(&Add, NULL);
  }
  return s_count;
}

const PascalAchievement *PascalAchievements_At(int index) {
  return index >= 0 && index < PascalAchievements_Count() ? &s_list[index] : NULL;
}

/* ---- RetroAchievements ---- */

/* Why nothing counts at the moment, or NULL. */
static const char *Obstacle(void) {
  static char text[256];
  char names[160];
  if (PascalSandbox_IsOn()) return "Paused in the Demo Sandbox.";
  if (s_modded) return "Paused while a mod is on.";
  if (!PascalOptions_OtherRules(names, sizeof(names))) return NULL;
  snprintf(text, sizeof(text), "Paused, because the rules differ from the original: %s.", names);
  return text;
}

static void Hold(bool on) {
  if (on == s_held) return;
  s_held = on;
  rl_ra_hold(on);
  if (!on) rl_ra_state_load(NULL, 0); /* what was counted before belongs to another moment */
  if (rl_ra_status() == RL_RA_ACTIVE) Tell(on ? Obstacle() : "Achievements count again.");
}

/* The library tries again every minute, and says so every time. */
static void Trouble(const char *text) {
  const bool same = !strcmp(s_trouble, text);
  snprintf(s_trouble, sizeof(s_trouble), "%s", text);
  s_old = true;
  if (!same && !s_entered) Tell(text); /* else the settings are open and say it */
  s_entered = false;
}

static void Notice(const rl_ra_notice_t *notice, void *unused) {
  (void)unused;
  char text[256];
  switch (notice->kind) {
    case RL_RA_NOTICE_SIGNED_IN: s_trouble[0] = 0, s_old = true; break;
    case RL_RA_NOTICE_SIGN_IN_AGAIN: case RL_RA_NOTICE_SIGN_IN_FAILED: case RL_RA_NOTICE_GAME_NOT_FOUND:
    case RL_RA_NOTICE_SERVER_ERROR:
      Trouble(notice->text);
      break;
    case RL_RA_NOTICE_GAME_READY: {
      const char *obstacle = Obstacle();
      s_trouble[0] = 0, s_old = true, s_entered = false;
      Tell(obstacle ? obstacle : notice->text);
      break;
    }
    case RL_RA_NOTICE_UNLOCK:
      s_old = true;
      snprintf(text, sizeof(text), "RetroAchievements  \xC2\xB7  %s", notice->text);
      Announce(notice->title, text, (int)notice->points, 1);
      break;
    case RL_RA_NOTICE_COMPLETED:
      Announce(notice->title, "RetroAchievements  \xC2\xB7  Every achievement unlocked", 0, 0);
      break;
    case RL_RA_NOTICE_DISCONNECTED: case RL_RA_NOTICE_RECONNECTED: Tell(notice->text); break;
    default: break;
  }
}

/* The token opens the account, so it does not go where the player's saves are shared from. */
static const char *Folder(void) {
  const char *own = getenv("SNESRECOMP_PRIVATE_DIR"); /* under Android the usual one can be seen from outside */
  return own && *own ? own : ".";
}

/* Only for who uses it: this looks for the system's library for the internet. */
static bool Enable(void) {
  enum { kRomFile = 0x180000 };
  if (s_enabled) return true;
#ifdef __ANDROID__
  rl_ra_set_http(&PascalAndroid_Request, NULL);
#endif
  rl_ra_on_notice(&Notice, NULL);
  rl_ra_set_data_dir(Folder());
  s_enabled = rl_ra_enable("Pascal", SNES_GAME_VERSION[0] >= '0' && SNES_GAME_VERSION[0] <= '9' ? SNES_GAME_VERSION
                                     : "0-" SNES_GAME_VERSION);
  const uint8_t *stock = s_enabled ? PascalPatch_Stock() : NULL; /* random items and demons change the other one */
  if (stock) rl_ra_load_game_data(stock, kRomFile);
  return s_enabled;
}

static bool WasSignedIn(void) {
  char path[1024];
  snprintf(path, sizeof(path), "%s/retroachievements.json", Folder());
  FILE *f = fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

void PascalAchievements_SignIn(const char *name, const char *password) {
  if (!s_started || !Enable()) {
    snprintf(s_trouble, sizeof(s_trouble), "This system has no library for the internet that Pascal can use (libcurl).");
    return;
  }
  s_trouble[0] = 0, s_entered = true;
  rl_ra_login(name, password);
}

void PascalAchievements_SignOut(void) {
  rl_ra_logout();
  s_trouble[0] = 0, s_old = true;
}

bool PascalAchievements_IsSignedIn(void) { return rl_ra_status() >= RL_RA_SIGNED_IN; }

const char *PascalAchievements_Account(void) {
  switch (rl_ra_status()) {
    case RL_RA_OFF: case RL_RA_SIGNED_OUT: return "Sign in";
    case RL_RA_SIGNING_IN: return "Signing in";
    default: return rl_ra_user();
  }
}

const char *PascalAchievements_Status(void) {
  static char text[256];
  int unlocked = 0, points = 0, all = 0;
  switch (rl_ra_status()) {
    case RL_RA_SIGNING_IN: return "Signing in...";
    case RL_RA_LOADING: return "Loading the achievements...";
    case RL_RA_ACTIVE: break;
    default: return s_trouble;
  }
  if (Obstacle()) return Obstacle();
  for (int i = 0; i < PascalAchievements_Count(); i++) {
    all += s_list[i].points;
    if (s_list[i].unlocked) unlocked++, points += s_list[i].points;
  }
  snprintf(text, sizeof(text), "%d of %d unlocked, %d of %d points.", unlocked, s_count, points, all);
  return text;
}

/* ---- With the game ---- */

/* The console's memory as RetroAchievements counts it: work RAM, then that of the cartridge. */
static uint32_t ReadMemory(uint32_t address, uint8_t *out, uint32_t count, void *unused) {
  enum { kWorkRam = 0x20000 };
  (void)unused;
  for (uint32_t i = 0; i < count; i++, address++) {
    if (address < kWorkRam) out[i] = g_ram[address];
    else if (g_sram && address - kWorkRam < (uint32_t)g_sram_size) out[i] = g_sram[address - kWorkRam];
    else return i;
  }
  return count;
}

/* Mods are chosen before the game starts. A line for each that is on: NAME@VERSION/PART. */
static bool HasMods(void) {
  static const char kOwn[] = "pascal.scripts@"; /* translations only */
  char list[4096];
  snes_mod_runtime_effective_set_c(list, sizeof(list));
  list[sizeof(list) - 1] = 0;
  for (char *line = strtok(list, "\n"); line; line = strtok(NULL, "\n"))
    if (strchr(line, '@') && strncmp(line, kOwn, sizeof(kOwn) - 1)) return true;
  return false;
}

static void Start(void) {
  s_started = true;
  s_modded = HasMods();
  rl_ach_set_info("pascal", SNES_GAME_VERSION);
  rl_ach_init("snes", &ReadMemory, NULL);
  if (WasSignedIn()) Enable();
}

/* The launcher keeps such unlocks, but not among those that players are compared by. This holds until the program is
 * closed. */
static void Casual(const char *why) {
  if (!s_casual) rl_ach_casual(why);
  s_casual = true;
}

static void TellOfLoading(void) {
  if (s_went_back) {
    Casual("save_state");
    rl_ra_state_load(NULL, 0);
  }
  if (s_went_back || s_save_loaded) {
    rl_ach_save_loaded();
    PascalDeeds_Loaded();
  }
  s_went_back = s_save_loaded = false;
}

static void Deed(const char *name, bool earlier) {
  if (earlier) rl_ach_event_earlier(name);
  else rl_ach_event(name);
}

/* For the player's friends. RecompLauncher and Discord both ask for no more than a line every few seconds. */
static void TellOfPlace(void) {
  enum { kPause = 5000 };
  static uint32_t last;
  const uint32_t now = (uint32_t)SDL_GetTicks();
  if (last && now - last < kPause) return;
  last = now ? now : 1;
  PascalPresence presence;
  char line[sizeof(presence) + 8];
  PascalPresence_Read(&presence);
  PascalDiscord_Show(&presence);
  presence.more[0] = (char)tolower((unsigned char)presence.more[0]);
  snprintf(line, sizeof(line), "%s%s%s", presence.place, presence.more[0] ? ", " : "", presence.more);
  rl_ach_presence(line);
}

void PascalAchievements_Frame(void) {
  if (RtlSpeculativeFrame()) return; /* it did not happen yet */
  if (!s_started) Start();
  if (s_enabled) Hold(Obstacle() != NULL);
  TellOfPlace();
  if (PascalSandbox_IsOn()) { /* not the player's own game */
    s_went_back = s_save_loaded = false;
    PascalAchievements_Idle();
    return;
  }
  if (PascalRun_IsOn() && s_modded) Casual("mods");
  if (PascalRun_IsOn() && PascalOptions_Easier()) Casual("easier_rules");
  TellOfLoading();
  PascalDeeds_Look(&Deed);
  rl_ach_frame();
}

void PascalAchievements_Idle(void) {
  enum { kWaiting = 50, kSeldom = 1000 };
  static uint32_t last;
  if (!s_enabled) return;
  const int status = rl_ra_status();
  const uint32_t now = (uint32_t)SDL_GetTicks();
  if (now - last < (status == RL_RA_SIGNING_IN || status == RL_RA_LOADING ? kWaiting : kSeldom)) return;
  last = now;
  rl_ra_idle();
}

void PascalAchievements_SaveLoaded(void) { s_save_loaded = true; }

void PascalAchievements_StateLoaded(bool resumed) {
  if (resumed) s_save_loaded = true;
  else s_went_back = true;
}

void PascalAchievements_Restarted(void) { rl_ra_reset(); }

void PascalAchievements_Quit(void) {
  if (s_started) rl_ach_shutdown();
  PascalDiscord_Quit();
  s_started = s_enabled = false;
}
