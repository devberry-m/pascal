<p align="center">
  <img src="docs/images/banner.png" alt="Pascal: a native PC port of Shin Megami Tensei (1992), showing the same battle in the original 4:3 Japanese Super Famicom presentation and the new 16:9 wide-screen English layout"><i>"To fight demons, use the power of demons. This program will make it possible.<br>I pray that someone with courage will receive this..."</i>
</p>

**Pascal** turns the original 1992 Super Famicom release of ***Shin Megami Tensei*** into a native application for **Windows, Linux, macOS and Android**. Powered by static recompilation ([snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp)), it translates the cartridge's 65C816 machine code into C on your own computer and pairs the authentic 1992 simulation with everything a modern player could ask for: **five switchable script options, a 16:9 wide-screen layout, self-drawing dungeon and Tokyo maps, a Demonic Compendium, discoverable enemy affinities, fusion previews, harder difficulties, Nuzlocke runs, a randomizer, fixes for 1992's broken spells and screen-reader speech**.

**Play it untouched as it shipped in 1992, or turn on only what you want.** Every addition runs on top of the stock Japanese 1.0 logic, your saves stay compatible with the original, and the balance only changes if you turn on **Challenge** or **Rules** settings. You can change almost everything live, at any moment.

> [!IMPORTANT]
> **Bring your own Japanese 1.0 cartridge dump.** Neither this repository nor any release download contains a ROM, extracted game assets, fan-patch binaries or ROM-derived generated code. All screenshots and animations show Pascal running with a user-supplied stock Japanese 1.0 ROM.

<p align="center">
  <a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

<p align="center">
  <a href="#quick-start-release-setup-packs"><b>Quick Start</b></a> ·
  <a href="#choose-your-preset"><b>Presets</b></a> ·
  <a href="#what-pascal-adds"><b>Features</b></a> ·
  <a href="#five-ways-to-read-it"><b>Scripts & Translations</b></a> ·
  <a href="#player-guide"><b>Player Guide</b></a> ·
  <a href="#controls-at-a-glance"><b>Controls</b></a> ·
  <a href="#project-status"><b>Status & AI Disclosure</b></a> ·
  <a href="#build-from-source"><b>Build from Source</b></a> ·
  <a href="#credits-acknowledgments--license"><b>Credits & License</b></a> ·
  <a href="docs/TECHNICAL.md"><b>Technical Notes</b></a>
</p>

---

## Before and After

![The same Shin Megami Tensei encounter shown twice. Left: the 1992 4:3 Super Famicom presentation in Japanese. Right: Pascal's 16:9 wide-screen English layout with live party cards, moon phase and enemy resistance intel](docs/images/before-after.png)

The same moment of the same battle: on the left the 1992 Super Famicom version, on the right Pascal's widescreen layout with English text and enemy info.

How much of that you want is up to you. The menus of 1992 also work in widescreen (**`Esc` › Display › Screen layout › Classic scene**), and the **[presets](#choose-your-preset)** set up the rest for you. Everything can be changed in the middle of a game, and **`T`** switches between Japanese and English at any moment:

<p align="center">
  <img src="docs/images/presets.gif" alt="The same battle in four looks, one after the other: Original in 4:3, Original in widescreen, Enhanced with the new layout and Experimental with discovered weaknesses and the alignment gauge" width="820">
</p>

---

## Quick Start (Release Setup Packs)

You do **not** need Git, Rust or a manual developer setup to play a release download. Because ROM-derived C code is never distributed, Pascal ships as a self-contained **Setup Pack** that compiles your personal executable locally on first launch.

1. **Download and unpack** the Setup Pack zip for your system from **Releases** into a writable folder:

   | System | Package | Requirements |
   |---|---|---|
   | **Windows (64-bit)** | `pascal-<version>-windows-x64.zip` | Portable build tools included |
   | **Linux (x86_64)** | `pascal-<version>-linux-x64.zip` | `glibc 2.35+` (Ubuntu 22.04+, SteamOS 3.x) and X11/Wayland, OpenGL & ALSA/PulseAudio runtime libraries |
   | **macOS (Apple Silicon)** | `pascal-<version>-macos-arm64.zip` | Xcode Command Line Tools (`xcode-select --install`) |
   | **macOS (Intel)** | `pascal-<version>-macos-x64.zip` | Xcode Command Line Tools (`xcode-select --install`) |
   | **Android** | `pascal-<version>-android.apk` | Android 9+ on `arm64`. Nothing to generate: install it, choose your ROM and play. See **[On Android](docs/GETTING-STARTED.md#on-android)** |

   **Disk space:** the game itself is about **35 MB**. The download also includes the compiler that builds it from your ROM, so allow about **1.3 GB** in all on Windows and Linux.

2. **Start `pascal`** (`pascal.exe` on Windows) and select your clean, unpatched, unheadered **Japanese 1.0 ROM** (`.sfc` or `.smc`, `1,572,864` bytes). If your dump is inside a `.zip` or carries a 512-byte copier header (`1,573,376` bytes), unpack it or run `python3 tools/verify_rom.py` first (on Windows Setup Packs, `toolchain\python\python.exe tools\verify_rom.py`). See [Supported ROM](#supported-rom).
3. **Click `Generate & rebuild…`.** Pascal translates your ROM into C and compiles your native executable into `build/` (once, typically **2–5 minutes**), then opens the launcher again.
4. **Click `PLAY`, pick your preset and play.** On future launches, start `build/pascal` (`build\pascal.exe` on Windows) directly or click the top-level `pascal` again, which hands off to `build/` automatically.

**With [RecompLauncher](https://recomplauncher.com)** you only pick your ROM, which may also be zipped. It builds the game, starts it directly and shows Pascal's main settings on the game's page. See [With RecompLauncher](docs/GETTING-STARTED.md#with-recomplauncher).

> [!TIP]
> **Only want a quick tour? Try the Demo Sandbox.** Click **Demo sandbox** on the first-start preset screen, or anytime under **`Esc`**, to jump straight into an isolated level-20 Neutral save at Tokyo's Shinjuku Terminal, with the Heroine recruited, a full party of demons, `¥50,000`, `6,000 MAG` and both Gotou and Thor still ahead. Your own saves and settings stay completely untouched. See **[Demo Sandbox](docs/GETTING-STARTED.md#try-it-right-away-the-demo-sandbox)**.

---

## Choose Your Preset

![First launch preset selector showing Original, Enhanced, Experimental and Custom cards, a top Language bar and the Demo sandbox button](docs/images/first.png)

On first start, Pascal asks how you want to experience *Shin Megami Tensei*. A preset simply fills in option values. Nothing is locked to a save file:

| Preset | Experience |
|---|---|
| **Original** | **Pure 1992 Super Famicom.** Classic 4:3 picture, original menus, original pacing and 1992's spell behavior, with every extra turned off. |
| **Enhanced** | **Quality of life and UI tweaks.** 16:9 wide screen, faster messages, self-drawing dungeon & Tokyo maps, the Demonic Compendium, fusion result previews, item/spell descriptions, sorted inventory, out-of-battle Quick Healing, returning to the title after saving and fixes for broken spells and other 1992 gameplay bugs. |
| **Experimental** | **Enhanced, plus modern navigation & route visibility.** Adds enemy weaknesses remembered as you test them, the Quest log, point-and-go Auto-walk, faster dungeon steps and Law/Chaos alignment tags on choices. |
| **Custom** | **Tailor your own setup.** Opens the **`Esc`** settings menu right away (starting from *Enhanced* for a new player, or from whatever you have on now) so you can mix and match individual options. |

> [!NOTE]
> **Language, controller layout and accessibility stay independent.** Switching presets never overwrites your **Language / Script**, **Controller button layout** (`A confirms` vs `Super Famicom`), **Menu sounds**, **Readable font**, **High contrast**, **Less flashing**, **Speech** or **HD sprites**. **Damage forecast** and **Negotiation hints** start off in every preset, and difficulty, encounter rates and Magnetite upkeep stay as in 1992 unless you change them under **Challenge** and **Rules**.

---

## What Pascal Adds

### A 16:9 Wide-Screen Layout

Pascal reconstructs the entire interface natively at your window's resolution: your active party stays visible along the bottom with live HP/MP gauges, active-turn highlighting, status ailments and Law/Chaos alignment stripes, while menus, portrait status cards and equipment comparisons open cleanly beside the action.

<table>
  <tr>
    <td width="50%">
      <img src="docs/images/shop.png" alt="Buying armor in a Shinjuku shop with item stats, inventory count and green defense upgrades shown for eligible party members"><br>
      <b>Informative Shops & Gear:</b> See attack power, hit counts, defense, evasion, elemental resistances, how many you carry and who in your party gains before spending Yen or Macca.
    </td>
    <td width="50%">
      <img src="docs/images/status.png" alt="Wide-screen character status sheet showing full-color ROM character portrait, stats, combat figures, resistances and equipped gear"><br>
      <b>Portrait Status & Equipment Sheets:</b> Inspect full character and demon portraits read from your ROM, compare gear side-by-side and flip between Party, Reserves and allies with <code>C</code> / <code>V</code> (<code>L</code> / <code>R</code>).
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/images/city.png" alt="Traveling across the Mode 7 Tokyo overworld with floating entrance labels over visited districts and live party cards on the right"><br>
      <b>Labeled Overworld Tokyo:</b> Entrances you have discovered carry crisp floating labels across Tokyo's Mode 7 map, with optional gold markers for active quests.
    </td>
    <td width="50%">
      <img src="docs/images/demons.png" alt="The Demonic Compendium showing an animated ROM battle sprite, stats, skills, discovered affinities, habitats and fusion recipes"><br>
      <b>5-Page Database & Demonic Compendium:</b> Press <code>B</code> anytime to browse <b>Map · Quests · Log · Compendium · Fusions</b> while the soundtrack plays on, sorting known demons by <b>Race</b>, <b>Name</b> or <b>Level</b>.
    </td>
  </tr>
</table>

### As Much Intel As You Like (`Off` · `Known` · `All`)

Every tactical aid has its own disclosure level so you never get spoilers you didn't ask for.

![Wide-screen battle in Ginza Underground with Enemy Info set to Known: discovered weaknesses and resistances appear while untried elements stay behind a question mark](docs/images/known.png)

With **Enemy info** set to **Known** (*Experimental* default), Pascal remembers what you actually test in battle. It is stored in unused bytes of each SRAM save slot so your `.srm` saves stay compatible with the original game. Strike a demon (or one of the last 18 bosses you hit) with Fire or Electric, and from then on Pascal notes how it takes that element; untried elements stay **`?`**, and any demon you've recruited or fused is known in full.

<p align="center">
  <img src="docs/images/combat-intel.gif" alt="Selecting Zionga with live Damage Forecast in combat, then casting it with the active spell pinned to the top message line and enemy HP bars updating per hit" width="820">
</p>

<table>
  <tr>
    <td width="50%">
      <img src="docs/images/fuse.png" alt="Choosing a second demon in the Cathedral of Shadows with resulting demon previews, full stat cards and alignment shift"><br>
      <b>Cathedral & Stock Fusion Previews:</b> Preview 2-demon, 3-demon and sword fusions inside the Cathedral of Shadows, browse every fusion your current COMP stock can make from the Database and see warnings for combinations that can freeze the game when Bug fixes is off.
    </td>
    <td width="50%">
      <img src="docs/images/talk.png" alt="Negotiating with Yakshini on the wide screen, showing reaction hints and join percentage beside each reply"><br>
      <b>Demon Negotiation Hints:</b> Optionally check whether an enemy demon is eligible to join (or why it's blocked), or reveal reply reactions and recruitment odds. <i>(Off in every preset.)</i>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/images/question.png" alt="A story Yes/No prompt showing Law +5 and Chaos +5 alignment shifts beside each answer"><br>
      <b>Alignment Gauge & Choice Tags:</b> Track your Law–Neutral–Chaos balance and optionally mark story answers or deeds that shift your route, by direction or exact points.
    </td>
    <td width="50%">
      <img src="docs/images/spell.png" alt="Selecting Zionga in battle with a live Damage Forecast showing weakness, expected damage, shock chance and hit rate"><br>
      <b>Live Damage Forecast:</b> Optional combat math preview shows expected damage, multi-hit counts, accuracy, ailment chance and expected knockouts. <i>(Off in every preset.)</i>
    </td>
  </tr>
</table>

### Self-Drawing Maps & Point-and-Go Auto-Walk

Open the floor or Tokyo map (**`N`**), snap between stairs, terminals, healers, shops and quest markers with **`Q` / `E`** and press **`Enter`** (or **`A`** on a controller). Pascal plots a safe shortest route across explored tiles while steering clear of damage floors, pitfalls and warps:

<p align="center">
  <img src="docs/images/walk.gif" alt="Opening the dungeon map, selecting a staircase destination and watching the party automatically navigate hallways and doors to arrive" width="820">
</p>

Auto-walk still plays by *Shin Megami Tensei*'s real rules: random encounters and Magnetite upkeep advance normally. It stops the instant a fight or event starts or you press any button (**`G`** resumes an interrupted walk).

---

## Five Ways to Read It

Pascal always runs the unmodified Japanese 1.0 ROM underneath, rendering translated text over the frame so game logic and timing never drift, and letting you switch scripts **at any moment, even mid-sentence**:

| In the Menu | Origin | What You Need |
|---|---|---|
| **Japanese (original)** | Your stock 1992 Super Famicom ROM | Only your ROM |
| **English: iOS** | Official Atlus English localization (v1.0.0) | Your own unencrypted `.ipa` or `megaten1` binary |
| **English: Aeon Genesis** | 2002 fan translation (v1.00) | The `smte.ips` patch file (or `.zip`) |
| **English: Orden** | Community bug-fix patch for Aeon Genesis (v1.0) | Orden's `.ips` patch file (or `.zip`; unpack `.rar` first) |
| **English: Pascal (AI)** | Bundled in `translations/en/` | **Nothing extra** *(AI-translated from Japanese)* |

To add **iOS**, **Aeon Genesis** or **Orden**, open **Mods › Other English scripts** in the launcher and select the patch or app files you own, then pick your preferred script under **`Esc` › Language › Language** (or press **`T`** to toggle Japanese ↔ English live). See **[Translations & Script Patches](docs/TRANSLATIONS.md)**.

---

## Player Guide

For an in-depth walkthrough of every feature from a player's perspective, dive into any chapter. The guide is also inside every release zip under `docs/` and on the **GitHub Wiki**:

- **[Player Guide Overview & All `pascal.ini` Settings](docs/FEATURES.md)**
- **[1. Getting Started, Demo Sandbox & Presets](docs/GETTING-STARTED.md)**
- **[2. Wide-Screen UI, Maps, Database & Auto-Walk](docs/WIDESCREEN-AND-MAPS.md)**
- **[3. Combat Intel, Demon Negotiation & Fusion](docs/INTEL-AND-FUSION.md)**
- **[4. Translations & Script Patches](docs/TRANSLATIONS.md)**
- **[5. Broken 1992 Spells Fixed, Comfort, 4:3 Overlays & Accessibility](docs/GAMEPLAY-AND-ACCESSIBILITY.md)**
- **[6. Challenge Mode: Difficulty, Nuzlocke & Randomizer](docs/CHALLENGE-MODE.md)**

---

## Everything Else at a Glance

| Category | Highlights |
|---|---|
| **1992 Broken Spells Fixed** | **`Sukukaja`**, **`Sukunda`** and **`Fog Breath`** actually modify accuracy & evasion (instead of moving an unread RAM counter); **`Tarunda`** / **`Rakunda`** and **`Tarukaja`** / **`Rakukaja`** properly counter each other across signed steps; and **`Sabbatmaon`** becomes castable to fill empty party slots from your COMP |
| **Optional bug fixes** | **Rules › Bug fixes** corrects turn order, status effects, wards, revivals, currency limits, alignment and fusion errors. If a story reward cannot fit in your bag, it waits until you make room. |
| **Comfort & Capture** | **1.5x, 2x and 3x speed** to hold or toggle, with music at its normal tempo · **Every key and button** can be changed in the settings · the game's own **menu sounds** in the settings, database and map · **Fast / Fastest** messages & 2× dungeon step speed · Out-of-battle **Quick Healing (`D` / `L3`)** · Auto-sorted items · **`A confirms` / `Super Famicom`** pad order · **Return to title** after saving · **Blue / red battle names** & pinned active attack line · **1-key PNG screenshots (`I`) & 60 fps MP4 video (`O`, via `ffmpeg`)** |
| **[Challenge Mode](docs/CHALLENGE-MODE.md)** | **Easy**, **Hard** & **Merciless** with enemies that choose their moves and a new attack for every boss · **Nuzlocke** runs · **Randomizer** for items and demons, with a seed to share · level cap, battle item limit and summon limit · sliders for **experience**, **money**, **encounters** and **Magnetite** (`0%`–`200%`) |
| **[Achievements](docs/GAMEPLAY-AND-ACCESSIBILITY.md#achievements-esc--achievements)** | **RetroAchievements** in casual mode, with the original rules and any screen layout or translation · **RecompLauncher**'s own achievements when you start Pascal from there · a **Discord** status, if you want one |
| **[Classic UI](docs/WIDESCREEN-AND-MAPS.md#classic-ui-on-a-wide-window)** | The look of 1992 in 4:3, or on a wide window without stretching as **Classic frame** or **Classic scene** (`Display › Screen layout`) · Optional one-line **Status bar (`H`)**, **corner or full-page automap (`M` / `N`)**, **equipment stat previews** and user-supplied **4× HD sprite packs** (`hd/sprites/`, none bundled) |
| **Accessibility** | **Atkinson Hyperlegible** readable font · **High contrast** solid black panels · **Less flashing** · **Screen-reader speech** (`speech-dispatcher` on Linux, `SAPI` on Windows) covering exploration, menus, dialogue, settings and Database navigation |
| **From the Framework** | Save states (`Shift+F1`–`F10` / `F1`–`F10`), visual save-state browser (`F11`), 6-second **rewind** (`F12`), fast-forward (`Tab`), fullscreen (`Alt+Enter`), CRT/upscaling shaders and high-res Mode 7 |

---

## Controls at a Glance

These are the defaults. You can change every key and button in the game under **`Esc` › Controls**, and **Reset to defaults** brings these back.

| Action | Keyboard | Controller |
|---|---|---|
| **Move / Navigate** | Arrow keys | D-Pad / Left Stick |
| **Confirm / Cancel** | `X` / `Z` by default *(`Enter` / `Esc` in Pascal pages)* | **A** (Cross) / **B** (Circle) *(`Super Famicom` layout swaps them)* |
| **Open Camp Menu** *(while walking)* | Confirm key (`X`) | **Y** (Triangle) or confirm button |
| **Status: Party ↔ Reserves & Prev ↔ Next** | **`C`** / **`V`** *(wide screen)* | **L** / **R** shoulder buttons *(wide screen)* |
| **Pascal Settings** | **`Esc`** | **Guide** or **Right Stick Click (R3)** |
| **Database** *(Map · Quests · Log · Compendium · Fusions)* | **`B`** *(`Q` / `E` tabs; `Enter` sorts Compendium)* | **Right Trigger (R2 / ZR)** *(`L` / `R` tabs)* |
| **Large Area Map / Corner Minimap** | **`N`** / **`M`** | **Left Trigger (L2 / ZL)** *(wide screen)* |
| **Quick Heal Party** | **`D`** *(wide screen, out of battle)* | **Left Stick Click (L3)** |
| **Auto-Walk / Resume Walk** | **`Enter`** on Map · **`G`** to resume | **A** on Map |
| **Toggle Japanese / English** | **`T`** | – |
| **Status Bar** | **`H`** *(Original and Classic screens)* | – |
| **Screenshot / Start or Stop MP4 Video** | **`I`** *(or `Print Screen`)* / **`O`** | **Select + L** *(or `Share`)* / **Select + L3** |
| **Save-State Menu / 6s Rewind** | **`F11`** / **`F12`** | **Select + R** / **Select + R3** |
| **Fast-Forward / Fullscreen** | Hold **`Tab`** / **`Alt+Enter`** | – |
| **1.5x, 2x and 3x Speed** *(hold or toggle)* | Your choice under **`Esc` › Controls** | Your choice |

---

## Supported ROM

Pascal supports **only the clean, unpatched Japanese revision 1.0 Super Famicom ROM** of *Shin Megami Tensei* without a copier header. Pre-patched English ROMs are rejected. Use the unmodified Japanese cartridge dump and attach `.ips` patches separately under [Five Ways to Read It](#five-ways-to-read-it).

| Field | Expected Value (Unheadered) |
|---|---|
| **Internal Header Title** | `DIGITAL DEVIL STORY  ` |
| **Size** | `1,572,864` bytes (`1.5 MiB`, LoROM `$20`) |
| **CRC32** | `90de2c78` |
| **MD5** | `9055814b1782cadd538c78ae773826b8` |
| **SHA-1** | `f765341b62ff3e7d119e8185be51c6f0757a86c6` |
| **SHA-256** | `d0b5eac22d9e07c4a7ca10387200408bed0e635684cecc98ad008824e2952a6a` |

Verify your dump (and automatically extract a single-ROM `.zip` or strip a 512-byte `.smc` copier header) with:

```sh
python3 tools/verify_rom.py /path/to/your-dump.sfc
```

`verify_rom.py` leaves your original file untouched and caches the verified unheadered image at `~/.cache/pascal/stock-j10.sfc`.

---

## Project Status

Pascal runs the whole game, from power-on to the credits, and every version goes through a large set of automated tests:

- **All three endings:** Scripted runs, with helpers such as full health, have played the **Neutral**, **Law** and **Chaos** routes to the credits.
- **10,000+ checks against the original code:** Every demon, boss, skill, item, shop, fusion, dungeon event, Tokyo entrance and dialogue branch gives the same result as a reference 65C816 interpreter.
- **Difficulty tuned boss by boss:** Hard and Merciless were balanced with simulated battles, and the simulation was compared with nearly a thousand fights in the game itself.
- **Your reports count:** Pascal is developed on Linux. How it runs on your Windows PC, Mac or Android handheld is especially useful to know, and so is how the new difficulties feel. Please open an [issue](https://github.com/devberry-m/pascal/issues).

More details: **[What Has Been Checked](docs/TECHNICAL.md#what-has-been-checked)** and **[Known Faults and Gaps](docs/FEATURES.md#known-faults-and-gaps)**.

### AI Usage & Transparency

- **Code, tools and guides:** Mostly written with AI tools (**Claude Opus 5.6**, **Gemini Carbon** and **GPT-6.3 Astra**), directed and playtested by **devberry-m**.
- **Bundled English translation (`English: Pascal (AI)`):** Translated by AI (Claude) directly from the 1992 Japanese script, without using existing English translations. Corrections from people who read Japanese are very welcome. If you prefer another script, Pascal can load the official **Atlus iOS**, **Aeon Genesis** and **Orden** ones from your own files.

---

## Build from Source

To compile directly from a Git clone instead of using a pre-packaged Setup Pack, you need:
- **Git**, **CMake 3.20+** and **Ninja** (or Make)
- A **C11 / C++17 compiler** (GCC or Clang on Linux/macOS; **MinGW-w64** rather than MSVC on Windows)
- **Python 3.11+**
- **Rust 1.85+** with `cargo` on `PATH` *(compiles the `snesrecomp` static analyzer)*
- **Linux development headers** for OpenGL, audio and X11/Wayland (SDL3 itself is fetched and built by CMake). On Ubuntu/Debian:
  ```sh
  sudo apt-get install -y ninja-build libgl-dev libegl-dev libx11-dev libxext-dev \
    libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev \
    libxkbcommon-dev libwayland-dev wayland-protocols libasound2-dev libpulse-dev
  ```

Initialize submodules, verify your ROM, generate recompiled C locally and build:

```sh
git submodule update --init --recursive
python3 tools/verify_rom.py /path/to/your-dump.sfc
sh tools/regen.sh --rom ~/.cache/pascal/stock-j10.sfc

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/pascal
```

- **Keep generated C outside the source tree:** pass `--out-dir DIR` to `tools/regen.sh` and `-DPASCAL_GEN_DIR=DIR` to `cmake`. Generated C derives from your ROM and must never be committed.
- **Compile faster while you work on the code:** add `-DSNESRECOMP_BUILD_PROFILE=quick` to `cmake` for `-O1`. The default, `release`, is `-O3`: the wide screen then takes 12 to 20% less processor time, but GCC needs about 60% more work to compile.
- **Package a redistributable Setup Pack:** configure with `-DSNESRECOMP_SETUP_HOST=ON` from a tree with an empty `src/gen` and run `bash scripts/package_release.sh`; see **[Packages](docs/TECHNICAL.md#packages)**.
- **Publish or preview the GitHub Wiki from `docs/`:** run `python3 scripts/sync_wiki.py --out-dir /tmp/pascal-wiki` (or `--push` once the `.wiki.git` remote is enabled on GitHub).

---

## Contributing

- **Improve a line of Pascal's English script:** see **[translations/README.md](translations/README.md)** and **[translations/glossary.md](translations/glossary.md)**, then validate with `python3 tools/check_translation.py`.
- **Work on the runtime, hooks or wide-screen UI:** start with **[docs/TECHNICAL.md](docs/TECHNICAL.md)**.
- **Before committing:** run the unit tests and release privacy/ROM scanner:
  ```sh
  python3 -B -m unittest discover -s tests
  python3 scripts/scan_release.py
  ```

---

## Credits, Acknowledgments & License

Pascal stands on decades of creative work, reverse engineering, fan preservation and open tooling:

### Original Game
- **Atlus** (and **SEGA**) and the original 1992 Super Famicom ***Shin Megami Tensei*** development team, including **Kouji "Cozy" Okada**, **Kazuma Kaneko**, **Ryutaro Ito**, **Tsukasa Masuko** and the entire original staff, for creating an unforgettable RPG whose world, demonology, music and alignment storytelling remain special more than thirty years later, as well as **Atlus's official GBA / iOS localization team**.

### Recompilation Framework & Upstream Emulation Foundations
- **[RetroPortingToolKit/snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp)** and **[mstan/recomp-ui](https://github.com/mstan/recomp-ui)** by **Matthew Stanley (`mstan`)** and the **RetroPortingToolKit** collective, along with **[TechnicallyComputers/retcomm-toolchains](https://github.com/TechnicallyComputers/retcomm-toolchains)** (portable `cmake-clang-v1` first-run build packs) and the shared `recomp-*-core` runtime modules.
- The reverse-engineering and SNES emulation projects that `snesrecomp`'s runtime builds upon: **[snesrev](https://github.com/snesrev)** (`snesrev/zelda3`, `snesrev/smw`), **[LakeSnes](https://github.com/elzo-d/LakeSnes)** by **elzo-d**, **snes9x** and the **ares**-derived coprocessor cores (full third-party notices travel in [`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`](snesrecomp/THIRD_PARTY_ATTRIBUTION.md)).

### Megaten Disassembly, Translations & Community Ports
- **[spannerisms/smt1dasm](https://github.com/spannerisms/smt1dasm)** by **spannerisms**: the *Shin Megami Tensei* (J1.0) disassembly consulted during clean-room analysis of the game's cooperative scheduler, battle formulas, fusion rules and data tables *(no GPL-3.0 code or symbols were copied into this repository)*.
- **[guilhermeheats/KyuuyakuTen](https://github.com/guilhermeheats/KyuuyakuTen)** by **guilhermeheats**: fellow Megaten `snesrecomp` project (*Kyuuyaku Megami Tensei*) referenced while structuring our `snesrecomp` setup, alongside fellow Megaten recompilation projects in the community (*Masakado* and *Dagda*).
- **Aeon Genesis:** **Gideon Zhi** (ROM hacking), **Ian Kelley** (translation) and **Tom** (preliminary translation), whose landmark 2002 v1.00 English fan translation introduced generations of players outside Japan to *Shin Megami Tensei*.
- **Orden:** for the v1.0 community bug-fix and script-refinement patch built over the Aeon Genesis translation.
- *(No text or assets from the official iOS release, Aeon Genesis or Orden are distributed in this repository; Pascal reads them locally from files you supply.)*

### Libraries, Fonts & System Tools
- **[SDL3](https://libsdl.org/)**, **[Dear ImGui](https://github.com/ocornut/imgui)** (Omar Cornut), **[stb](https://github.com/nothings/stb)** (`stb_truetype`, `stb_image`, `stb_image_write` by Sean Barrett) and **[tinyfiledialogs](https://sourceforge.net/projects/tinyfiledialogs/)** (Guillaume Vareille).
- **[Atkinson Hyperlegible](https://www.brailleinstitute.org/freefont/)** by the **Braille Institute of America** (SIL Open Font License 1.1, [`fonts/AtkinsonHyperlegible-OFL.txt`](fonts/AtkinsonHyperlegible-OFL.txt)) for Pascal's low-vision readable font, plus **Lato**, **Noto Sans Symbols 2** and **OpenMoji** in the launcher UI.
- **[Recomp Achievements](https://github.com/elripalda/RecompAchievements)** by **elripalda** ([`libs/recomp-achievements/LICENSE`](libs/recomp-achievements/LICENSE)), with **[rcheevos](https://github.com/RetroAchievements/rcheevos)** and **[cJSON](https://github.com/DaveGamble/cJSON)**. RetroAchievements support powered by [RetroAchievements](https://retroachievements.org).
- **[speech-dispatcher](https://freebsoft.org/speechd)** (Linux), **Microsoft SAPI** (Windows) and **[FFmpeg](https://ffmpeg.org/)** (60 fps MP4 video recording).

### License & Non-Affiliation
- **Pascal source code:** Copyright 2026 **devberry-m**, licensed under the **[PolyForm Noncommercial License 1.0.0](LICENSE)**. Submodules and third-party libraries retain their own licenses.
- **Trademarks & game rights:** None of these licenses covers *Shin Megami Tensei* (1992). All rights to the original game software, characters, story, music and artwork visible in screenshots belong to **Atlus** and their respective rightsholders. Pascal is an independent, strictly non-commercial fan project and is not affiliated with or endorsed by Atlus or SEGA.
