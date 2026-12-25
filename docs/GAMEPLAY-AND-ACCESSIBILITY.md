# Broken Spells, Comfort & Accessibility

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **Gameplay & Accessibility**

---

## Fixing 1992's Broken Spells (`Challenge › Broken spells`)

`SpellFixes` · **Original** *(Original preset)* · **Fixed** *(Enhanced & Experimental default)*

In the original 1992 Super Famicom cartridge, **eight battle spells suffer from unfinished code or unsigned-integer math bugs**—including iconic *Shin Megami Tensei* staples that players assume are helping them when they actually do nothing at all.

Turning **Broken spells** to **Fixed** repairs all eight for both your party and enemy casters (while **Original** preserves 1992's exact bugs for purist runs):

### 1. Four Spells That Did Nothing (or Couldn't Be Cast)

| Spell | What Happened in 1992 | What Happens with `Fixed` |
|---|---|---|
| **Sukukaja** | Incremented a RAM counter that the combat hit/dodge routine never read—**0% effect** | Raises your party's **accuracy and evasion** by 1 step per cast (up to `+4`) |
| **Sukunda** | Decremented the enemy's unread counter—**0% effect** | Lowers enemy **accuracy and evasion** by 1 step per cast (down to `-4`) |
| **Fog Breath** | Same unread counter—**0% effect** | Lowers enemy **accuracy and evasion** (down to `-2`) |
| **Sabbatmaon** | Demon skill lists stopped one ID short of it, and its effect table entry printed *"failed"* | Castable by demons who know it (*Ganesha* and *Leonard*) for **20 MP**: summons eligible demons from your COMP one after another until your active party is full (no Macca cost; spends 0 MP if nobody can be called) |

- **How much accuracy steps matter:** Accuracy buffs and debuffs range from `-4` to `+4` across weapons, guns, spells, and skills alike. An attack with a normal 7% miss rate misses ~12% of the time at `-1`, ~28% at `-4`, and ~63% when one side is at `-4` and the other at `+4` (while `+4` on an unbuffed target guarantees a hit).

### 2. Four Buffs & Debuffs That Couldn't Counter Each Other

In 1992, the game checked buff limits using **unsigned** comparisons instead of signed ones:

| Spells | The 1992 Unsigned-Math Bug | What Happens with `Fixed` |
|---|---|---|
| **Tarunda &amp; Rakunda** | **Always failed** once an enemy had cast *Tarukaja* or *Rakukaja* even once (`+1` or higher) | Properly strips steps of *Tarukaja* / *Rakukaja* and lowers attack or defense down to `-4` |
| **Tarukaja &amp; Rakukaja** | **Always failed** once your party had been debuffed to `-2` or lower | Properly climbs back out of negative debuffs all the way up to `+8` (attack) and `+4` (defense) |

*(Note: When **Comfort › Descriptions** is on, spell descriptions dynamically tell the truth—warning you when a spell does nothing in **Original** mode and showing its real effect once **Fixed** is active.)*

---

## Optional Challenge Tuning

Both sliders live under **`Esc` › Challenge**, work on both 4:3 and 16:9 screens, and default to **`100%` (authentic 1992)** in every preset:

- **Encounter rate (`EncounterRate`, `0%` to `200%`):** Adjust random dungeon and overworld battle frequency in `25%` steps from the menu (or set any exact percentage in `pascal.ini`). **`0%`** disables random encounters completely while keeping all scripted story and boss fights intact.
- **Magnetite use (`MagnetiteUse`, `0%` to `100%`):** Scale how much Magnetite (MAG) summoned demons consume with each step, down to **`0%`** for free demon walking.

---

## Comfort & Quality-of-Life Options

Found under **`Esc` › Comfort**:

- **Message speed (`MessageSpeed` — `Original` · `Fast` · `Fastest`):**
  - *Fast* displays text without typewriter lag, opens menus snappily, and trims dead air between battle lines.
  - *Fastest* advances combat outcome lines as rapidly as possible.
  - Story cutscenes always keep their original pacing so music cues and visual fades never desync.
- **Faster steps (`FastSteps` — `Off` · `On`):** Doubles forward walking and 90-degree turning speed inside first-person dungeons without altering overworld Tokyo movement.
- **Quick healing (`QuickHeal`, hotkey `D` or `Left Stick Click L3`, wide screen):** While standing or walking outside combat, one press cures curable ailments first and then heals wounded party members using your party's **most MP-efficient healing spells**. It never wastes items, never revives `DEAD`/`DYING` allies, and explains clearly if nobody has MP or wounds are too minor to justify a spell.
- **Sort items (`SortItems` — `Off` · `On`):** Automatically keeps your inventory neatly grouped in the game's canonical equipment and consumable order.
- **Controller button layout (`PadLayout` — `A confirms` · `Super Famicom`):**
  - *A confirms* (default): Bottom face button (**A / Cross**) confirms, right face button (**B / Circle**) cancels, and top face button (**Y / Triangle**) opens the camp menu while walking.
  - *Super Famicom*: Classic Japanese layout where right (**B / Circle**) confirms and bottom (**A / Cross**) cancels.
- **After saving (`TitleAfterSave` — `Original` · `Title screen`):** When a terminal asks *"Continue the game?"* after saving and you answer **No**, the 1992 cartridge prints *"Please turn off the power"* and halts forever. **Title screen** returns cleanly to the title screen instead.
- **Key hints (`KeyHints`, wide screen):** Shows subtle shortcut prompts along the bottom-left while exploring dungeons, automatically switching between keyboard keys and controller icons when a gamepad is active.

---

## Built-In Screenshots (`I`) & 60 fps Video Capture (`O`)

Available everywhere—even inside the **`Esc`** settings menu—with no toggle required:

- **Screenshots (`I`, `Print Screen`, `Select + L`, or controller `Share`):** Saves a clean, full-resolution PNG (including wide-screen UI panels, without capture toast popups) straight to `captures/` beside the executable.
- **60 fps MP4 Video (`O` or `Select + L3` to start and stop):** Records smooth 60 fps H.264/MP4 video with synchronized game audio to `captures/` (720p–1080p matching your window aspect ratio). Closing the window cleanly finalizes any recording in progress.
  - *Requirement:* Video muxing uses [`ffmpeg`](https://ffmpeg.org) installed on your system `PATH` (Pascal lets you know on screen if `ffmpeg` isn't installed). If a slower machine drops behind real time, video frames drop gracefully so gameplay never stutters.

---

## Classic 4:3 Overlays & Custom 4× HD Sprites

Prefer the nostalgic 1992 4:3 viewport? Pascal includes optional additions built specifically for the classic screen:

<table>
  <tr>
    <td width="50%">
      <img src="images/old-strip.png" alt="The classic 4:3 viewport enhanced with a one-line bottom status strip and corner minimap"><br>
      <b>4:3 Status Strip (`H`) &amp; Corner Minimap (`M`)</b> — Coordinates, compass facing, Moon Phase, Yen/Macca, MAG, and alignment on a single unobtrusive bottom bar (`Hud`).
    </td>
    <td width="50%">
      <img src="images/old-map.png" alt="The full-page dungeon automap overlaid cleanly onto the classic 4:3 screen"><br>
      <b>4:3 Full Automap (`N`) &amp; Gear Previews</b> — Press `N` for a full-screen dungeon map overlay, and turn on <b>Equipment preview</b> (`StatPreview`) for stat deltas inside classic equip lists.
    </td>
  </tr>
</table>

- **Custom 4× HD Sprite Packs (`Display › HD sprites`, `HdSprites`, classic 4:3 screen only):**
  - Drop community or self-drawn 4× resolution PNG tiles into `hd/sprites/` beside the executable (named by original tile+palette hash). None are bundled.
  - To dump original sprite tiles with their expected filenames as you play, launch Pascal with `PASCAL_DUMP_SPRITES=/path/to/dump-folder` set in your environment. *(Semi-transparent or mid-fade sprites keep their original pixels so SNES color-math effects render cleanly.)*

---

## Accessibility

<img src="images/fight-contrast.png" alt="Wide-screen combat with High Contrast solid black panels and the larger Atkinson Hyperlegible font enabled" width="840">

All four accessibility options live under **`Esc` › Accessibility**, work on both 4:3 and 16:9 screens, and are never reset when you change presets:

- **Readable font (`ReadableFont`):** Replaces pixel UI lettering across Pascal's wide screen, maps, menus, and English dialogue overlays with **Atkinson Hyperlegible** (designed by the Braille Institute for low-vision readers), sized cleanly for distinct letterforms. *(Original Japanese kana/kanji and bitmap graphics inside the ROM's own artwork are unchanged.)*
- **High contrast (`HighContrast`):** Renders all wide-screen cards, menus, and 4:3 overlays on pitch-black backgrounds with crisp white borders and high-luminance text.
- **Less flashing (`LessFlashing`):** Clamps rapid full-screen and viewport brightness spikes from spell animations, damage flashes, menus, and Tokyo overworld effects, and pauses idle sprite animations in the Compendium. *(Note: While tested across 60+ spells and synthetic strobe tests, it is a comfort aid and **not** a medical guarantee for photosensitive epilepsy.)*
- **Screen-reader speech (`Speech`):** Narrates the game aloud in English—even if on-screen text is left in Japanese—using **`speech-dispatcher`** on Linux and **Windows SAPI** on Windows:
  - Speaks menus, lists, dialogue, battle messages, shop prices, fusion verdicts, save slots, status pages, `Esc` settings, **Database tabs, selected rows, and map cursor targets**, plus **first-person spatial navigation cues** as you walk (compass facing, open passages vs. walls/doors, stairs, elevators, exits, and coordinates).
  - *Current limits:* Does not verbally describe the visual geometry of the drawn map, floating city labels while walking Tokyo, or full demon stat/recipe sheets on the Compendium right-hand card; macOS does not have a speech backend yet; and speech output has been verified via text logs (`PASCAL_LOG_SPEECH=1`) rather than full human playthroughs by ear.
