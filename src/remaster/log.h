#pragma once
#include "remaster/page.h"

/* The last things said, for reading again. */
void PascalLog_Note(const PascalPage *page);
int PascalLog_Count(void);
/* 0 is the newest. `speaker` is set when the game names one. */
const char *PascalLog_Line(int index);
void PascalLog_Forget(bool clear_all);
