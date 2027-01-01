# Pascal Player Guide & Feature Reference

**Overview** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **[Challenge Mode](CHALLENGE-MODE.md)**

---

Welcome to the player manual for **Pascal**, a native static-recompilation PC port of ***Shin Megami Tensei*** (1992, Super Famicom) for Windows, Linux, macOS and Android. For download links, ROM checksums and source build instructions, start at the **[main README](../README.md)**.

## Player Guide Chapters

| Chapter | What It Covers |
|---|---|
| **[1. Getting Started & Presets](GETTING-STARTED.md)** | First-launch Setup Pack rebuild, trying the level-20 Shinjuku **Demo Sandbox**, comparing **Original / Enhanced / Experimental / Custom** presets, live **`Esc`** settings and full **Keyboard & Controller** shortcuts (including save states & rewind) |
| **[2. Wide-Screen UI, Maps & Database](WIDESCREEN-AND-MAPS.md)** | The **16:9 wide-screen layout**, active-turn party cards, portrait **Status & Equipment** sheets (`C`/`V` & `L`/`R`), informative **Shops**, self-drawing **Dungeon & Tokyo Maps**, the 5-tab **Database** (`B`), **Demonic Compendium** sorting and **Point-and-Go Auto-Walk** |
| **[3. Combat Intel, Negotiation & Fusion](INTEL-AND-FUSION.md)** | Spoiler-free **Enemy Info (`Known`)** stored in SRAM, **Damage Forecast**, **Demon Negotiation (`Talk`)** eligibility & join odds, **Cathedral of Shadows & Stock Fusion Previews** (with 1992 freeze warnings), **Alignment** hints and the 68-entry **Quest log** |
| **[4. Translations & Script Patches](TRANSLATIONS.md)** | Switching Japanese ↔ English mid-sentence with **`T`**, comparing all five script options (**Japanese**, **Pascal AI**, **Official iOS**, **Aeon Genesis**, **Orden**) and attaching `.ips` / `.ipa` files under **Mods** |
| **[5. Broken Spells, Comfort & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** | Repairs for 1992's broken magic (**`Sukukaja`**, **`Sukunda`**, **`Fog Breath`**, **`Sabbatmaon`** and signed **`Tarunda`/`Rakunda`** countering), **Achievements**, **Quick Healing (`D`)**, **Screenshots (`I`) & 60 fps MP4 Video (`O`)**, 4:3 overlays & **4× HD Sprites** and **Accessibility** (*Atkinson Hyperlegible*, *High Contrast*, *Less Flashing*, *Speech*) |
| **[6. Challenge Mode](CHALLENGE-MODE.md)** | **Easy**, **Hard** and **Merciless** difficulties with smarter enemies and new boss attacks, **Nuzlocke** runs, a **Randomizer** for items and demons, a level cap and other rules, and sliders for damage, experience, money, encounters and Magnetite |
| **[Technical Notes](TECHNICAL.md)** | Architecture, 10,000+ interpreter equivalence checks, 65C816 task hooks, SRAM memory layout and Setup Pack packaging |

---

## Demo Sandbox

Want to explore *Shin Megami Tensei* with every modern feature ready to try before starting a 40-hour campaign? Choose **Demo sandbox** on the first-start preset screen, or anytime under **`Esc`**, to jump into an isolated level-20 Neutral save at Tokyo's Shinjuku Terminal, with the Heroine recruited, four demons active, four more in your COMP, `¥50,000`, `6,000 MAG` and both Gotou and Thor still ahead.

Sandbox saves and settings live in `saves/sandbox/` and never overwrite your personal playthrough. See **[Try It Right Away: The Demo Sandbox](GETTING-STARTED.md#try-it-right-away-the-demo-sandbox)** for full details.

---

## Language

Pascal runs your unmodified Japanese 1.0 ROM and renders English dynamically over the frame (`English`, `Script`). Press **`T`** at any time to flip between Japanese and English, or open **Mods › Other English scripts** in the launcher to enable optional external translations alongside the bundled **Pascal (AI)** script:

- **Japanese (original):** built into your stock J1.0 ROM
- **English: iOS:** from your own unencrypted Atlus iOS v1.0.0 `.ipa` or `megaten1` binary
- **English: Aeon Genesis:** from the v1.00 `.ips` patch (or `.zip`)
- **English: Orden:** from Orden's v1.0 bug-fix `.ips` patch (or `.zip`; unpack `.rar` archives first)
- **English: Pascal (AI):** bundled out of the box (AI-translated from Japanese)

See **[Translations & Script Patches](TRANSLATIONS.md)** for setup steps, automatic pagination, localized door signs and limits.

---

## Known Faults and Gaps

- **Original 1992 bugs preserved when *Spell fixes* is off:** `Sukukaja`, `Sukunda` and `Fog Breath` have no effect, `Sabbatmaon` cannot be cast and `Tarunda`/`Rakunda` fail against buffed targets (fixed in *Enhanced* and *Experimental*; see **[Broken Spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-rules--spell-fixes)**). With *Bug fixes* off, certain three-demon fusions can freeze the game. *Fusion results* warns you in red. Turn *Bug fixes* on to correct these fusions.
- **Minor visual edge cases:** As noted in **[Translations](TRANSLATIONS.md#thoughtful-touches--known-limits)**, Japanese tiles appear for a single frame after confirming a character name and at the start of one boss fight; on the classic 4:3 screen, closing a list briefly overlaps party names for ~0.1 seconds; and the main hero's status sheet uses a `PLACEHOLDER` townsman sprite because the 1992 ROM contains no full-body protagonist portrait.
- **Blocked save file:** If another program keeps `save.srm` open for as long as you play, Pascal cannot write your new save when you close the game. Your old save and its backup stay as they were.
- **Reports welcome:** These parts have had automated tests, but little or no playing by people so far:
  - The bundled **Pascal (AI)** English script has not been proofread by someone who reads both languages.
  - The story from power-on to the credits has been played by scripts with test helpers, not yet by a person in one go.
  - The same goes for whole games on **Hard** or **Merciless**. Both were balanced with simulated battles.
  - Audio and screen-reader **Speech** have only been heard in parts. macOS has no speech yet.
  - **Windows** builds have been tested under Wine on Linux. **macOS** packages have not been tried on a Mac yet.
  - **Android** was played on one tablet, on an **AYN Thor Pro** with both screens and in the emulator.
  - Of physical controllers, an 8BitDo was tested.
  - **RetroAchievements** and the **Discord status** have been used with real accounts on Linux. On Windows (under Wine) both were only tested with a stand-in, and so were RetroAchievements on Android (in the emulator) and **RecompLauncher**'s achievements.
- **AI usage &amp; credits:** Most of Pascal's code was written with AI tools (**Claude Opus 5.6**, **Gemini Carbon** and **GPT-6.3 Astra**), directed and playtested by **devberry-m**, and the bundled `Pascal (AI)` script is an AI translation from the 1992 Japanese ROM. For full acknowledgments, including **Atlus**, **RetroPortingToolKit/snesrecomp**, **mstan/recomp-ui**, **snesrev**, **LakeSnes**, **spannerisms/smt1dasm**, **guilhermeheats/KyuuyakuTen**, **Aeon Genesis**, **Orden**, **Braille Institute** and all open-source libraries, see **[Credits, Acknowledgments & License](../README.md#credits-acknowledgments--license)**.

See **[What Has Been Checked](TECHNICAL.md#what-has-been-checked)** for the complete verification matrix.

---

## All Settings (`pascal.ini` Reference)

Pascal stores all options in `pascal.ini` beside the executable (`Key = number`). Edit the file only while the game is closed; out-of-range numbers clamp automatically to the nearest valid setting, and deleting `pascal.ini` re-opens the first-start preset selector.

In the **Presets** column below, `0 / 1 / 1` lists the values applied by **Original / Enhanced / Experimental** (a single number means all three presets share that value; blank means presets leave your personal choice untouched).

The **Screen** column says where a setting works: `wide` is only Widescreen, `original` is the Original screen and both Classic ones, and `both` is all of them.

| Name | Values | Presets | Screen | In the settings |
|---|---|---|---|---|
| `Ruleset` | 0 Original, 1 Enhanced, 2 Experimental |  |  | Presets |
| `OwnRules` | 1 after choosing Custom |  |  | Presets |
| `Remaster` | 0 Original 4:3, 1 Widescreen, 2 Classic frame, 3 Classic scene | 0 / 1 / 1 | both | Display › Screen layout |
| `SecondScreen` | 0, 1 |  | wide | Display › Second screen |
| `HdSprites` | 0, 1 |  | original | Display › HD sprites |
| `MessageSpeed` | 0 Original, 1 Fast, 2 Fastest | 0 / 1 / 1 | both | Comfort › Message speed |
| `FastSteps` | 0, 1 | 0 / 0 / 1 | both | Comfort › Faster walking |
| `QuickHeal` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Quick healing |
| `SortItems` | 0, 1 | 0 / 1 / 1 | both | Comfort › Auto-sort items |
| `AreaMap` | 0 to 2 | 0 / 2 / 2 | both | Comfort › Area map |
| `Hud` | 0, 1 | 0 | original | Comfort › Status bar |
| `Compendium` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Demonic Compendium |
| `DemonOrder` | 0 race, 1 name, 2 level |  |  | On the Compendium page |
| `Descriptions` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Descriptions |
| `StatPreview` | 0, 1 | 0 | original | Comfort › Equipment preview |
| `KeyHints` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Key hints |
| `MenuSounds` | 0, 1 |  | both | Comfort › Menu sounds |
| `TitleAfterSave` | 0 Original, 1 Title screen | 0 / 1 / 1 | both | Comfort › After saving |
| `EnemyInfo` | 0 Off, 1 Known, 2 All | 0 / 0 / 1 | wide | Intel › Enemy info |
| `DamageForecast` | 0 Off, 1 Known, 2 All | 0 | wide | Intel › Damage forecast |
| `FusionResults` | 0 Off, 1 On, 2 Full details | 0 / 1 / 1 | wide | Intel › Fusion results |
| `TalkHints` | 0 to 3 | 0 | wide | Intel › Negotiation hints |
| `AlignmentHints` | 0 to 3 | 0 / 0 / 2 | wide | Intel › Alignment hints |
| `Journal` | 0, 1 | 0 / 0 / 1 | wide | Intel › Quest log |
| `AutoWalk` | 0, 1 | 0 / 0 / 1 | wide | Intel › Auto-walk |
| `Difficulty` | 0 Easy, 1 Normal, 2 Hard, 3 Merciless |  | both | Challenge › Difficulty |
| `Nuzlocke` | 0, 1 (for the next new game) |  | both | Challenge › Nuzlocke run |
| `RandomItems` | 0 Off, 1 Chests and drops, 2 Chests, drops and shops |  | both | Challenge › Random items |
| `RandomDemons` | 0, 1 |  | both | Challenge › Random demons |
| `Seed` | 0 to 65535 |  | both | Only here |
| `LevelCap` | 0, 1 |  | both | Challenge › Level cap |
| `BattleItems` | 0 No limit, 1 Five, 2 Three, 3 One, 4 None |  | both | Challenge › Battle item limit |
| `PartyDemons` | 0 Original, 1 Two, 2 One, 3 None |  | both | Challenge › Summon limit |
| `DamageTaken` | 0 to 200 | 100 | both | Rules › Damage taken |
| `DamageDealt` | 0 to 200 | 100 | both | Rules › Damage dealt |
| `Experience` | 0 to 200 | 100 | both | Rules › Experience |
| `Money` | 0 to 200 | 100 | both | Rules › Money |
| `EncounterRate` | 0 to 200 | 100 | both | Rules › Encounter rate |
| `MagnetiteUse` | 0 to 200 | 100 | both | Rules › Magnetite use |
| `SpellFixes` | 0, 1 | 0 / 1 / 1 | both | Rules › Spell fixes |
| `BugFixes` | 0, 1 | 0 / 1 / 1 | both | Rules › Bug fixes |
| `DiscordStatus` | 0, 1 |  | both | Achievements › Discord status |
| `PadLayout` | 0 A confirms, 1 Super Famicom |  | both | Controls › Controller layout |
| `LessFlashing` | 0, 1 |  | both | Accessibility › Less flashing |
| `ReadableFont` | 0, 1 |  | both | Accessibility › Readable font |
| `Speech` | 0, 1 |  | both | Accessibility › Speech |
| `HighContrast` | 0, 1 |  | both | Accessibility › High contrast |
| `English` | 0, 1 |  | both | Language › Language |
| `Script` | 0 First there is, 1 iOS, 2 Aeon Genesis, 3 Orden, 4 Pascal |  | both | Language › Language |

Keys and buttons are easiest to change under **`Esc` › Controls**. `pascal.ini` lists only those that differ from the default, as a name with `Key` or `Button`, such as `SpeedToggleKey = 43` (0 is none). The game's own keys are in `keybinds.ini`. The game's own buttons and the framework's keys are in `config.ini`.

*(Legacy keys from earlier builds (`BattleHelp`, `FusionHelp`, `TalkHelp`, `Minimap` and `FullMap`) are migrated automatically when read.)*
