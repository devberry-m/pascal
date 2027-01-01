#include "ui/sign_in.h"

#include <string.h>

#include "sdl_compat.h"
#include "ui/achievements.h"

static SDL_Window *s_window;
static PascalSignInField s_field;
static char s_name[64], s_password[256];
static uint32_t s_listen_at; /* 0: nothing to wait for */

void PascalSignIn_Attach(struct SDL_Window *window) { s_window = window; }
PascalSignInField PascalSignIn_Field(void) { return s_field; }
const char *PascalSignIn_Name(void) { return s_name; }

/* A letter of more than one byte goes on with bytes of this kind. */
static bool GoesOn(char c) { return ((unsigned char)c & 0xC0) == 0x80; }

int PascalSignIn_PasswordLength(void) {
  int count = 0;
  for (const char *c = s_password; *c; c++) count += !GoesOn(*c);
  return count;
}

/* This also brings up the keyboard on the screen, where there is one. It should not learn the password. */
static void Listen(void) {
  s_listen_at = 0;
#if SNESRECOMP_SDL3
  const SDL_PropertiesID how = SDL_CreateProperties();
  SDL_SetNumberProperty(how, SDL_PROP_TEXTINPUT_TYPE_NUMBER, s_field == kPascalSignIn_Password
                        ? SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN : SDL_TEXTINPUT_TYPE_TEXT_USERNAME);
  SDL_SetNumberProperty(how, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
  SDL_SetBooleanProperty(how, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
  SDL_SetBooleanProperty(how, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, false);
  SDL_StartTextInputWithProperties(s_window, how);
  SDL_DestroyProperties(how);
#else
  SDL_StartTextInput();
#endif
}

/* From one field to the other. Android would not bring a keyboard back that has gone only just now. */
static void ListenAnew(void) {
#if SNESRECOMP_SDL3
  enum { kPause = 300 };
  const bool on_screen = SDL_ScreenKeyboardShown(s_window);
  SDL_StopTextInput(s_window);
  if (on_screen) {
    s_listen_at = (uint32_t)SDL_GetTicks() + kPause;
    if (!s_listen_at) s_listen_at = 1;
    return;
  }
#endif
  Listen();
}

void PascalSignIn_Poll(void) {
  if (s_listen_at && (int32_t)((uint32_t)SDL_GetTicks() - s_listen_at) >= 0) Listen();
}

void PascalSignIn_Ask(void) {
  const bool again = s_field != kPascalSignIn_None;
  s_field = kPascalSignIn_Name;
  memset(s_password, 0, sizeof(s_password));
  if (again) ListenAnew();
  else Listen();
}

void PascalSignIn_Stop(void) {
  if (!s_field) return;
  s_field = kPascalSignIn_None;
  s_listen_at = 0;
  memset(s_password, 0, sizeof(s_password));
#if SNESRECOMP_SDL3
  SDL_StopTextInput(s_window);
#else
  SDL_StopTextInput();
#endif
}

void PascalSignIn_Enter(void) {
  if (s_field == kPascalSignIn_Name) {
    if (!*s_name) return;
    s_field = kPascalSignIn_Password;
    ListenAnew();
  } else if (s_field == kPascalSignIn_Password && *s_password) {
    PascalAchievements_SignIn(s_name, s_password);
    PascalSignIn_Stop();
  }
}

static void Type(const char *text) {
  char *to = s_field == kPascalSignIn_Name ? s_name : s_password;
  const size_t size = s_field == kPascalSignIn_Name ? sizeof(s_name) : sizeof(s_password);
  size_t used = strlen(to), length = strcspn(text, "\r\n\t"); /* what is pasted can end in one of them */
  if (used + length >= size) return;
  memcpy(to + used, text, length);
  to[used + length] = 0;
}

static void TakeBack(void) {
  char *text = s_field == kPascalSignIn_Name ? s_name : s_password;
  size_t end = strlen(text);
  while (end && GoesOn(text[end - 1])) end--;
  if (end) end--;
  memset(text + end, 0, strlen(text) - end);
}

static void Paste(void) {
  char *text = SDL_GetClipboardText();
  if (text) Type(text);
  SDL_free(text);
}

bool PascalSignIn_HandleEvent(const union SDL_Event *event) {
  if (!s_field) return false;
  if (event->type == SDL_TEXTINPUT) {
    Type(event->text.text);
    return true;
  }
  if (event->type != SDL_KEYDOWN) return false; /* the game still has to hear about keys let go of */
  const int key = SNESRECOMP_SDL_EVENT_KEY(*event);
  if (key == SDLK_BACKSPACE) TakeBack();
  else if (key == 'v' && SNESRECOMP_SDL_EVENT_MOD(*event) & (KMOD_CTRL | KMOD_GUI)) Paste();
  else if (event->key.repeat) return true;
  else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_TAB) PascalSignIn_Enter();
  else if (key == SDLK_UP && s_field == kPascalSignIn_Password) PascalSignIn_Ask();
  else if (key == SDLK_ESCAPE) PascalSignIn_Stop();
  return true;
}
