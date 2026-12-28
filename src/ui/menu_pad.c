#include "ui/capture.h"
#include "ui/menu_pad.h"

#include <stdlib.h>

#include "config.h"
#include "config/runtime_config.h"
#include "patches/game_state.h"
#include "remaster/book.h"
#include "sdl_compat.h"
#include "snes_rewind.h"
#include "snes_savestate_menu.h"
#include "ui/settings_menu.h"

/* The host hands controller events to the game before this port's event hook
 * sees them, so the menu takes them from SDL's event filter instead: whatever
 * is held back there never reaches the game. */
#if SNESRECOMP_SDL3
typedef bool FilterResult;
#else
typedef int FilterResult;
#endif

enum { kStickOn = 16000, kStickOff = 8000 };
static int s_stick[2]; /* -1, 0 or 1 for each axis of the left stick */

/* The host puts the game's buttons where they are on a SNES controller, with A at the right. On other controllers the
 * lower one confirms, so the game's A and B change places. */
static int Swapped(int button) {
  if (g_pascal_config.pad_layout) return button;
  switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return SDL_CONTROLLER_BUTTON_B;
    case SDL_CONTROLLER_BUTTON_B: return SDL_CONTROLLER_BUTTON_A;
    default: return button;
  }
}

/* The game does nothing with its upper button while the party walks. There it opens the menu, as A does. */
static bool OpensMenu(int button) {
  return button == SDL_CONTROLLER_BUTTON_Y && !g_pascal_config.pad_layout && PascalGameState_Idle() &&
         !PascalMenu_IsOpen() && !PascalBook_IsOpen();
}

/* Changes the event of a button. A button is let go of as what it was pressed as, whatever was set in between. */
static void Swap(SDL_Event *event) {
  static uint8_t pressed_as[4]; /* 0, or the button and 1 */
  const bool mapped = event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_CONTROLLERBUTTONUP;
  /* The first four of a stick that SDL does not know come in the same order. */
  if (!mapped && SDL_GameControllerFromInstanceID(event->jbutton.which)) return;
  const int button = mapped ? (int)SNESRECOMP_SDL_EVENT_BUTTON(*event) : event->jbutton.button;
  if (button < 0 || button >= 4) return;
  const bool down = event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_JOYBUTTONDOWN;
  if (down || !pressed_as[button])
    pressed_as[button] = (uint8_t)(Swapped(OpensMenu(button) ? SDL_CONTROLLER_BUTTON_A : button) + 1);
  const int as = pressed_as[button] - 1;
  if (!down) pressed_as[button] = 0;
  if (mapped) SNESRECOMP_SDL_EVENT_BUTTON(*event) = (uint8_t)as;
  else event->jbutton.button = (uint8_t)as;
}

static int HostButton(int button) {
  switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return kGamepadBtn_A;
    case SDL_CONTROLLER_BUTTON_B: return kGamepadBtn_B;
    case SDL_CONTROLLER_BUTTON_X: return kGamepadBtn_X;
    case SDL_CONTROLLER_BUTTON_Y: return kGamepadBtn_Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return kGamepadBtn_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return kGamepadBtn_R1;
    case SDL_CONTROLLER_BUTTON_GUIDE: return kGamepadBtn_Guide;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return kGamepadBtn_R3;
    default: return kGamepadBtn_Invalid;
  }
}

/* Guide, or a click of the right stick, unless the player gave it another use.
 * Back plus a stick click belongs to the host. */
static bool IsMenuButton(const SDL_Event *event, int button) {
  if (button != SDL_CONTROLLER_BUTTON_GUIDE && button != SDL_CONTROLLER_BUTTON_RIGHTSTICK) return false;
  if (FindCmdForGamepadButton(HostButton(button), 0)) return false;
  SDL_GameController *pad = SDL_GameControllerFromInstanceID(SNESRECOMP_SDL_EVENT_BUTTON_DEVICE(*event));
  return !pad || !SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK);
}

enum { kGameA = kKeys_Controls + 6, kGameB = kKeys_Controls + 7, kGameX = kKeys_Controls + 8 };

static int ButtonWith(int command) {
  for (int button = SDL_CONTROLLER_BUTTON_A; button <= SDL_CONTROLLER_BUTTON_Y; button++)
    if (FindCmdForGamepadButton(HostButton(Swapped(button)), 0) == command) return button;
  return -1;
}

int PascalMenuPad_Accept(void) { return ButtonWith(kGameA); }
int PascalMenuPad_Back(void) { return ButtonWith(kGameB); }
int PascalMenuPad_Upper(void) { return ButtonWith(kGameX); }
bool PascalMenuPad_LeftStickFree(void) { return !FindCmdForGamepadButton(kGamepadBtn_L3, 0); }
bool PascalMenuPad_TriggerFree(bool right) { return !FindCmdForGamepadButton(right ? kGamepadBtn_R2
        : kGamepadBtn_L2, 0); }

static void PressButton(int button) {
  switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: PascalMenu_Press(kPascalPress_Up); return;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: PascalMenu_Press(kPascalPress_Down); return;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: PascalMenu_Press(kPascalPress_Left); return;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: PascalMenu_Press(kPascalPress_Right); return;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: PascalMenu_Press(kPascalPress_Previous); return;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: PascalMenu_Press(kPascalPress_Next); return;
  }
  /* Accept and back are whatever the player uses as the game's A and B. */
  const int host = HostButton(button);
  const int command = host == kGamepadBtn_Invalid ? 0 : FindCmdForGamepadButton(host, 0);
  if (command == kGameA) PascalMenu_Press(kPascalPress_Accept);
  if (command == kGameB) PascalMenu_Press(kPascalPress_Back);
}

static void MoveStick(int axis, int value) {
  static const PascalPress kInputs[2][2] = {
    {kPascalPress_Left, kPascalPress_Right}, {kPascalPress_Up, kPascalPress_Down}};
  const int side = value < 0 ? -1 : 1;
  if (abs(value) < kStickOff) s_stick[axis] = 0;
  else if (abs(value) >= kStickOn && s_stick[axis] != side) {
    s_stick[axis] = side;
    PascalMenu_Press(kInputs[axis][side > 0]);
  }
}

static FilterResult SDLCALL Filter(void *context, SDL_Event *event) {
  (void)context;
  const bool open = PascalMenu_IsOpen(), blocked = open || PascalBook_IsOpen();
  if (event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_CONTROLLERBUTTONUP ||
      event->type == SDL_JOYBUTTONDOWN || event->type == SDL_JOYBUTTONUP) Swap(event);
  switch (event->type) {
    case SDL_CONTROLLERBUTTONDOWN: {
      const int button = SNESRECOMP_SDL_EVENT_BUTTON(*event);
      if (IsMenuButton(event, button)) {
        if (snes_savestate_menu_is_open() || snes_rewind_is_open()) return true;
        s_stick[0] = s_stick[1] = 0;
        if (open) PascalMenu_Close();
        else PascalMenu_Open();
        return false;
      }
      SDL_GameController *pad = SDL_GameControllerFromInstanceID(SNESRECOMP_SDL_EVENT_BUTTON_DEVICE(*event));
      if (PascalCapture_HandleButton(button, pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)))
        return false;
      if (open) PressButton(button);
      return !blocked;
    }
    case SDL_CONTROLLERAXISMOTION: {
      if (!blocked) return true;
      const int axis = SNESRECOMP_SDL_EVENT_AXIS(*event), value = SNESRECOMP_SDL_EVENT_AXIS_VALUE(*event);
      if (open && (axis == SDL_CONTROLLER_AXIS_LEFTX || axis == SDL_CONTROLLER_AXIS_LEFTY))
        MoveStick(axis == SDL_CONTROLLER_AXIS_LEFTY, value);
      /* The game still has to hear about sticks and buttons let go of. */
      return abs(value) < kStickOff;
    }
    /* SDL makes the events above out of these, so only a stick it does not
     * know as a controller, which the host reads directly, is held back. */
    case SDL_JOYAXISMOTION:
      return !blocked || abs(event->jaxis.value) < kStickOff || SDL_GameControllerFromInstanceID(event->jaxis.which);
    case SDL_JOYBUTTONDOWN: return !blocked || SDL_GameControllerFromInstanceID(event->jbutton.which);
    default: return true;
  }
}

void PascalMenuPad_Attach(struct SDL_Window *window) {
  (void)window;
  SDL_SetEventFilter(Filter, NULL);
}
