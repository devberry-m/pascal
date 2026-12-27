#ifndef PASCAL_UI_WINDOW_ICON_H
#define PASCAL_UI_WINDOW_ICON_H

struct SDL_Window;

void PascalWindowIcon_Set(struct SDL_Window *window);
const char *PascalWindowIcon_LauncherPath(void);

#endif
