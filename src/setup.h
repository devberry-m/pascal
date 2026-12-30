#pragma once

/* What the setup program can do without its window, for RecompLauncher and other programs that set games up:
 *
 *   pascal --prepare --rom=FILE   builds the game from this ROM, see tools/prepare.py. Without --rom, from the copy it kept.
 *   pascal --play [options]       starts the finished game directly. With --launcher, its launcher opens first.
 *
 * With RECOMPLAUNCHER_DATA set, the game is built and kept in that folder, with its saves, settings and logs.
 *
 * Returns the exit code, or -1 if neither was asked for and the program goes on as usual. */
int PascalSetup_Run(int argc, char **argv);
