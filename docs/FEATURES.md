# Pascal Player Guide & Feature Reference

**Overview** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)**

---

Welcome to the player manual for **Pascal**, a native static-recompilation PC port of ***Shin Megami Tensei*** (1992, Super Famicom) for Windows, Linux, and macOS. For download links, ROM checksums, and source build instructions, start at the **[main README](../README.md)**.

## Player Guide Chapters

| Chapter | What It Covers |
|---|---|
| **[1. Getting Started & Presets](GETTING-STARTED.md)** | First-launch Setup Pack rebuild, trying the level-20 Shinjuku **Demo Sandbox**, comparing **Original / Enhanced / Experimental / Custom** presets, live **`Esc`** settings, and full **Keyboard & Controller** shortcuts (including save states & rewind) |
| **[2. Wide-Screen UI, Maps & Database](WIDESCREEN-AND-MAPS.md)** | The **16:9 wide-screen layout**, active-turn party cards, portrait **Status & Equipment** sheets (`C`/`V` & `L`/`R`), informative **Shops**, self-drawing **Dungeon & Tokyo Maps**, the 5-tab **Database** (`B`), **Demonic Compendium** sorting, and **Point-and-Go Auto-Walk** |
| **[3. Combat Intel, Negotiation & Fusion](INTEL-AND-FUSION.md)** | Spoiler-free **Enemy Info (`Known`)** stored in SRAM, **Damage Forecast**, **Demon Negotiation (`Talk`)** eligibility & join odds, **Cathedral of Shadows & Stock Fusion Previews** (with 1992 freeze warnings), **Alignment** hints, and the 68-entry **Quests** tracker |
| **[4. Translations & Script Patches](TRANSLATIONS.md)** | Switching Japanese ↔ English mid-sentence with **`T`**, comparing all five script options (**Japanese**, **Pascal AI**, **Official iOS**, **Aeon Genesis**, **Orden**), and attaching `.ips` / `.ipa` files under **Mods** |
| **[5. Broken Spells, Comfort & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** | Repairs for 1992's broken magic (**`Sukukaja`**, **`Sukunda`**, **`Fog Breath`**, **`Sabbatmaon`**, and signed **`Tarunda`/`Rakunda`** countering), encounter & Magnetite sliders, **Quick Healing (`D`)**, **Screenshots (`I`) & 60 fps MP4 Video (`O`)**, 4:3 overlays & **4× HD Sprites**, and **Accessibility** (*Atkinson Hyperlegible*, *High Contrast*, *Less Flashing*, *Speech*) |
| **[Technical Notes](TECHNICAL.md)** | Architecture, 10,000+ interpreter equivalence checks, 65C816 task hooks, SRAM memory layout, and Setup Pack packaging |

---

## Demo Sandbox

Want to explore *Shin Megami Tensei* with every modern feature ready to try before starting a 40-hour campaign? Choose **Demo sandbox** on the first-start preset screen—or anytime under **`Esc`**—to jump into an isolated level-20 Neutral save at Tokyo's Shinjuku Terminal before the flood, with the Heroine recruited, four demons active, four more in your COMP, `¥50,000`, `6,000 MAG`, and both Gotou and Thor still ahead.

Sandbox saves and settings live in `saves/sandbox/` and never overwrite your personal playthrough. See **[Try It Right Away: The Demo Sandbox](GETTING-STARTED.md#try-it-right-away-the-demo-sandbox)** for full details.

---

## Language

Pascal runs your unmodified Japanese 1.0 ROM and renders English dynamically over the frame (`English`, `Script`). Press **`T`** at any time to flip between Japanese and English, or open **Mods › Other English scripts** in the launcher to enable optional external translations alongside the bundled **Pascal (AI)** script:

- **Japanese (original)** — built into your stock J1.0 ROM
- **English: iOS** — from your own unencrypted Atlus iOS v1.0.0 `.ipa` or `megaten1` binary
- **English: Aeon Genesis** — from the v1.00 `.ips` patch (or `.zip`)
- **English: Orden** — from Orden's v1.0 bug-fix `.ips` patch (or `.zip`; unpack `.rar` archives first)
- **English: Pascal (AI)** — bundled out of the box (AI-translated from Japanese; mechanically checked, not yet human-proofread)

See **[Translations & Script Patches](TRANSLATIONS.md)** for setup steps, automatic pagination, localized door signs, and limits.

---

## Known Faults and Gaps

- **Original 1992 bugs preserved when *Broken spells* is set to *Original*:** `Sukukaja`, `Sukunda`, and `Fog Breath` have no effect, `Sabbatmaon` cannot be cast, and `Tarunda`/`Rakunda` fail against buffed targets (fixed in *Enhanced* and *Experimental*; see **[Broken Spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-challenge--broken-spells)**). Certain 3-demon fusions can freeze the 1992 engine; Pascal flags them in red whenever *Fusion results* is enabled.
- **Minor visual edge cases:** As noted in **[Translations](TRANSLATIONS.md#thoughtful-touches--known-limits)**, Japanese tiles appear for a single frame after confirming a character name and at the start of one boss fight; on the classic 4:3 screen, closing a list briefly overlaps party names for ~0.1 seconds; and the main hero's status sheet uses a `PLACEHOLDER` townsman sprite because the 1992 ROM contains no full-body protagonist portrait.
- **Not yet verified end-to-end by humans:**
  - The bundled **Pascal (AI)** English script awaits bilingual human proofreading.
  - A full unassisted human playthrough from power-on to credits without test helpers has not yet been completed (automated scripts have completed all three Neutral, Law, and Chaos endings).
  - Audio and screen-reader **Speech** have not yet been audited end-to-end by ear, and macOS has no speech backend yet.
  - **Windows** builds have been tested under Wine on Linux, and **macOS** packages await testing on native Apple hardware.
  - Physical gamepad testing so far used an 8BitDo controller on Linux.
- **AI usage &amp; credits:** Most of Pascal's code was written with AI tools (**Claude Opus 5.6**, **Gemini Carbon** and **GPT-6.3 Astra**), directed and playtested by **devberry-m**, and the bundled `Pascal (AI)` script is an AI translation from the 1992 Japanese ROM. For full acknowledgments—including **Atlus**, **RetroPortingToolKit/snesrecomp**, **mstan/recomp-ui**, **snesrev**, **LakeSnes**, **spannerisms/smt1dasm**, **guilhermeheats/KyuuyakuTen**, **Aeon Genesis**, **Orden**, **Braille Institute**, and all open-source libraries—see **[Credits, Acknowledgments & License](../README.md#credits-acknowledgments--license)**.

See **[What Has Been Checked](TECHNICAL.md#what-has-been-checked)** for the complete verification matrix.

---

## All Settings (`pascal.ini` Reference)

Pascal stores all options in `pascal.ini` beside the executable (`Key = number`). Edit the file only while the game is closed; out-of-range numbers clamp automatically to the nearest valid setting, and deleting `pascal.ini` re-opens the first-start preset selector.

In the **Presets** column below, `0 / 1 / 1` lists the values applied by **Original / Enhanced / Experimental** (a single number means all three presets share that value; blank means presets leave your personal choice untouched).

| Name | Values | Presets | Screen | In the settings |
|---|---|---|---|---|
| `Ruleset` | 0 Original, 1 Enhanced, 2 Experimental |  |  | Presets |
| `OwnRules` | 1 after choosing Custom |  |  | Presets |
| `Remaster` | 0 Original, 1 Wide | 0 / 1 / 1 | both | Display › Screen |
| `HdSprites` | 0, 1 |  | original | Display › HD sprites |
| `MessageSpeed` | 0 Original, 1 Fast, 2 Fastest | 0 / 1 / 1 | both | Comfort › Message speed |
| `FastSteps` | 0, 1 | 0 / 0 / 1 | both | Comfort › Faster steps |
| `QuickHeal` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Quick healing |
| `SortItems` | 0, 1 | 0 / 1 / 1 | both | Comfort › Sort items |
| `AreaMap` | 0 to 2 | 0 / 2 / 2 | both | Comfort › Area map |
| `Hud` | 0, 1 | 0 | original | Comfort › Status strip |
| `Compendium` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Demonic Compendium |
| `DemonOrder` | 0 race, 1 name, 2 level |  |  | On the Compendium page |
| `Descriptions` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Descriptions |
| `StatPreview` | 0, 1 | 0 | original | Comfort › Equipment preview |
| `KeyHints` | 0, 1 | 0 / 1 / 1 | wide | Comfort › Key hints |
| `TitleAfterSave` | 0 Original, 1 Title screen | 0 / 1 / 1 | both | Comfort › After saving |
| `PadLayout` | 0 A confirms, 1 Super Famicom |  | both | Comfort › Controller |
| `EnemyInfo` | 0 Off, 1 Known, 2 All | 0 / 1 / 1 | wide | Intel › Enemy info |
| `DamageForecast` | 0 Off, 1 Known, 2 All | 0 | wide | Intel › Damage forecast |
| `FusionResults` | 0 Off, 1 On, 2 Full details | 0 / 1 / 1 | wide | Intel › Fusion results |
| `TalkHints` | 0 to 3 | 0 | wide | Intel › Talk |
| `AlignmentHints` | 0 to 3 | 0 / 0 / 2 | wide | Intel › Alignment |
| `Journal` | 0, 1 | 0 / 0 / 1 | wide | Intel › Quests |
| `AutoWalk` | 0, 1 | 0 / 0 / 1 | wide | Intel › Auto-walk |
| `EncounterRate` | 0 to 200 | 100 | both | Challenge › Encounter rate |
| `MagnetiteUse` | 0 to 100 | 100 | both | Challenge › Magnetite use |
| `SpellFixes` | 0 Original, 1 Fixed | 0 / 1 / 1 | both | Challenge › Broken spells |
| `LessFlashing` | 0, 1 |  | both | Accessibility › Less flashing |
| `ReadableFont` | 0, 1 |  | both | Accessibility › Readable font |
| `Speech` | 0, 1 |  | both | Accessibility › Speech |
| `HighContrast` | 0, 1 |  | both | Accessibility › High contrast |
| `English` | 0, 1 |  | both | Language › Language |
| `Script` | 0 First there is, 1 iOS, 2 Aeon Genesis, 3 Orden, 4 Pascal |  | both | Language › Language |

*(Legacy keys from earlier builds—`BattleHelp`, `FusionHelp`, `TalkHelp`, `Minimap`, and `FullMap`—are migrated automatically when read.)*
