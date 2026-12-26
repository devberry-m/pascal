# Technical notes

How the port was tested, how it is put together and what to know before changing
it. For what it does for the player, see the [feature guide](FEATURES.md).

- [What has been checked](#what-has-been-checked)
- [How it is compiled](#how-it-is-compiled)
- [Hooks](#hooks)
- [Settings and presets](#settings-and-presets)
- [What the player knows about demons](#what-the-player-knows-about-demons)
- [The English text](#the-english-text)
- [Layout](#layout)
- [Packages](#packages)

## What has been checked

Early, and not a finished port. Checked so far on Linux, by scripted play:

- boot, title, the opening dream with naming and stat allocation, home and its
  menus, the first city map, the shopping mall, shops and street battles
  (fight, escape, talk, auto and defeat)
- the story, from power-on to the credits of the Neutral ending, played by a
  script that had help: no random battles, health that stays full, raised levels
  and some gear and money. Nothing in the port stood in its way
- the ways to the Law and Chaos endings, with the same help: from where they
  leave that game, before and after the fight in Shinagawa, to the credits
- an office building's random battles, terminal transfer and terminal saves,
  reached by a test shortcut
- loading saves made at home and at a terminal after a restart

Ten of those routes were also run with every routine interpreted. The game's
state and every distinct picture came out the same, in the same order. Loading
can still take a frame more or less.

Much more of the game was compared with the interpreter in the same way, piece by
piece, by a test script that jumps to each piece. The game's state was the same
in every case:

| Compared | Cases |
|---|---|
| Battles with every demon: fighting, talking, automatic and mixed | 1024 |
| Bosses and other scripted fights | 422 |
| Every skill and usable item, in battle and from the menu | 340 |
| Every shop, buying and selling | 80 |
| Every event square in the dungeons, and everyone who speaks there | 2591 |
| Every entrance and message on the city map | 100 |
| Every message in the game, taking the first and the last answer | 5248 |
| Fusing two or three demons, carried through | 600 |
| Fusing a demon with a sword, and the dog's fusion | 43 |
| Random play from several saves | 120 |
| The three endings, to the last card | 3 |

In 103 of these cases a few pictures differ: by one line where the screen is
split or its colors change partway down, or in the frame in which a dark screen
starts to light up.

Not yet checked: the story played without that help, audio by ear, speech by ear and macOS. Of physical controllers only one, an 8BitDo on Linux, was
tried. The Windows build was only tried under Wine, where the opening and a
battle came out the same as on Linux.

About 70% of the game's processor work runs as compiled C, not counting the time
it spends waiting for the next frame. The framework's interpreter runs the rest:
hardware access, interrupts, task switches and 17 routines that the recompiler
cannot translate.

## How it is compiled

`recomp/generate.toml` runs two of this project's tools around the recompiler:

- `tools/find_routines.py` follows the code in your ROM from its entry points and
  lists every routine, the register widths it is called and returns with, and the
  targets of its jump tables. The list goes to `src/gen.cfg/` and is not
  committed.
- `tools/fix_stack_guard.py` corrects a stack limit in the generated C that would
  leave everything the main loop calls to the interpreter.

`cmake/patch_framework.cmake` builds corrected copies of six framework files and
leaves the submodules alone. One keeps a routine compiled after it touches a
hardware register; the others fix a layer order, two defaults, a menu line and
the sound on a busy computer.

The game runs three cooperative tasks, each with its own stack. A task yields by
calling `$00:82AA` or `$00:829F`, which pop their own return address, store it as
the task's resume point and switch stacks. A C function cannot return through
that, so `src/patches/tasks.c` unwinds to the interpreter, which performs the
real switch. When the task's turn comes again, the same file re-enters its
routines in compiled code. Any new hook that can reach a yield has to respect
this.

`tools/parse_dasm_hints.py` is not part of the build. With a local clone of
[smt1dasm](https://github.com/spannerisms/smt1dasm) it writes names, call targets
and memory addresses for looking things up. That disassembly is GPL-3.0, so its
output stays outside this repository.

## Hooks

The options that change the game do so through `mod_hook` and `mod_operand`
lines in `recomp/bank*.cfg`, answered by `gameplay.c`, `auto_walk.c`,
`demon_memory.c`, `battle_names.c` and `spell_fixes.c` in `src/patches/`. Generate the code again
after changing those lines. A hook may run twice in a row when the interpreter and
compiled code hand over to each other at its address, so it has to give the same
result the second time.

## The broken spells

Sukukaja, Sukunda and Fog Breath move the counters at `$0592` (ours) and `$0594`
(theirs), which the original never reads. The hook at `$01:D03F`, where weapons
and spells meet on their way to the dodge roll, sets the number that the next
instruction adds: 24 in the original, and 6 more or less for each step.

The game compares every new step with its limit without a sign, so a lowered side
can hardly be raised again and a raised one cannot be lowered. Hooks after those
comparisons, for attack (`$058A`), defense (`$058E`) and accuracy, set the carry
flag as a comparison with a sign would.

Demons do not list Sabbatmaon because the list stops one skill before it, and its
row in the table of effects only says "failed". The fix moves the end of the list,
sends the spell to the row of Sabbatma and comes back for the next demon while
there is room.

## Names in battle

A message says whom it is about by the kind of demon at `$0A3E`, which is the same for
both sides. The game sets it at 40 places, each time from the record of the fighter in X
or Y, and records from `$0600` on are enemies. `battle_names.c` hooks those places and the
two that print a name, so that `windows.c` can color it.

## Settings and presets

`src/config/options.c` is one table with every option: its group, name and help,
its value in each preset and what has to be on for it to matter. The settings
menu, the presets and the speech are all made from it, so a new option needs a line
there and one in `runtime_config.c`, which reads and writes `pascal.ini`. A preset
only fills in values. The rest of the program looks at the values and never asks
which preset is on.

## The Demo Sandbox

`src/game/sandbox_save.c` is one save file of the game, 4 KB of which most is zero. It
was made by playing: a script went through the story up to where the heroine joins, the
party won the fight that brought it to level 20, so that the game worked out its figures
itself, and it was saved at the Terminal in Shinjuku. Demons, gear and money were chosen by
the script. A save file holds what a player owns and has done and no part of the ROM. A save
*state* would hold pictures of the game, so none is in this repository.

`src/ui/sandbox.c` writes the player's save, moves the framework's save folder to
`saves/sandbox`, restarts the console and then runs through the logos and the title
without showing them, pressing the buttons for "Continue" and file 1. While it is on,
`PascalConfig_Save` writes nothing.

## What the player knows about demons

The original has no record of how demons take attacks, so `demon_memory.c` keeps
one: a bit for each of 14 kinds of attack and 255 demons, all of them set for a
demon that was ever with the player, and the last 18 bosses. The hook at
`$01:D78C`, just before the game looks up how a target takes a blow that has
landed, sets the bits.

A save file of the game is `$1000` bytes, of which `$E00` to `$FF7` are never used.
The record fills those 504 bytes. The hooks at `$02:D450` and `$02:D4AF` write and
read it with the file, and the rest of the file stays as the game makes it. Save
states carry the same bytes at their end, and a state without them still loads.

## The pictures in the Compendium

`src/game/pictures.c` puts them together from the player's ROM, so none are in this
repository. Eight bytes for each demon at `$07:C14F` name its tiles (banks `$28` to
`$2F`, not compressed), its palette and two animations that lie over each other. An
animation is a list of layouts, and how long each one stays.

All 255 were compared with the sprites on the screen in a real battle, and every dot
was the same. The one change: what the game shows for less than four frames is mixed,
because fire and ghosts, which it makes see-through by flickering, would only flicker
when enlarged.

The people on the status page come from the same file. The game has a second table for
whoever stands in a scene, ten bytes each at `$02:EB6A`: an animation, up to six sheets
from bank `$24` on and a palette at `$1C:B000`. The heroine and the friend on the side of
Law are figures from there. The friend on the side of Chaos is among the bosses. Flags
`$54` and `$49` tell when the heroine and he change their looks. The game never shows the
hero, so a young man from one of its towns stands in for him.

## Menus in the wide screen

The game opens a menu line by line. Its window grows for three frames per line and
each text waits for two or three more. With Message speed on Fast, hooks at
`$00:BAA6`, `$00:BB08`, `$0F:9350`, `$02:FCFE` and `$01:81AA` leave those waits out.

Which text is on its way stands at `$0A22` (number), `$0A24` (group) and `$0A26`
(bank). In group 0 of bank 3 some texts are only ever the heading of a list, so
`page.c` knows from the first frame that a list is coming. Until its cursor is there,
for up to 24 frames, the last picture simply stays. The same goes for a list that
closes.

`src/patches/roster.c` looks after "Status". The game spends about 97 of its frames on
the way from somebody's page back to the list, most of them on small steps of a fade or
a window. While it only draws there, a hook at its wait for the next frame
(`$00:81FC`) sends it through its refresh routine at once, so three or four of its
frames fit into one. The sound chip notices nothing. Video memory counts as open
meanwhile, since the beam would be drawing. The last picture stays until the next
one is ready. The way back takes about 33 frames now.

A page is drawn from the record that `$0715` names, so L and R only change that. The
game has two kinds of pages and leaves each its own way. In the wide screen it always
opens the one for people, with the hero's below, which nobody sees.

## Music while the game is paused

While the database or the map is open, `src/ui/music.c` gives the console's sound chip
the time that has passed, and the game's processor none. The chip plays its song by
itself. Afterwards its clock is put back, so that both sides still agree on when
something is said. The game then goes on picture by picture as it would have without
the pause.

## Screenshots and videos

`src/ui/capture.c` takes the finished picture from the overlay, before its own
messages are drawn on a copy. A thread of its own hands the pictures of a video to
`ffmpeg`, by the clock and not by the game's frames, so a video runs as long as it
took. The sound comes from one line added to the framework's mixer in `host_main.c`
and goes into a WAV file, and `ffmpeg` joins the two at the end. If that fails, both
parts stay in the folder. With `PASCAL_CAPTURE_STATES=1` in the environment, each
file also gets a save state and a copy of the settings beside it, for reports of
faults.

## The English text

The Japanese stays in the player's ROM: `translations/en` holds only keys and
English. The game runs and types as it always does, and the English is drawn
over the finished picture, so it changes neither the game's state nor its
timing. `src/ui/script.c` finds the text on the screen by comparing its tiles with
the script in the ROM. `translations/README.md` explains how to change a line. Check the result
with `python3 tools/check_translation.py`, which reports missing lines and lines
that do not fit their box.

### Signs over doors

STAIRS, BAR and the like are not part of the script. They are a table at `$07:F081`,
eight bytes each, in letters of their own whose tiles have no dark ground. The game
types them into the view and then blinks a cursor behind them. After the great
destruction it counts 15 entries further, where four shops have new names and the
other signs are listed a second time.

`page.c` reads what stands there by the shapes of the tiles and leaves the cursor
out. `PascalScript_Sign` finds the sign by its whole word, or while it is typed by
its number at `$0E00`, and gives as many letters of the English as the game has
typed. Only the wide screen does this. The keys are `door.00` to `door.12`.

### The other scripts

`src/script/` reads them from the files that the player chose in the launcher, as
resources of the package `mods/preloaded/packages/pascal.scripts`. Each text gets
the key of the same Japanese text in `translations/en`, so everything else works as
with Pascal's own.

- **The patches** (`patch_file.c`, `patch_text.c`) are known by their SHA-256. One is
  applied to a copy of the ROM in memory, which is only read and never run. The fan
  translation kept the order of the messages and the commands between the words, so
  each message is walked beside the Japanese one, and the texts between the same
  commands belong together.
- **The iOS version** (`app_text.c`) is read by `translations/ios.txt`, a list of
  offsets and lengths in the app's program file. It holds numbers only. Digests of
  the areas it uses make sure that it is the same program, and an encrypted one is
  refused.
- **Pages** (`pages.c`). A text that is too long for its box is divided. The hook at
  `$00:8238` keeps a button press from the game while there is a page left, and
  those at `$0F:ED38` and `$0F:F804` lengthen the pauses of the endings and the
  credits. They are armed only while such a script is shown, the first also while
  the port walks for the player.

## Layout

| Path | Contents |
|---|---|
| `recomp/` | Analyzer configuration |
| `src/patches/` | Game state readers, gameplay hooks and the record of demons |
| `src/ui/` | Overlays, what the settings menu does and text |
| `src/script/` | Reads the other English scripts from the player's files |
| `src/game/` | What the game's own tables and scripts say: items, demons and their pictures, fights, fusion, talks, places |
| `src/remaster/` | The wide screen, and the pages of the settings on both screens |
| `src/gfx/` | HD sprite replacement, and the picture in separate layers |
| `docs/` | The feature guide, this page and their pictures |
| `translations/` | Pascal's own English, keyed by ROM address, and where the iOS version has its texts |
| `mods/preloaded/` | The package that lets the launcher ask for the other scripts' files |
| `src/config/` | The table of options, the presets and the saved settings |
| `fonts/` | Atkinson Hyperlegible, under its own licence |
| `cmake/` | Corrections to six framework files |
| `scripts/` | Packaging, and the scan for things that must not be public |
| `tools/`, `tests/` | ROM check, routine finder, other tools and their tests |

## Packages

A package holds no game code. It is a setup program with the recompiler and this
source, and it generates and builds the game from the player's own ROM. It needs
a build configured without generated code, from a clone with an empty `src/gen`:

```sh
cmake -S . -B build-setup -DCMAKE_BUILD_TYPE=Release -DSNESRECOMP_SETUP_HOST=ON
cmake --build build-setup -j4
SNESRECOMP_ROM=~/.cache/pascal/stock-j10.sfc \
    bash scripts/package_release.sh build-setup
```

The zip lands in `dist/`. `scripts/scan_release.py` checks it for game data,
generated code and personal details, and a zip that fails is renamed. Run the
scan without arguments to check the repository before you commit.

`--embed-toolchain` puts the build tools named by `RETCOMM_TOOLCHAIN_DIR` into the
zip, as in the releases. The Linux pack of those tools holds the compiler six
times under different names. `scripts/slim_toolchain.py` puts links in their
place, which makes the zip 293 MB instead of 865.
