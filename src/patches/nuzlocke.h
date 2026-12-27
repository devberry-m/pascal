#pragma once

/* A Nuzlocke run, after the rules that players made up for another game: one demon may join by talking in each area,
 * and a demon that falls is gone for good. People can be brought back as usual, for the story needs them, and after a
 * lost battle the player goes on from the last save, where those who fell are missing. Demons from fusion and from the
 * story are free. What the run remembers is in patches/run.h. */

/* Before each frame: arms the hooks of a run and sees to what falls outside of battle. */
void PascalNuzlocke_Update(void);
