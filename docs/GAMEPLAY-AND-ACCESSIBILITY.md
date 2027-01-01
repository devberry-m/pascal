# Broken Spells, Comfort & Accessibility

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **Gameplay & Accessibility** · **[Challenge Mode](CHALLENGE-MODE.md)**

---

## Fixing 1992's Broken Spells (`Rules › Spell fixes`)

`SpellFixes` · **Off** *(Original preset)* · **On** *(Enhanced & Experimental default)*

In the original 1992 Super Famicom cartridge, **eight battle spells suffer from unfinished code or unsigned-integer math bugs**, including iconic *Shin Megami Tensei* staples that players assume are helping them when they actually do nothing at all.

Turning **Spell fixes** on repairs all eight for both your party and enemy casters (while **Original** preserves 1992's exact bugs for purist runs):

### 1. Four Spells That Did Nothing (or Couldn't Be Cast)

| Spell | What Happened in 1992 | What Happens with `Fixed` |
|---|---|---|
| **Sukukaja** | Incremented a RAM counter that the combat hit/dodge routine never read: **0% effect** | Raises your party's **accuracy and evasion** by 1 step per cast (up to `+4`) |
| **Sukunda** | Decremented the enemy's unread counter: **0% effect** | Lowers enemy **accuracy and evasion** by 1 step per cast (down to `-4`) |
| **Fog Breath** | Same unread counter: **0% effect** | Lowers enemy **accuracy and evasion** (down to `-2`) |
| **Sabbatmaon** | Demon skill lists stopped one ID short of it, and its effect table entry printed *"failed"* | Castable by demons who know it (*Ganesha* and *Leonard*) for **20 MP**: summons eligible demons from your COMP one after another until your active party is full (no Macca cost; spends 0 MP if nobody can be called) |

- **How much accuracy steps matter:** Accuracy buffs and debuffs range from `-4` to `+4` across weapons, guns, spells and skills alike. An attack with a normal 7% miss rate misses ~12% of the time at `-1`, ~28% at `-4` and ~63% when one side is at `-4` and the other at `+4` (while `+4` on an unbuffed target guarantees a hit).

### 2. Four Buffs & Debuffs That Couldn't Counter Each Other

In 1992, the game checked buff limits using **unsigned** comparisons instead of signed ones:

| Spells | The 1992 Unsigned-Math Bug | What Happens with `Fixed` |
|---|---|---|
| **Tarunda &amp; Rakunda** | **Always failed** once an enemy had cast *Tarukaja* or *Rakukaja* even once (`+1` or higher) | Properly strips steps of *Tarukaja* / *Rakukaja* and lowers attack or defense down to `-4` |
| **Tarukaja &amp; Rakukaja** | **Always failed** once your party had been debuffed to `-2` or lower | Properly climbs back out of negative debuffs all the way up to `+8` (attack) and `+4` (defense) |

*(Note: When **Comfort › Descriptions** is on, spell descriptions dynamically tell the truth, warning you when a spell does nothing while **Spell fixes** is off and showing its real effect once it is on.)*

---

## Bug fixes (`Rules › Bug fixes`)

**Enhanced** and **Experimental** start with `BugFixes` on. **Original** keeps the Japanese 1.0 behavior. You can change this separately from **Spell fixes**.

- **Battles** use the actual moon phase for initiative. Each hit rolls its own additional effect. Walls recognize fire and ice from items and ignore ordinary gunfire. Guarding against a status spell costs no HP. Strong attacks and large experience awards no longer wrap around. Smart attackers prefer lower HP within each status group.
- **Enemies** can use a third special move and act through a curse. **AUTO** clears stale item and COMP commands when allies are incapacitated.
- **Wards and healing** check all eligible protections. Revivals, Gold Pills and incense affect the intended party member. Energy Drain respects base stats. A failed attempt to remove cursed gear with a full bag refunds the fee.
- **Field and shops** correct Estoma checks, empty equipment lists, simultaneous confirm and cancel and enemy groups left behind by Indulgence. Money and magnetite have separate caps. Excess prewar yen no longer becomes Macca.
- **Story items** wait for a free slot if your bag is full when you earn the ID Card, Fake ID Card, Tortoise Bell, Octopus Flute or Belial’s Jar. When you return to walking, the game combines two stacks if they fit together. Otherwise, free a slot and close the menu. The game remembers pending items when you save. Keep **Bug fixes** on for delivery.
- **Alignment and companions** respect the route lock and alignment limits. A returning Heroine keeps her level if she outranks the hero. The Chaos Hero’s fusion uses the intended tie-breaker.
- **Cathedral of Shadows** fixes rank wraparound, race selection for Vile Gods and Elements, and invalid Messian and Gaian draws. Battle forecasts and fusion previews follow the current setting.

Turning `BugFixes` on affects future events. It cannot recover an item lost before the fix was enabled.

## Difficulty, Challenges & Sliders

Four difficulties, Nuzlocke runs, a randomizer, a level cap and more live under **`Esc` › Challenge**, and sliders for damage, experience, money, encounters and Magnetite under **`Esc` › Rules**. They have a page of their own: **[Challenge Mode](CHALLENGE-MODE.md)**.

---

## Comfort & Quality-of-Life Options

Found under **`Esc` › Comfort**:

- **Message speed (`MessageSpeed`: `Original` · `Fast` · `Fastest`):**
  - *Fast* displays text without typewriter lag, opens menus snappily and trims dead air between battle lines.
  - *Fastest* advances combat outcome lines as rapidly as possible. It also leaves out the half second that the original waits after most "..." in the story.
  - All other timing in story scenes stays as it was, so music cues and visual fades never desync.
- **Faster walking (`FastSteps`: `Off` · `On`):** Doubles forward walking and 90-degree turning speed inside first-person dungeons without altering overworld Tokyo movement.
- **Quick healing (`QuickHeal`, hotkey `D` or `Left Stick Click L3`, wide screen):** While standing or walking outside combat, one press cures curable ailments first and then heals wounded party members using your party's **most MP-efficient healing spells**. It never wastes items, never revives `DEAD`/`DYING` allies and explains clearly if nobody has MP or wounds are too minor to justify a spell.
- **Auto-sort items (`SortItems`: `Off` · `On`):** Automatically keeps your inventory neatly grouped in the game's canonical equipment and consumable order.
- **After saving (`TitleAfterSave`: `Original` · `Title screen`):** When a terminal asks *"Continue the game?"* after saving and you answer **No**, the 1992 cartridge prints *"Please turn off the power"* and halts forever. **Title screen** returns cleanly to the title screen instead.
- **Key hints (`KeyHints`, wide screen):** Shows subtle shortcut prompts along the bottom-left while exploring dungeons, automatically switching between keyboard keys and controller icons when a gamepad is active. On the naming screen it shows which button leads to A to Z.
- **Menu sounds (`MenuSounds`):** The settings, the database and the map use the game's own sounds for moving, confirming and cancelling. They follow the volume, and the game's music continues where it stopped when you close the settings. Turn them off under **Comfort › Menu sounds**.

### Controls

Found under **`Esc` › Controls**:

- **Keys and buttons:** Every key and controller button can be changed, including those for save states, rewind and the window. **Reset to defaults** restores them all. See **[changing keys and buttons](GETTING-STARTED.md#changing-keys-and-buttons)**.
- **1.5x, 2x and 3x speed:** Runs the whole game faster while you hold a key or button, or until you press it again. Useful for long walks or fights you have seen before. The picture stays at 60 frames per second, and music and sounds keep their normal tempo and pitch. The framework's fast-forward (`Tab`) is different: it runs as fast as your computer can and mutes the sound.
- **Controller button layout (`PadLayout`: `A confirms` · `Super Famicom`):**
  - *A confirms* (default): Bottom face button (**A / Cross**) confirms, right face button (**B / Circle**) cancels and top face button (**Y / Triangle**) opens the camp menu while walking.
  - *Super Famicom*: Classic Japanese layout where right (**B / Circle**) confirms and bottom (**A / Cross**) cancels.

---

## Built-In Screenshots (`I`) & 60 fps Video Capture (`O`)

Available everywhere, even inside the **`Esc`** settings menu, with no toggle required:

- **Screenshots (`I`, `Print Screen`, `Select + L` or controller `Share`):** Saves a clean, full-resolution PNG (including wide-screen UI panels, without capture toast popups) straight to `captures/` beside the executable.
- **60 fps MP4 Video (`O` or `Select + L3` to start and stop):** Records smooth 60 fps H.264/MP4 video with synchronized game audio to `captures/` (720p–1080p matching your window aspect ratio). Closing the window cleanly finalizes any recording in progress.
  - *Requirement:* Video muxing uses [`ffmpeg`](https://ffmpeg.org) installed on your system `PATH` (Pascal lets you know on screen if `ffmpeg` isn't installed). If a slower machine drops behind real time, video frames drop gracefully so gameplay never stutters.

---

## Classic 4:3 Overlays & Custom 4× HD Sprites

Prefer the nostalgic 1992 4:3 viewport? Pascal includes optional additions built specifically for the classic screen. They also work on the two **[Classic screens for wide windows](WIDESCREEN-AND-MAPS.md#classic-ui-on-a-wide-window)**:

<table>
  <tr>
    <td width="50%">
      <img src="images/old-strip.png" alt="The classic 4:3 viewport enhanced with a one-line status bar at the bottom and corner minimap"><br>
      <b>Status Bar (`H`) &amp; Corner Minimap (`M`):</b> Coordinates, compass facing, Moon Phase, Yen/Macca, MAG and alignment on a single unobtrusive bottom bar (`Hud`).
    </td>
    <td width="50%">
      <img src="images/old-map.png" alt="The full-page dungeon automap overlaid cleanly onto the classic 4:3 screen"><br>
      <b>4:3 Full Automap (`N`) &amp; Gear Previews:</b> Press `N` for a full-screen dungeon map overlay, and turn on <b>Equipment preview</b> (`StatPreview`) for stat deltas inside classic equip lists.
    </td>
  </tr>
</table>

- **Custom 4× HD Sprite Packs (`Display › HD sprites`, `HdSprites`, not in Widescreen):**
  - Drop community or self-drawn 4× resolution PNG tiles into `hd/sprites/` beside the executable (named by original tile+palette hash). None are bundled.
  - To dump original sprite tiles with their expected filenames as you play, launch Pascal with `PASCAL_DUMP_SPRITES=/path/to/dump-folder` set in your environment. *(Semi-transparent or mid-fade sprites keep their original pixels so SNES color-math effects render cleanly.)*

---

## Accessibility

All four accessibility options live under **`Esc` › Accessibility**, work on both 4:3 and 16:9 screens, and are never reset when you change presets:

- **Readable font (`ReadableFont`):** Replaces pixel UI lettering across Pascal's wide screen, maps, menus and English dialogue overlays with **Atkinson Hyperlegible** (designed by the Braille Institute for low-vision readers), sized cleanly for distinct letterforms. *(Original Japanese kana/kanji and bitmap graphics inside the ROM's own artwork are unchanged.)*
- **High contrast (`HighContrast`):** Renders all wide-screen cards, menus and 4:3 overlays on pitch-black backgrounds with crisp white borders and high-luminance text.
- **Less flashing (`LessFlashing`):** Clamps rapid full-screen and viewport brightness spikes from spell animations, damage flashes, menus and Tokyo overworld effects, and pauses idle sprite animations in the Compendium. *(Note: While tested across 60+ spells and synthetic strobe tests, it is a comfort aid and **not** a medical guarantee for photosensitive epilepsy.)*
- **Screen-reader speech (`Speech`):** Narrates the game aloud in English, even if on-screen text is left in Japanese, using **`speech-dispatcher`** on Linux and **Windows SAPI** on Windows:
  - Speaks menus, lists, dialogue, battle messages, shop prices, fusion verdicts, save slots, status pages, `Esc` settings, **Database tabs, selected rows and map cursor targets**, plus **first-person spatial navigation cues** as you walk (compass facing, open passages vs. walls/doors, stairs, elevators, exits and coordinates).
  - *Current limits:* Does not verbally describe the visual geometry of the drawn map, floating city labels while walking Tokyo or full demon stat/recipe sheets on the Compendium right-hand card; macOS does not have a speech backend yet; and speech output has been verified via text logs (`PASCAL_LOG_SPEECH=1`) rather than full human playthroughs by ear.
