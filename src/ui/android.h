#pragma once

/* To be called before the host starts: the launcher then asks for files the way Android does. */
void PascalAndroid_Start(void);
/* When the game ends: lets go of the controllers. */
void PascalAndroid_Stop(void);
