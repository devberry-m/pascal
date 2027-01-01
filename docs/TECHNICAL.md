# Technical notes

How the port was tested, how it is put together and what to know before changing
it. For what it does for the player, see the [feature guide](FEATURES.md).

- [What has been checked](#what-has-been-checked)
- [How it is compiled](#how-it-is-compiled)
- [Hooks](#hooks)
- [The challenge modes](#the-challenge-modes)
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

The challenge modes were checked in the same ways. With all of them off, 60 stages of the story from power-on to the
credits and 92 random games from other saves leave the game in the same state as the version before them. With nearly all
of them on at once, those stages and the ones to the other two endings can still be finished, and native and interpreted
code agree. Every boss was fought on Merciless, and 48 scenes were played with memory checks. The strength of the
difficulties itself comes from simulated battles, not from people who played the game through. The simulation was held
against nearly a thousand fights in the game itself, with the same parties and tactics, both ordinary ones and bosses.
But for one boss the results agreed closely.

Not yet checked: the story played without that help, audio by ear, speech by ear and macOS. Of physical controllers only one, an 8BitDo on Linux, was
tried. The Windows build was only tried under Wine, where the opening, a battle
and 80,000 frames with the challenge modes on came out the same as on Linux.

About 70% of the game's processor work runs as compiled C, not counting the time
it spends waiting for the next frame. The framework's interpreter runs the rest:
hardware access, interrupts, task switches and 17 routines that the recompiler
cannot translate.

## How it is compiled

`recomp/generate.toml` runs two of this project's tools around the recompiler:

- `tools/find_routines.py` follows the code in your ROM from its entry points and
  lists every routine, the register widths it is called and returns with and the
  targets of its jump tables. The list goes to `src/gen.cfg/` and is not
  committed.
- `tools/fix_stack_guard.py` corrects a stack limit in the generated C that would
  leave everything the main loop calls to the interpreter.

`cmake/patch_framework.cmake` builds corrected copies of nine framework files and
leaves the submodules alone. One keeps a routine compiled after it touches a
hardware register; the others fix a layer order, defaults, a menu line, the
second window, rewind state isolation, setup rebuilds and the sound on a busy computer. Android needs two more, for the
launcher.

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
`demon_memory.c`, `battle_names.c`, `spell_fixes.c`, `bug_fixes.c`, `difficulty.c`, `nuzlocke.c`
and `limits.c` in `src/patches/`. Generate the code again
after changing those lines. A hook may run twice in a row when the interpreter and
compiled code hand over to each other at its address, so it has to give the same
result the second time.

`BugFixes` switches the Japanese 1.0 corrections as a group. Original disarms all of them.
The battle and fusion previews read the same setting. The last byte of the existing run
record holds five pending story rewards as bits. Saving, loading or rewinding preserves
them without changing the save size.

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

## The challenge modes

With all of them off, no hook of theirs is armed and nothing is written: the game's state is the same as without them.

**Difficulty.** `src/game/difficulty.c` holds the numbers, as a function of the enemy's level, so that the damage
forecast and the game agree. The hook at `$01:D17D` changes the damage of a blow once everything else about it is
settled. `src/game/enemy_mind.c` weighs what an enemy could do and only reads memory. For each attack and each target it
works out what damage, ailment or help would come of it, by the same tables as the game. The hooks at `$01:C14A` (what
an enemy will do) and `$01:CB5E` (the order of its targets) put its choice in place of the game's. Luck comes from the
game's own random numbers, so a loaded state goes on as before. Two fields of a record that the game only uses for
people hold what a boss did last and for how long it cannot be held again. Two hooks see to the latter: `$01:CAB0` at
the start of a turn and `$01:C0DB` before a round, because the game gives no turn at all to whoever is frozen, bound or
asleep by then.

The numbers were found by simulating many thousands of battles between parties and enemies of the same level.

**A run.** What a playthrough has to remember is in `src/patches/run.c`: 56 bytes at `$0728`, which the game never
touches and which lie in the part of memory that goes into a save file. They hold the seed of the randomizer
(the player's own from `Seed` in `pascal.ini`, or one by chance), a second one that tells playthroughs apart, whether
it is a Nuzlocke run, which of 160 places and districts have given their demon and the last sixteen that fell (up to twelve shown in the settings menu).
A game that needs none of this leaves the bytes at zero, so its save files stay as the original makes them.

When a demon falls, `run.c` also strikes it from the save files of the same run and writes them to the disk at once, so
switching the game off does not bring it back. A run refuses rewinding and loading states: `cmake/patch_framework.cmake`
puts that question before both. From the title screen a state can be loaded. It also brings the save files back as they
were, so `run.c` keeps those of a run as they are now, and the game in the state goes on as a standard one. Only two
states are the run itself: the one of Autosave and the one with which the game restarts to apply a setting.

**The randomizer** changes no code. It rearranges four tables of the ROM in memory: chests (`$07:AAC0`), what demons
drop (`$07:CBFA`), the lists of the shops (`$03:A1EA`) and who is met where (`$07:BD49`). The numbers it draws depend on
the number of the run and on the place alone, so it can be switched off and on again. Only demons from lists that some
place in the game uses are shuffled (`PascalDemon_MarkMet`): one from an unused list would take the place of a demon that
nobody could meet any more. The first use keeps a copy of the
tables, and switching it off puts them back byte for byte. The ROM file is never written.

## Saving at a Terminal

The game copies a save over two or three frames (`$02:D3F7`) and marks it as good at the end. The mark is always the
same eight bytes and says nothing about the rest, so half a new save over an old one would load as well.
`src/game_rtl.c` shows everybody outside the game the save files as they were until the last byte is written, also with
run-ahead. If the player closes Pascal after "Yes", the game goes on until the save is complete. A state cannot be made
between "Yes" and the end of the copy, and one from an earlier version that was is refused: it would write the file as
soon as it is loaded. A script closed the program on each of the 25 frames after "Yes", over an empty file and over an
older save, with and without run-ahead: the file always held the whole new save.

`src/patches/save_file.c` reads and writes `save.srm` instead of the framework, which took a file that could not be
read for an empty one, wrote over it when the program ended and made the backup a copy of the save at every end. Now a
file that is locked, cut short or missing is never written over. Nothing is written as long as nothing was saved, and
each file is replaced in one step. `tests/test_save_file.py` goes through these cases, and a script played them in the
game.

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

## Achievements

`src/ui/achievements.c` is the only part that talks to the Recomp Achievements library in `libs/recomp-achievements`. The
library reads the console's memory once per frame and looks after both kinds: RecompLauncher's, over the channel named in
`RL_SESSION`, and those of RetroAchievements, in casual mode.

- Addresses up to `$01FFFF` are the console's memory, those from `$020000` the battery save. RetroAchievements knows the
  game by the hash of the ROM. It is made from the copy in `src/script/patch_file.c`, which random items and demons do
  not touch.
- `Obstacle()` decides whether RetroAchievements count. It compares every option in the groups Challenge and Rules with
  its value in the Original preset, so a new option there is covered without another line.
- A loaded state clears what the rules have counted so far. The library is told apart whether a state was loaded by the
  player, which makes RecompLauncher's unlocks Casual, or by Pascal when it goes on where you left off.
- Most achievements in RecompLauncher's list are rules about the game's memory. `src/ui/deeds.c` tells the launcher by
  name of the few that no rule can express: how many kinds of demons were ever with the player, all twelve jewels in the
  bag, a building walked in full and a boss beaten before it could act. What a loaded save has already is sent as earned earlier.
- `src/patches/run.c` notes in the save whether a playthrough was on Hard or Merciless, or random, from its start. The
  note is made before the first battle and is gone once the setting is turned down. The list reads it at `$072A`.
- `src/ui/presence.c` writes the line about where the player is. `src/ui/discord.c` can show it as a status on Discord,
  through the socket or pipe that the Discord program opens on the same computer. The number of Pascal's application at
  Discord is `PASCAL_DISCORD_APPLICATION` in `CMakeLists.txt`. If you leave it empty the setting is not there.
- The library's own code sends the requests on Windows (WinHTTP) and Linux (libcurl, loaded after signing in). On
  Android `GameActivity.ask` does.
- On Linux and macOS the token is written with access for the user alone. On Android it lies in the app's private folder,
  on Windows beside `pascal.ini` with the rights of that folder.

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

Most "..." in the story are a phrase of their own at `$08:8062`: three dots and a wait of
30 frames. On Fastest the hook at `$03:A99A` cuts that wait to one frame. `TypedEnglish`
in `src/ui/script.c` lines the pauses up: if the English has as many "..." as the
original, it stops at the same one.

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

### Japanese on the wide screen

The wide screen draws Japanese through the same code as English. `PascalScript_Transcribe`
writes a message down in the game's own characters: each one becomes a code point from
U+E000 on, which holds the number of its tile and its voicing mark (`src/ui/cells.h`).
Such text is ordinary UTF-8 to everything that wraps, cuts or colors it, and `paint.c`
draws those code points with the tiles from the ROM. The readable font has no kana, so
text with such characters always uses the tiles.

What the game has a name for goes through `src/remaster/names.c` on its way to the
screen: `PascalUi_NameOf` and `PascalUi_PersonName` give the name in the language that
is on, and `PascalUi_WithSides` puts the game's words for Law, Neutral and Chaos into a
text that is about to be drawn. The voice is always English and takes its names from
`PascalScript_NameOf`.

### The Classic screens

`src/remaster/classic.c` puts them together from the game's picture in layers
(`src/gfx/layers.c`) and what `page.c` has read. Nothing of it changes what the game
does. A `Grid` says where the game's pixels go and how large they are. The scene, the
panel, the buttons, the table and the windows are each drawn with their own.

- **The table** has columns that hold nothing. The room of a wide window goes there, and
  the cursor's bar goes on across it.
- **Pages of their own**, such as status, stay the 4:3 picture in the middle. The game's
  frame is known by the kind of the page and not by its color, since a fade changes that.
- **Between two pages** the game clears its screen or the table for a frame or two. The
  last picture stays meanwhile, for up to six frames.

Settings that need the wide screen ask `PascalConfig_IsWide()`, never the number itself.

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

### The edge of the city map

The game has room for 32 by 32 tiles of the city, 256 by 256 pixels, and uses it in a circle. At the start of a step to
the right or down it writes the next column or row over one that still shows at the opposite side. In 1992 the frame
covered that place. The wide views show it, so `src/remaster/city.c` remembers which tile belongs there until the step is
over and draws it with the graphics of the moment, because the water over the flooded city moves. On a step to the left
one of the two backgrounds is written a frame later than the other. For that frame the first column of pixels comes from
the other background, or in the flood from the pixels next to it, which is not always exact.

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
| `src/remaster/` | The wide screen, the Classic screens, the second screen and the pages of the settings on both screens |
| `android/` | The Android app around the game |
| `libs/recomp-achievements/` | The Recomp Achievements library, unchanged, under its own licence |
| `src/gfx/` | HD sprite replacement, and the picture in separate layers |
| `docs/` | The feature guide, this page and their pictures |
| `translations/` | Pascal's own English, keyed by ROM address, and where the iOS version has its texts |
| `mods/preloaded/` | The package that lets the launcher ask for the other scripts' files |
| `src/config/` | The table of options, the presets and the saved settings |
| `fonts/` | Atkinson Hyperlegible, under its own licence |
| `cmake/` | Corrections to framework files |
| `scripts/` | Packaging, and the scan for things that must not be public |
| `tools/`, `tests/` | ROM check, routine finder, other tools and their tests |

## Android

The app runs the whole game in the framework's interpreter. That needs no code made from a ROM, so one APK serves
everybody, and it asks for the ROM on the device. `tools/interp_tables.py` writes the three small files that take the
place of the generated code, from `recomp/` alone.

You need the Android SDK (platform 35, build tools, NDK 28), a JDK 17, CMake, Ninja and Python. Gradle is not used:

```sh
export ANDROID_HOME=~/Android/Sdk JAVA_HOME=/path/to/jdk-17
python3 tools/build_android.py          # build-android/pascal-<version>-android-test.apk
```

Without more, the APK is signed with a test key made on your computer. Android only updates an app with the key it was
installed with, so a release needs one that stays the same. Make it once, keep it and its password safe and out of
the repository, and name both in `PASCAL_KEYSTORE` and `PASCAL_KEYSTORE_PASSWORD`:

```sh
keytool -genkeypair -keystore pascal-release.keystore -alias pascal -keyalg RSA -keysize 4096 -validity 10000
```

- `android/java/pascal/` has the activity, the buttons on the screen and the window on the second display.
- The second screen is off by default, except where the other display is less than 1.5 times as wide as high. That is
  a handheld's lower screen; on a television the picture of the game should stay.
- `src/ui/android.c` stands in for `src/ui/second_window.c`. It draws the lower screen, passes on its taps, turns the
  buttons into a controller for SDL, and gives player 1 to the controller used last.
- The app is built with the framework's `release` profile, as all builds are, and optimized as a whole
  (`android/exports.map` lists what stays visible to Java). With the framework's `quick` profile the same tablet reached
  41 frames a second instead of 60.
- Three quarters of the console's time the game only waits for the next frame. `cmake/patch_framework.cmake` lets the
  framework skip through that loop, with every run ending at the same clock as without skipping.
- The framework writes the battery save when the program ends. Android ends programs without asking, so the app writes
  it within half a second of a save in the game, and when it goes to the background.

Checked on a Galaxy Tab A9+ (Android 16, Snapdragon 695, 1920x1200) and in the emulator (Android 14, x86-64), with one
display and with a second one that Android simulates: choosing a ROM, playing by touch and with a simulated controller,
fights, saving, ending the app by force and going on, sleeping and waking. The tablet holds 60 frames a second in the
wide screen with both displays. The exception is the screen full of code at the start of a new game: the game keeps its
speed there, but only about 20 pictures a second are shown, as its video mode takes the framework's slow renderer.
The sound was judged by ear and a real controller was used on the tablet too. A player ran 0.1.2 on an AYN Thor Pro
(Android 13): the lower screen came on by itself, and touch, the built-in controls, sleeping and waking, saves and 60
frames a second were fine. They found wrong tiles at the edge of the city map, on every system (see
[The edge of the city map](#the-edge-of-the-city-map)).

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

A build leaves a copy of `SOURCE_REVISIONS`, which names the commits a package was made from, beside the game. If the
player copies a newer package over the folder, the two differ and the setup asks for a rebuild. Dates would not do: those
in a zip are older than the game that was built before it was unpacked.

The zip lands in `dist/`. `scripts/scan_release.py` checks it for game data,
generated code and personal details, and a zip that fails is renamed. Run the
scan without arguments to check the repository before you commit.

The setup program also works without its window, which [RecompLauncher](https://recomplauncher.com) uses:

```sh
./pascal --prepare --rom=FILE   # build the game, with progress on the standard output
./pascal --play [options]       # start the finished game directly, or its launcher with --launcher
```

`src/setup.c` has both, and `tools/prepare.py` does the building. It keeps a clean copy of the ROM beside the game and
builds only if the package or the ROM is another one. If `RECOMPLAUNCHER_DATA` names a folder, the game with its saves,
settings and logs goes to `build/` in there. With `RECOMPLAUNCHER=1`, nothing is downloaded or looked up online.
`recomplauncher.json` tells RecompLauncher all this and which settings it can show. `tests/test_recomplauncher.py` holds
it against the code.

`--embed-toolchain` puts the build tools named by `RETCOMM_TOOLCHAIN_DIR` into the
zip, as in the releases. The Linux pack of those tools holds the compiler six
times under different names. `scripts/slim_toolchain.py` puts links in their
place, which makes the zip 293 MB instead of 865.
