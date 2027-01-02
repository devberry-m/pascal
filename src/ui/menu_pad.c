#include "ui/menu_pad.h"

#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "config/runtime_config.h"
#include "patches/game_state.h"
#include "remaster/book.h"
#include "sdl_compat.h"
#include "snes_rewind.h"
#include "snes_savestate_menu.h"
#include "ui/overlay.h"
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
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return kGamepadBtn_L3;
    case SDL_CONTROLLER_BUTTON_BACK: return kGamepadBtn_Back;
    case SDL_CONTROLLER_BUTTON_START: return kGamepadBtn_Start;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return kGamepadBtn_DpadUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return kGamepadBtn_DpadDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return kGamepadBtn_DpadLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return kGamepadBtn_DpadRight;
    default: return kGamepadBtn_Invalid;
  }
}


/* ---- Names, and what the host does with them ---- */

/* Button and trigger as the host numbers them, once A and B have changed places. */
static int HostNumber(int button) {
  const int plain = button & ~kPascalButton_WithSelect;
  if (plain == kPascalButton_LeftTrigger) return kGamepadBtn_L2;
  if (plain == kPascalButton_RightTrigger) return kGamepadBtn_R2;
  return plain > 0 ? HostButton(Swapped(plain - 1)) : kGamepadBtn_Invalid;
}

const char *PascalMenuPad_HostName(int button) {
  static const struct { int number; const char *name; } kNames[] = {
    {kGamepadBtn_A, "A"}, {kGamepadBtn_B, "B"}, {kGamepadBtn_X, "X"}, {kGamepadBtn_Y, "Y"},
    {kGamepadBtn_L1, "Lb"}, {kGamepadBtn_R1, "Rb"}, {kGamepadBtn_L2, "L2"}, {kGamepadBtn_R2, "R2"},
    {kGamepadBtn_L3, "L3"}, {kGamepadBtn_R3, "R3"}, {kGamepadBtn_Back, "Back"}, {kGamepadBtn_Start, "Start"},
    {kGamepadBtn_DpadUp, "DpadUp"}, {kGamepadBtn_DpadDown, "DpadDown"}, {kGamepadBtn_DpadLeft, "DpadLeft"},
    {kGamepadBtn_DpadRight, "DpadRight"}};
  if (button & kPascalButton_WithSelect) return NULL;
  for (size_t i = 0; i < sizeof(kNames) / sizeof(*kNames); i++)
    if (HostNumber(button) == kNames[i].number) return kNames[i].name;
  return NULL;
}

int PascalMenuPad_HostCommand(int button) {
  const int number = HostNumber(button);
  if (number == kGamepadBtn_Invalid) return 0;
  const int alone = FindCmdForGamepadButton(number, 0);
  if (!(button & kPascalButton_WithSelect)) return alone;
  const int with = FindCmdForGamepadButton(number, 1u << kGamepadBtn_Back);
  return with == alone ? 0 : with;
}

/* The controllers the host has opened. Not all have a player number. */
enum { kMostPads = 8 };
static int Pads(SDL_GameController **pads) {
  int count = 0, all = 0;
#if SNESRECOMP_SDL3
  SDL_JoystickID *ids = SDL_GetGamepads(&all);
  for (int i = 0; ids && i < all && count < kMostPads; i++)
    if ((pads[count] = SDL_GetGamepadFromID(ids[i]))) count++;
  SDL_free(ids);
#else
  all = SDL_NumJoysticks();
  for (int i = 0; i < all && count < kMostPads; i++)
    if ((pads[count] = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)))) count++;
#endif
  return count;
}

static uint32_t s_pad[kMostPads]; /* as they were at the last look */
static int s_pads;
static const char *s_labels[4] = {"A", "B", "X", "Y"}; /* on the first of them */

static void LookForPads(void) {
  SDL_GameController *pads[kMostPads];
  static const char *const kUsual[] = {"A", "B", "X", "Y"};
  s_pads = Pads(pads);
  for (int i = 0; i < s_pads; i++)
    s_pad[i] = (uint32_t)SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i]));
  for (int i = 0; i < 4; i++) s_labels[i] = kUsual[i];
#if SNESRECOMP_SDL3
  static const char *const kLabels[] = {NULL, "A", "B", "X", "Y", "Cross", "Circle", "Square", "Triangle"};
  for (int i = 0; s_pads && i < 4; i++) {
    const int label = (int)SDL_GetGamepadButtonLabel(pads[0], (SDL_GamepadButton)i);
    if (label > 0 && label < (int)(sizeof(kLabels) / sizeof(kLabels[0]))) s_labels[i] = kLabels[label];
  }
#endif
}

bool PascalMenuPad_IsThere(void) { return s_pads > 0; }

const char *PascalMenuPad_NameOf(int button) {
  enum { kAtATime = 4 };
  static const char *const kNames[] = {"Select", "Guide", "Start", "L3", "R3", "L1", "R1", "D-pad up", "D-pad down",
                                       "D-pad left", "D-pad right"};
  static char text[kAtATime][32];
  static int at;
  char *out = text[at++ % kAtATime];
  const int plain = button & ~kPascalButton_WithSelect;
  const char *select = button & kPascalButton_WithSelect ? "Select + " : "", *name = NULL;
  if (plain == kPascalButton_LeftTrigger) name = "L2";
  else if (plain == kPascalButton_RightTrigger) name = "R2";
  else if (plain >= 1 && plain <= 4) name = s_labels[plain - 1];
  else if (plain > 4 && plain <= 4 + (int)(sizeof(kNames) / sizeof(kNames[0]))) name = kNames[plain - 5];
  if (name) snprintf(out, sizeof(text[0]), "%s%s", select, name);
  else snprintf(out, sizeof(text[0]), "%sButton %d", select, plain);
  return out;
}

/* ---- Buttons that are down ---- */

static bool IsDown(uint32_t device, int plain) {
  SDL_GameController *pad = SDL_GameControllerFromInstanceID((SDL_JoystickID)device);
  if (!pad) {
    SDL_Joystick *stick = SDL_JoystickFromInstanceID((SDL_JoystickID)device);
    return stick && plain <= kPascalButton_LeftTrigger && SDL_JoystickGetButton(stick, plain - 1);
  }
  if (plain == kPascalButton_LeftTrigger || plain == kPascalButton_RightTrigger)
    return SDL_GameControllerGetAxis(pad, plain == kPascalButton_LeftTrigger
        ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) >= kStickOff;
  return SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)(plain - 1));
}

enum { kSelect = SDL_CONTROLLER_BUTTON_BACK + 1 };

static bool IsAllDown(uint32_t device, int button) {
  return (!(button & kPascalButton_WithSelect) || IsDown(device, kSelect)) &&
      IsDown(device, button & ~kPascalButton_WithSelect);
}

/* What a button was pressed for, until it is let go of. */
static struct { int button; uint32_t device; } s_held[kPascalActionCount];

bool PascalMenuPad_IsHeld(PascalAction action) {
  if (s_held[action].button && !IsAllDown(s_held[action].device, s_held[action].button)) s_held[action].button = 0;
  return s_held[action].button != 0;
}

static bool IsTouch(uint32_t device) {
#ifdef __ANDROID__
  return SDL_IsJoystickVirtual((SDL_JoystickID)device);
#else
  (void)device;
  return false;
#endif
}

static PascalAction ActionOf(int button, uint32_t device, bool pages) {
  return IsTouch(device) ? PascalControls_ForTouch(button, pages) : PascalControls_ForButton(button, pages);
}

bool PascalMenuPad_HoldsOnPage(PascalAction action) {
  for (int i = 0; i < s_pads; i++) {
    const int select = IsDown(s_pad[i], kSelect) ? kPascalButton_WithSelect : 0;
    for (int button = 1; button <= kPascalButton_RightTrigger; button++) {
      if (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 2) button = kPascalButton_LeftTrigger;
      if (IsDown(s_pad[i], button) && ActionOf(button | (button == kSelect ? 0 : select), s_pad[i], true) == action)
        return true;
    }
  }
  return false;
}

/* The button that this event presses, or 0. A trigger counts as pressed when it is halfway down. */
static int Pressed(const SDL_Event *event, uint32_t *device) {
  static bool pulled[2];
  int button;
  if (event->type == SDL_CONTROLLERBUTTONDOWN) {
    *device = (uint32_t)SNESRECOMP_SDL_EVENT_BUTTON_DEVICE(*event);
    button = SNESRECOMP_SDL_EVENT_BUTTON(*event) + 1;
  } else if (event->type == SDL_JOYBUTTONDOWN && !SDL_GameControllerFromInstanceID(event->jbutton.which)) {
    /* The host takes those that SDL does not know in the same order. */
    if (event->jbutton.button > SDL_CONTROLLER_BUTTON_DPAD_RIGHT) return 0;
    *device = (uint32_t)event->jbutton.which;
    button = event->jbutton.button + 1;
  } else if (event->type == SDL_CONTROLLERAXISMOTION) {
    const int axis = SNESRECOMP_SDL_EVENT_AXIS(*event), value = SNESRECOMP_SDL_EVENT_AXIS_VALUE(*event);
    if (axis != SDL_CONTROLLER_AXIS_TRIGGERLEFT && axis != SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return 0;
    const bool right = axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT, before = pulled[right];
    if (value >= kStickOn) pulled[right] = true;
    else if (value < kStickOff) pulled[right] = false;
    if (before || !pulled[right]) return 0;
    *device = (uint32_t)SNESRECOMP_SDL_EVENT_AXIS_DEVICE(*event);
    button = right ? kPascalButton_RightTrigger : kPascalButton_LeftTrigger;
  } else return 0;
  return button | (button != kSelect && IsDown(*device, kSelect) ? kPascalButton_WithSelect : 0);
}

/* ---- What a press does ---- */

/* Asked for between two turns of the host's loop, and done in PascalMenuPad_Poll: SDL is busy with the event now. */
enum { kMostWanted = 8 };
static PascalAction s_wanted[kMostWanted];
static int s_wanted_count;
static bool s_select_alone; /* Select is down, and nothing has been pressed since */

static void Want(PascalAction action, int button, uint32_t device) {
  if (action == kPascalAction_None) return;
  if (s_wanted_count < kMostWanted) s_wanted[s_wanted_count++] = action;
  s_held[action].button = button, s_held[action].device = device;
}

/* The game does nothing with its X while the party walks. There it opens the menu, as A does. */
static bool OpensMenu(PascalAction action) {
  return action == kPascalAction_X && !g_pascal_config.pad_layout && PascalGameState_Idle() &&
         !PascalMenu_IsOpen() && !PascalBook_IsOpen() && !snes_savestate_menu_is_open() && !snes_rewind_is_open();
}

/* The button that the host gets in place of this one, as numbered here. */
static int Instead(int plain, uint32_t device) {
  PascalAction action = ActionOf(plain, device, false);
  if (!PascalControls_IsGame(action)) return plain;
  if (OpensMenu(action)) action = kPascalAction_Confirm;
  else if (!IsTouch(device)) return plain;
  const int as = PascalControls_Get(action, kPascalDevice_Controller);
  return as > 0 && as < kPascalButton_LeftTrigger ? as : plain;
}

/* Changes the event of a button. A button is let go of as what it was pressed as, whatever was set in between. */
static void Swap(SDL_Event *event) {
  enum { kButtons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1 };
  static uint8_t pressed_as[kButtons]; /* 0, or the button and 1 */
  const bool mapped = event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_CONTROLLERBUTTONUP;
  /* The buttons of a stick that SDL does not know come in the same order. */
  if (!mapped && SDL_GameControllerFromInstanceID(event->jbutton.which)) return;
  const int button = mapped ? (int)SNESRECOMP_SDL_EVENT_BUTTON(*event) : event->jbutton.button;
  if (button < 0 || button >= kButtons) return;
  const bool down = event->type == SDL_CONTROLLERBUTTONDOWN || event->type == SDL_JOYBUTTONDOWN;
  const uint32_t device = mapped ? (uint32_t)SNESRECOMP_SDL_EVENT_BUTTON_DEVICE(*event) : (uint32_t)event->jbutton.which;
  if (down) pressed_as[button] = (uint8_t)(Swapped(Instead(button + 1, device) - 1) + 1);
  const int as = pressed_as[button] ? pressed_as[button] - 1 : Swapped(button);
  if (!down) pressed_as[button] = 0;
  if (mapped) SNESRECOMP_SDL_EVENT_BUTTON(*event) = (uint8_t)as;
  else event->jbutton.button = (uint8_t)as;
}

static void PressInMenu(PascalAction action) {
  switch (action) {
    case kPascalAction_Up: PascalMenu_Press(kPascalPress_Up); return;
    case kPascalAction_Down: PascalMenu_Press(kPascalPress_Down); return;
    case kPascalAction_Left: PascalMenu_Press(kPascalPress_Left); return;
    case kPascalAction_Right: PascalMenu_Press(kPascalPress_Right); return;
    case kPascalAction_Previous: PascalMenu_Press(kPascalPress_Previous); return;
    case kPascalAction_Next: PascalMenu_Press(kPascalPress_Next); return;
    case kPascalAction_Confirm: PascalMenu_Press(kPascalPress_Accept); return;
    case kPascalAction_Cancel: PascalMenu_Press(kPascalPress_Back); return;
    case kPascalAction_Settings: PascalMenu_Close(); return;
    default: return;
  }
}

/* A direction that is held goes on, as on a keyboard. */
static struct { PascalAction action; int button, axis; uint32_t device, next; } s_repeat;
enum { kFirstAgain = 400, kNextAgain = 70 };

static void Repeat(PascalAction action, int button, uint32_t device, int axis) {
  s_repeat.action = action, s_repeat.button = button, s_repeat.device = device, s_repeat.axis = axis;
  s_repeat.next = SDL_GetTicks() + kFirstAgain;
}

static void PressAgain(void) {
  const PascalAction action = s_repeat.action;
  if (action > kPascalAction_Right || action == kPascalAction_None) return;
  if (!PascalMenu_IsOpen() || PascalControls_Asks() ||
      !(s_repeat.button ? IsAllDown(s_repeat.device, s_repeat.button) : s_stick[s_repeat.axis] != 0)) {
    s_repeat.action = kPascalAction_None;
  } else if ((int32_t)(SDL_GetTicks() - s_repeat.next) >= 0) {
    s_repeat.next = SDL_GetTicks() + kNextAgain;
    PressInMenu(action);
  }
}

void PascalMenuPad_Poll(void) {
  static bool forward;
  LookForPads();
  for (int i = 0; i < s_wanted_count; i++) {
    forward |= s_wanted[i] == kPascalAction_FastForward;
    PascalOverlay_Do(s_wanted[i]);
  }
  s_wanted_count = 0;
  PressAgain();
  if (forward && !PascalMenuPad_IsHeld(kPascalAction_FastForward)) {
    forward = false;
    PascalOverlay_EndFastForward();
  }
}

/* True if the host is to have the press as well. */
static bool Press(int button, uint32_t device) {
  if (snes_savestate_menu_is_open() || snes_rewind_is_open()) return true;
  if (PascalControls_Asks()) {
    if (button == kSelect) s_select_alone = true; /* it can begin a combination */
    else PascalMenu_TakeButton(button);
    return false;
  }
  const bool menu = PascalMenu_IsOpen(), pages = menu || PascalBook_IsOpen();
  const PascalAction action = ActionOf(button, device, pages);
  if (action == kPascalAction_Screenshot || action == kPascalAction_Video) {
    Want(action, button, device);
    return false;
  }
  if (menu) {
    if (action == kPascalAction_None && button == PascalControls_Get(kPascalAction_X, kPascalDevice_Controller))
      PascalMenu_Press(kPascalPress_Remove);
    PressInMenu(action);
    Repeat(action, button, device, 0);
    return false;
  }
  if (pages) {
    if (action == kPascalAction_Settings) Want(action, button, device);
    return false; /* remaster/book.c looks at the controllers by itself */
  }
  if (action == kPascalAction_None || PascalControls_IsGame(action)) return true;
  if (button == kSelect && !PascalControls_IsHold(action)) s_select_alone = true; /* it may only begin a combination */
  else Want(action, button, device);
  return false;
}

/* Select by itself counts once it is let go of. */
static void ReleaseSelect(uint32_t device) {
  if (!s_select_alone) return;
  s_select_alone = false;
  const PascalAction action = ActionOf(kSelect, device, false);
  if (PascalControls_Asks()) PascalMenu_TakeButton(kSelect);
  else if (!PascalMenu_IsOpen() && !PascalBook_IsOpen() && !PascalControls_IsGame(action)) Want(action, kSelect, device);
}

static void MoveStick(int axis, int value) {
  static const PascalAction kInputs[2][2] = {
    {kPascalAction_Left, kPascalAction_Right}, {kPascalAction_Up, kPascalAction_Down}};
  const int side = value < 0 ? -1 : 1;
  if (abs(value) < kStickOff) s_stick[axis] = 0;
  else if (abs(value) >= kStickOn && s_stick[axis] != side) {
    s_stick[axis] = side;
    PressInMenu(kInputs[axis][side > 0]);
    Repeat(kInputs[axis][side > 0], 0, 0, axis);
  }
}

static FilterResult SDLCALL Filter(void *context, SDL_Event *event) {
  (void)context;
  uint32_t device = 0;
  const int button = Pressed(event, &device);
  if (button) s_select_alone = false;
  if (button && !Press(button, device)) return false;
  switch (event->type) {
    /* The game still has to hear about sticks and buttons let go of. */
    case SDL_CONTROLLERBUTTONUP:
      if (SNESRECOMP_SDL_EVENT_BUTTON(*event) == SDL_CONTROLLER_BUTTON_BACK)
        ReleaseSelect((uint32_t)SNESRECOMP_SDL_EVENT_BUTTON_DEVICE(*event));
      Swap(event);
      return true;
    case SDL_JOYBUTTONUP:
      if (event->jbutton.button == SDL_CONTROLLER_BUTTON_BACK && !SDL_GameControllerFromInstanceID(event->jbutton.which))
        ReleaseSelect((uint32_t)event->jbutton.which);
      Swap(event);
      return true;
    case SDL_CONTROLLERBUTTONDOWN: case SDL_JOYBUTTONDOWN:
      Swap(event);
      return true;
    case SDL_CONTROLLERAXISMOTION: {
      const bool open = PascalMenu_IsOpen();
      if (!open) s_stick[0] = s_stick[1] = 0;
      if (!open && !PascalBook_IsOpen()) return true;
      const int axis = SNESRECOMP_SDL_EVENT_AXIS(*event), value = SNESRECOMP_SDL_EVENT_AXIS_VALUE(*event);
      if (open && (axis == SDL_CONTROLLER_AXIS_LEFTX || axis == SDL_CONTROLLER_AXIS_LEFTY))
        MoveStick(axis == SDL_CONTROLLER_AXIS_LEFTY, value);
      return abs(value) < kStickOff;
    }
    /* SDL makes the events above out of these, so only a stick it does not
     * know as a controller, which the host reads directly, is held back. */
    case SDL_JOYAXISMOTION:
      return (!PascalMenu_IsOpen() && !PascalBook_IsOpen()) || abs(event->jaxis.value) < kStickOff ||
          SDL_GameControllerFromInstanceID(event->jaxis.which);
    default: return true;
  }
}

void PascalMenuPad_Attach(struct SDL_Window *window) {
  (void)window;
  SDL_SetEventFilter(Filter, NULL);
}
