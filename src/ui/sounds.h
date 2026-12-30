#pragma once

/* The sounds of the game's own menus, for ours. They are made from the player's ROM by a sound chip of our own, which
 * the game knows nothing about, so that neither its memory nor its music is touched. */

/* Of several in one turn of the host's loop, only the last one of these is heard. */
typedef enum PascalSound {
  kPascalSound_None,
  kPascalSound_Move,
  kPascalSound_Cancel, /* also for what is not possible, as in the game */
  kPascalSound_Confirm,
  kPascalSoundCount
} PascalSound;

void PascalSounds_Play(PascalSound sound);
/* Once for every turn of the host's loop, after the input. */
void PascalSounds_Update(void);
