#include "ui/settings_menu.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config.h"
#include "config/runtime_config.h"
#include "desktop/host_main.h"
#include "desktop/presentation_history.h"
#include "remaster/book.h"
#include "remaster/options.h"
#include "sdl_compat.h"
#include "ui/music.h"
#include "ui/sandbox.h"
#include "ui/script_choice.h"
#include "ui/speech.h"

typedef enum Button { kButton_Presets, kButton_Begin, kButton_Restart, kButton_Book, kButton_Use, kButton_Adjust,
                      kButton_Settings, kButton_Back, kButton_Sandbox, kButton_StartOver, kButton_Leave,
                      kButton_Row /* the option in the current row */ } Button;

static struct {
  bool open, leaving; /* leaving: closed, but a key is still held that the game would take for its own */
  bool presets;
  bool greeting;      /* a new player has not begun yet */
  bool chosen;        /* and has not chosen a preset either */
  PascalMenuPlace place;
  PascalGroup group;
  int row, button;
  PascalPreset card;
  bool asked;         /* the second press of this button is awaited, until this time */
  uint32_t asked_until;
  Button asked_for;
  bool restart;       /* carried out between two frames, in PollPause, as `restart_by` says */
  Button restart_by;
  bool newcomer;      /* was still being greeted when the sandbox began */
  bool refused;       /* the sandbox could not begin */
  int frames;         /* since it was opened */
} s_menu;

bool PascalMenu_IsOpen(void) { return s_menu.open; }

static bool Asked(void) { return s_menu.asked && (int32_t)(s_menu.asked_until - SDL_GetTicks()) > 0; }

/* ---- Buttons ---- */

static int Buttons(Button out[kPascalMenuButtons]) {
  int n = 0;
  if (s_menu.presets) {
    out[n++] = s_menu.card == kPascalPreset_Custom ? kButton_Settings : s_menu.greeting ? kButton_Begin : kButton_Use;
    if (!s_menu.greeting) out[n++] = kButton_Back;
    else if (s_menu.card != kPascalPreset_Custom) out[n++] = kButton_Adjust;
    if (s_menu.greeting) out[n++] = kButton_Sandbox;
    return n;
  }
  out[n++] = kButton_Presets;
  out[n++] = s_menu.greeting ? kButton_Begin : PascalSandbox_IsOn() ? kButton_StartOver : kButton_Restart;
  if (!s_menu.greeting) out[n++] = PascalSandbox_IsOn() ? kButton_Leave : kButton_Sandbox;
  if (!s_menu.greeting && PascalBook_CanShow()) out[n++] = kButton_Book;
  return n;
}

static const char *ButtonName(Button button) {
  if (Asked() && button == s_menu.asked_for) return "Confirm?";
  switch (button) {
    case kButton_Presets: return "Presets";
    case kButton_Begin: return s_menu.presets ? "Start" : "Start game";
    case kButton_Restart: return "Restart game";
    case kButton_Book: return "Open database";
    case kButton_Use: return "Use this preset";
    case kButton_Adjust: return "Adjust settings";
    case kButton_Settings: return "Open settings";
    case kButton_Sandbox: return "Demo sandbox";
    case kButton_StartOver: return "Start over";
    case kButton_Leave: return "Leave sandbox";
    default: return "Back";
  }
}

static const char *ButtonAbout(Button button) {
  switch (button) {
    case kButton_Sandbox:
      if (s_menu.refused) return "Could not save your game or read the sandbox file, so the sandbox stayed closed.";
      return "Try Pascal with a ready-made save at Shinjuku Terminal: a level 20 party, eight demons, and Gotou and Thor "
             "still ahead. It has its own saves, so yours stay as they are. This closes your current game, so save first.";
    case kButton_StartOver: return "Restores the ready-made save in file 1 and starts there.";
    case kButton_Leave:
      return "Returns to the title screen with your own saves and settings. Your sandbox saves will be here next time.";
    default: return NULL;
  }
}

void PascalMenu_View(PascalMenuView *out) {
  Button buttons[kPascalMenuButtons];
  *out = (PascalMenuView){.presets = s_menu.presets, .begun = !s_menu.greeting,
                          .chosen = !s_menu.greeting || s_menu.chosen, .place = s_menu.place,
                          .group = s_menu.group, .row = s_menu.row, .card = s_menu.card, .button = s_menu.button,
                          .buttons = Buttons(buttons), .sandbox = PascalSandbox_IsOn()};
  for (int i = 0; i < out->buttons; i++) out->names[i] = ButtonName(buttons[i]);
  if (!s_menu.presets && s_menu.place == kPascalMenuPlace_Rows && Asked() && s_menu.asked_for == kButton_Row)
    out->question = PascalOption_Question(PascalOptions_At(s_menu.group, s_menu.row));
  if (s_menu.place == kPascalMenuPlace_Buttons && s_menu.button < out->buttons)
    out->about = ButtonAbout(buttons[s_menu.button]);
}

/* ---- Pages ---- */

static void ShowSettings(void) {
  s_menu.presets = false;
  s_menu.place = kPascalMenuPlace_Rows;
  s_menu.button = 0;
}

static void ShowPresets(void) {
  s_menu.presets = true;
  s_menu.place = kPascalMenuPlace_Cards;
  s_menu.button = 0;
  s_menu.card = PascalPreset_Now();
}

static void Begin(void) {
  s_menu.open = true;
  s_menu.asked = false, s_menu.frames = 0;
}

bool PascalMenu_Open(void) {
  if (s_menu.open) return true;
  PascalBook_Close(); /* one of them at a time */
  Begin();
  ShowSettings();
  s_menu.row = 0;
  return true;
}

/* A new player is asked once. The lettering of these pages is English, so the text starts out as English too. */
static void Greet(void) {
  s_menu.greeting = true;
  s_menu.chosen = false;
  PascalScriptChoice_Set(1); /* the first after Japanese: Pascal's own is always there */
  Begin();
  ShowPresets();
}

static void Leave(void) {
  s_menu.open = s_menu.greeting = false;
  s_menu.leaving = true;
  PascalConfig_Save();
}

void PascalMenu_Close(void) {
  if (s_menu.open && !s_menu.greeting) Leave(); /* a new player has a question to answer */
}

/* What a new player does counts once they have begun. */
static void Keep(void) {
  if (!s_menu.greeting) PascalConfig_Save();
}

enum { kAsk = 3000 };

/* The first press only asks, if there is something to ask. */
static bool IsSure(const PascalOption *option) {
  if (!PascalOption_Question(option) || (Asked() && s_menu.asked_for == kButton_Row)) {
    s_menu.asked = false;
    return true;
  }
  s_menu.asked = true, s_menu.asked_until = SDL_GetTicks() + 2 * kAsk, s_menu.asked_for = kButton_Row;
  return false;
}

static void Step(const PascalOption *option, int by, bool around) {
  if (!IsSure(option)) return;
  if (PascalOption_Step(option, by, around)) Keep();
}

static void Choose(PascalPreset preset) {
  /* The player's own rules begin as the preset that is in force, for a new player as Enhanced. */
  if (preset == kPascalPreset_Custom && s_menu.greeting && !s_menu.chosen) PascalPreset_Use(kPascalPreset_Enhanced);
  if (preset != PascalPreset_Now()) PascalPreset_Use(preset);
  s_menu.chosen = true;
  Keep();
}

static void Run(Button button) {
  if (button != s_menu.asked_for) s_menu.asked = false;
  switch (button) {
    case kButton_Presets: ShowPresets(); return;
    case kButton_Begin:
      if (s_menu.presets) Choose(s_menu.card);
      Leave();
      return;
    case kButton_Restart: case kButton_Sandbox: case kButton_StartOver: case kButton_Leave:
      s_menu.restart = Asked() || s_menu.greeting; /* a new player has nothing to lose */
      s_menu.asked = !s_menu.restart, s_menu.asked_until = SDL_GetTicks() + kAsk;
      s_menu.asked_for = s_menu.restart_by = button;
      if (!s_menu.restart || s_menu.greeting) return;
      PascalMenu_Close();
      return;
    case kButton_Book:
      PascalMenu_Close();
      PascalBook_Show();
      return;
    case kButton_Use: case kButton_Adjust: case kButton_Settings:
      Choose(s_menu.card);
      break;
    default: break;
  }
  ShowSettings();
}

/* ---- Input ---- */

static int Limit(int value, int least, int most) { return value < least ? least : value > most ? most : value; }

static void Turn(int by) {
  s_menu.group = (PascalGroup)((s_menu.group + by + kPascalGroupCount) % kPascalGroupCount);
  s_menu.row = 0;
  if (s_menu.place == kPascalMenuPlace_Buttons) s_menu.place = kPascalMenuPlace_Rows;
}

static void PressInSettings(PascalPress press, int across, int down) {
  const int last = PascalOptions_Count(s_menu.group) - 1;
  const PascalOption *option = PascalOptions_At(s_menu.group, s_menu.row);
  Button buttons[kPascalMenuButtons];
  if (press == kPascalPress_Previous || press == kPascalPress_Next) {
    Turn(press == kPascalPress_Next ? 1 : -1);
    return;
  }
  switch (s_menu.place) {
    case kPascalMenuPlace_Groups:
      if (across) Turn(across);
      if (down > 0 || press == kPascalPress_Accept) s_menu.place = kPascalMenuPlace_Rows, s_menu.row = 0;
      return;
    case kPascalMenuPlace_Rows:
      if (across) Step(option, across, false);
      if (press == kPascalPress_Accept) Step(option, 1, true);
      if (s_menu.row + down < 0) s_menu.place = kPascalMenuPlace_Groups;
      else if (s_menu.row + down > last) s_menu.place = kPascalMenuPlace_Buttons, s_menu.button = 0;
      else s_menu.row += down;
      return;
    default:
      if (down < 0) s_menu.place = kPascalMenuPlace_Rows, s_menu.row = last;
      if (across) s_menu.button = Limit(s_menu.button + across, 0, Buttons(buttons) - 1);
      if (press == kPascalPress_Accept) Buttons(buttons), Run(buttons[s_menu.button]);
      return;
  }
}

static void PressInPresets(PascalPress press, int across, int down) {
  const PascalOption *language = PascalOptions_At(kPascalGroup_Language, 0);
  Button buttons[kPascalMenuButtons];
  const bool accept = press == kPascalPress_Accept;
  if (accept && s_menu.place == kPascalMenuPlace_CardButtons) {
    Buttons(buttons), Run(buttons[s_menu.button]);
    return;
  }
  /* Accept goes on to the next line, so that a preset takes two presses. */
  s_menu.place = (PascalMenuPlace)Limit(s_menu.place + (accept ? 1 : down), kPascalMenuPlace_Language,
                                        kPascalMenuPlace_CardButtons);
  if (accept || down) s_menu.button = 0;
  if (!across) return;
  if (s_menu.place == kPascalMenuPlace_Language) Step(language, across, false);
  else if (s_menu.place == kPascalMenuPlace_Cards)
    s_menu.card = (PascalPreset)Limit(s_menu.card + across, 0, kPascalPreset_Custom);
  else s_menu.button = Limit(s_menu.button + across, 0, Buttons(buttons) - 1);
}

void PascalMenu_Press(PascalPress press) {
  if (!s_menu.open) return;
  const int across = press == kPascalPress_Left ? -1 : press == kPascalPress_Right;
  const int down = press == kPascalPress_Up ? -1 : press == kPascalPress_Down;
  if (press != kPascalPress_Accept) s_menu.asked = false;
  if (press == kPascalPress_Back) {
    if (s_menu.presets) {
      if (!s_menu.greeting) ShowSettings();
    } else if (s_menu.greeting) ShowPresets();
    else PascalMenu_Close();
    return;
  }
  if (s_menu.presets) PressInPresets(press, across, down);
  else PressInSettings(press, across, down);
}

/* A click on a part of the page. On a row its name only chooses it. */
static void Click(const PascalMenuTarget *t) {
  const bool again = Asked() && t->place == s_menu.place &&
                     t->index == (t->place == kPascalMenuPlace_Rows ? s_menu.row : s_menu.button);
  Button buttons[kPascalMenuButtons];
  if (!again) s_menu.asked = false;
  s_menu.place = t->place;
  switch (t->place) {
    case kPascalMenuPlace_Groups: s_menu.group = (PascalGroup)t->index, s_menu.row = 0; break;
    case kPascalMenuPlace_Rows: s_menu.row = t->index; break;
    case kPascalMenuPlace_Cards: s_menu.card = (PascalPreset)t->index, s_menu.button = 0; break;
    case kPascalMenuPlace_Language: break;
    default:
      s_menu.button = t->index;
      if (s_menu.button < Buttons(buttons)) Run(buttons[s_menu.button]);
      return;
  }
  if (!t->by) return;
  Step(t->place == kPascalMenuPlace_Language ? PascalOptions_At(kPascalGroup_Language, 0)
       : PascalOptions_At(s_menu.group, s_menu.row), t->by, t->around);
}

static void HandleMouse(const union SDL_Event *event) {
  PascalMenuTarget target;
  int w = 0, h = 0;
  SDL_Window *window = SDL_GetWindowFromID(event->button.windowID);
  if (event->button.button != SDL_BUTTON_LEFT || !window) return;
  SDL_GetWindowSize(window, &w, &h);
  if (w > 0 && h > 0 && PascalUi_OptionsAt((float)event->button.x / (float)w, (float)event->button.y / (float)h,
                                           &target)) Click(&target);
}

bool PascalMenu_HandleEvent(const union SDL_Event *event) {
  if (s_menu.open && event->type == SDL_MOUSEBUTTONDOWN) {
    HandleMouse(event);
    return true;
  }
  if (event->type != SDL_KEYDOWN && event->type != SDL_KEYUP) return false;
  const bool down = event->type == SDL_KEYDOWN, again = down && event->key.repeat;
  const int key = SNESRECOMP_SDL_EVENT_KEY(*event);
  if (!s_menu.open) return down && !again && key == SDLK_ESCAPE &&
      !(SNESRECOMP_SDL_EVENT_MOD(*event) & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) && PascalMenu_Open();
  if (FindCmdForSdlKey(key, SNESRECOMP_SDL_EVENT_MOD(*event)) == kKeys_Fullscreen) return false;
  if (!down) return false; /* the game still has to hear about keys let go of while the menu is up */
  switch (key) {
    case SDLK_UP: PascalMenu_Press(kPascalPress_Up); break;
    case SDLK_DOWN: PascalMenu_Press(kPascalPress_Down); break;
    case SDLK_LEFT: PascalMenu_Press(kPascalPress_Left); break;
    case SDLK_RIGHT: PascalMenu_Press(kPascalPress_Right); break;
    case SDLK_q: PascalMenu_Press(kPascalPress_Previous); break;
    case SDLK_e: PascalMenu_Press(kPascalPress_Next); break;
    case SDLK_RETURN: case SDLK_SPACE: if (!again) PascalMenu_Press(kPascalPress_Accept); break;
    case SDLK_ESCAPE: if (!again) PascalMenu_Press(kPascalPress_Back); break;
    default: break;
  }
  return true;
}

/* ---- With the host ---- */

/* What the host's Reset key does; the cartridge's save memory is kept. */
static void Restart(void) {
  s_menu.restart = false;
  if (s_menu.restart_by == kButton_Sandbox) {
    s_menu.newcomer = s_menu.greeting;
    s_menu.refused = !PascalSandbox_Enter();
    if (s_menu.refused && !s_menu.greeting) {
      PascalMenu_Open();
      s_menu.place = kPascalMenuPlace_Buttons, s_menu.button = 2;
    }
    if (s_menu.refused || !s_menu.greeting) return;
    PascalPreset_Use(kPascalPreset_Experimental); /* what there is to try; the settings are the sandbox's by now */
    Leave();
    return;
  }
  if (s_menu.restart_by == kButton_StartOver) {
    PascalSandbox_StartOver();
    return;
  }
  if (s_menu.restart_by == kButton_Leave) {
    PascalSandbox_Leave();
    if (s_menu.newcomer) Greet();
    return;
  }
  RtlReset(1);
  SnesPresentationHistoryClear();
  snesrecomp_desktop_request_clock_reset();
}

int PascalMenu_PollPause(int paused) {
  /* The pictures for the other layout are gathered while the game runs, so it stops a little later. */
  enum { kFramesFirst = 3 };
  static bool asked, spoken, stopped;
  if (!asked) {
    asked = true;
    if (PascalConfig_IsNew()) Greet();
  }
  PascalBook_Poll();
  PascalMusic_Update(paused);
  spoken |= s_menu.open;
  if (s_menu.restart) Restart();
  if (s_menu.leaving && !PascalBook_KeysHeld()) s_menu.leaving = false;
  if (s_menu.open && s_menu.frames < kFramesFirst) {
    s_menu.frames++;
    return 0;
  }
  const bool open = s_menu.open || s_menu.leaving || PascalBook_IsOpen();
  if (open && !paused && !stopped) return stopped = true;
  if (open || !stopped) return 0;
  stopped = false;
  if (spoken) PascalSpeech_Say("Settings closed");
  spoken = false;
  return paused;
}

static void DescribeCard(PascalPreset card, bool chosen, char *out, size_t size) {
  int used = snprintf(out, size, "%s. %s", PascalPreset_Name(card), PascalPreset_About(card));
  for (int i = 0; PascalPreset_Point(card, i, chosen) && used < (int)size; i++)
    used += snprintf(out + used, size - (size_t)used, " %s.", PascalPreset_Point(card, i, chosen));
}

void PascalMenu_Speak(void) {
  char text[512];
  PascalMenuView v;
  PascalMenu_View(&v);
  switch (v.place) {
    case kPascalMenuPlace_Groups: snprintf(text, sizeof(text), "%s", PascalOptions_GroupName(v.group)); break;
    case kPascalMenuPlace_Cards: DescribeCard(v.card, v.chosen, text, sizeof(text)); break;
    case kPascalMenuPlace_Buttons: case kPascalMenuPlace_CardButtons:
      snprintf(text, sizeof(text), "%s%s%s", v.names[v.button], v.about ? ". " : "", v.about ? v.about : "");
      break;
    default: {
      const PascalOption *o = v.place == kPascalMenuPlace_Language ? PascalOptions_At(kPascalGroup_Language, 0)
          : PascalOptions_At(v.group, v.row);
      const char *blocked = PascalOption_Blocked(o);
      if (v.question) snprintf(text, sizeof(text), "%s Select again to confirm.", v.question);
      else snprintf(text, sizeof(text), "%s, %s. %s", PascalOption_Label(o), blocked ? blocked : PascalOption_Value(o),
                    PascalOption_Help(o));
      break;
    }
  }
  PascalSpeech_Say(text);
}
