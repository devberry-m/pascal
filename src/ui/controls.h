#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

union SDL_Event;

/* Everything that a key or a button can do, and which ones do it now. The player changes that in the settings under
 * Controls. The game's own buttons stay where the host keeps them, keybinds.ini and config.ini, and so do the keys of
 * what the host does. The rest is in pascal.ini, as far as it is not as it was at first. */

typedef enum PascalAction {
  kPascalAction_None = -1,
  kPascalAction_Up, kPascalAction_Down, kPascalAction_Left, kPascalAction_Right, kPascalAction_Confirm,
  kPascalAction_Cancel, kPascalAction_X, kPascalAction_Y, kPascalAction_L, kPascalAction_R, kPascalAction_Start,
  kPascalAction_Select,
  kPascalAction_Hold15, kPascalAction_Hold2, kPascalAction_Hold3, kPascalAction_Toggle15, kPascalAction_Toggle2,
  kPascalAction_Toggle3, kPascalAction_FastForward,
  kPascalAction_Settings, kPascalAction_Database, kPascalAction_Map, kPascalAction_Minimap, kPascalAction_Heal,
  kPascalAction_Walk, kPascalAction_Language, kPascalAction_StatusBar, kPascalAction_Screenshot, kPascalAction_Video,
  kPascalAction_Previous, kPascalAction_Next,
  kPascalAction_SaveStates, kPascalAction_Rewind, kPascalAction_Pause, kPascalAction_Fullscreen,
  kPascalAction_VolumeUp, kPascalAction_VolumeDown, kPascalAction_Fps, kPascalAction_Restart, kPascalAction_Bigger,
  kPascalAction_Smaller,
  kPascalAction_Load, kPascalAction_LoadLast = kPascalAction_Load + 9,
  kPascalAction_Save, kPascalAction_SaveLast = kPascalAction_Save + 9,
  kPascalAction_Shown, /* how many there are in the settings; the rest gives way to them */
  kPascalAction_HostScreenshot = kPascalAction_Shown, kPascalAction_HostPause, kPascalAction_HostRenderer,
  kPascalAction_HostWide,
  kPascalActionCount,
} PascalAction;

typedef enum PascalDevice { kPascalDevice_Keyboard, kPascalDevice_Controller, kPascalDeviceCount } PascalDevice;

/* A key is kept as SDL's scancode, with what has to be held besides. A button is kept as SDL's number and 1, or one of
 * the triggers, and more if Select has to be held with it. The number is that of the button's place, whatever the
 * setting "Controller layout". 0 is none. */
enum { kPascalKey_Shift = 1024, kPascalKey_Ctrl = 2048, kPascalKey_Alt = 4096, kPascalKey_Plain = 1023 };
enum { kPascalButton_LeftTrigger = 101, kPascalButton_RightTrigger = 102, kPascalButton_WithSelect = 128 };

int PascalControls_Get(PascalAction action, PascalDevice device);
/* Whether it is a button of the game, which the host hands on by itself. */
bool PascalControls_IsGame(PascalAction action);
/* Whether it lasts as long as it is held. */
bool PascalControls_IsHold(PascalAction action);
/* What the host calls it, or 0 if it is not the host who does it. */
int PascalControls_HostCommand(PascalAction action);

/* What the key of an event does, held keys included; 0 for none. */
int PascalControls_KeyOf(const union SDL_Event *event);
bool PascalControls_IsModifier(int key);
/* What a key or button does while the game runs, or while the settings or the player's pages are open. There the arrow
 * keys, Enter, Space and Esc always work, and so do the directions, A and B of a controller if they have no other use. */
PascalAction PascalControls_ForKey(int key, bool pages);
PascalAction PascalControls_ForButton(int button, bool pages);
/* The same with the buttons as they were at first, for those on a touch screen: they have names. */
PascalAction PascalControls_ForTouch(int button, bool pages);
/* Whether its key is down. */
bool PascalControls_KeyIsDown(PascalAction action);

/* ---- For the player to read ---- */

/* The name of a key or button. Up to four such names can be in use at a time. */
const char *PascalControls_NameOf(PascalDevice device, int value);
/* What to press on the controller, or on the keyboard if there is none; NULL if nothing is set. */
const char *PascalControls_Name(PascalAction action);
/* The same, but rather that of the other device than none, and rather "the Map key" than nothing. */
const char *PascalControls_Say(PascalAction action);
/* What to press for this in the settings and on the pages, where some keys always work. */
const char *PascalControls_OnPage(PascalAction action);
/* The two that turn to the previous and next tab, such as "Q, E", or "" if there are none. */
const char *PascalControls_Turning(void);
/* The text with what to press in place of names such as {Map}, which are those in pascal.ini. */
const char *PascalControls_Fill(const char *text);

/* ---- In the settings ---- */

const char *PascalControls_Label(PascalAction action);
const char *PascalControls_Help(PascalAction action);
/* The heading that an action stands below, if it is the first one there, or NULL. */
const char *PascalControls_Heading(PascalAction action);
/* What it was at first. */
int PascalControls_First(PascalAction action, PascalDevice device);
bool PascalControls_IsChanged(PascalAction action, PascalDevice device);
int PascalControls_Changes(void);

/* From here on the next key, or the next button, is for this action. */
void PascalControls_Ask(PascalAction action, PascalDevice device);
void PascalControls_StopAsking(void);
bool PascalControls_Asks(void);
/* The answer. Whoever else used it gets what this action had, or nothing. True if something changed. */
bool PascalControls_TakeKey(int key);
bool PascalControls_TakeButton(int button);
bool PascalControls_Remove(PascalAction action, PascalDevice device);
/* What came of the last change, or why there was none, or NULL. Forgotten as soon as something else is asked. */
const char *PascalControls_Note(void);
void PascalControls_ForgetNote(void);
/* All as it was at first. */
void PascalControls_Reset(void);
/* The setting "Controller layout" has changed: whatever is on A is on B now, and the other way round. */
void PascalControls_LayoutChanged(void);

/* ---- Files ---- */

/* Looks again at what the host has. */
void PascalControls_Read(void);
/* For config/runtime_config.c. False if there is no such name. */
bool PascalControls_Restore(const char *name, int value);
bool PascalControls_Write(FILE *f);
/* Host hook: names of keys that config.ini cannot have as they are. */
int PascalControls_KeyNamed(const char *name);
