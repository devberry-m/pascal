# Wide-Screen UI, Maps & Database

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **Wide-Screen & Maps** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **[Challenge Mode](CHALLENGE-MODE.md)**

---

## The 16:9 Wide-Screen Layout

`Display › Screen layout` (`Remaster`)

<table>
  <tr>
    <td width="50%">
      <img src="images/dungeon.png" alt="Exploring Ginza Underground in the 16:9 wide-screen layout: location and moon panel top-left, minimap top-right, full corridor view and party cards along the bottom"><br>
      <b>First-Person Exploration:</b> Full-window corridors with live location/moon HUD, corner minimap and party status cards.
    </td>
    <td width="50%">
      <img src="images/fight-new.png" alt="Wide-screen combat in Ginza Underground with enemy resistance card on the left, command buttons on the right and live party gauges below"><br>
      <b>Wide-Screen Combat:</b> Command menus and enemy intel sit cleanly beside the battle view instead of covering the encounter.
    </td>
  </tr>
</table>

In the original 1992 Super Famicom layout, first-person 3D corridors occupy a small central window, party stats hide behind menus or pop-up tables, and opening any command list covers the scene. Turning **Display › Screen layout** to **Widescreen** rebuilds the entire presentation natively at your window's resolution while running the exact same 1992 game simulation underneath:

- **Full-window dungeon &amp; battle view:** First-person corridors, demon encounters and Mode 7 Tokyo overworld scenes expand cleanly across the screen, with menus and description cards sitting beside the action rather than burying it.
- **Live party cards along the bottom:** Every active party member displays their level, race, live HP and MP bars, Law/Chaos alignment stripe (blue for Law, white/gray for Neutral, red for Chaos) and active status ailments in real time.
- **Clearer combat flow:** During battle command selection, the card of the party member currently taking orders highlights in gold. Once a round begins, the active turn's attack, spell or item announcement stays pinned on the top line of the message box while hits, dodges, criticals, ailments and knockouts step cleanly underneath, with **party names tinted blue** and **enemy names tinted red** even when the same demon species fights on both sides.
- **Location, Moon &amp; Magnetite HUD:** The top-left panel tracks your current building or district, floor, compass direction, Moon Phase and optional alignment gauge + active quest. Along the bottom-right, your Yen/Macca and Magnetite (MAG) sit beside your current per-step MAG drain, which turns into a red remaining-steps warning whenever you drop below 500 steps of Magnetite.
- **Instant menus:** Classic window-unrolling delays are bypassed cleanly so command lists, magic pages and status rosters snap open without sluggish line-by-line pauses.
- **Second screen (`SecondScreen`, off by default):** Turn on **Display › Second screen** to open a second window for the map, enemy info, menus, lists and answers, so nothing covers the scene. It works with the mouse: click a menu button or an answer to choose it, a list row once to read about it and again to take it, or a place on the map to walk there (with Auto-walk on). Closing the window turns the setting off. On an Android handheld with two screens it uses the lower one, by touch, and is on from the start (see **[On Android](GETTING-STARTED.md#on-android)**).

> [!NOTE]
> **Where the classic 4:3 frame stays:** Title screens, full-screen story cutscenes and ending credits preserve their original 4:3 framing so their hand-timed artwork transitions stay intact. If you resize your window narrower than 1:1 (portrait), Pascal falls back to the 4:3 screen automatically.

---

## Classic UI on a Wide Window

`Display › Screen layout` (`Remaster`): **Classic frame** or **Classic scene**

<table>
  <tr>
    <td width="50%">
      <img src="images/classic-frame.png" alt="A battle on the Classic frame screen: the 1992 frame made wider, with the moon and floor in a box on the left, the scene in the middle, the command buttons in a box on the right and the party table across the whole width"><br>
      <b>Classic frame:</b> The frame of 1992, made wider. Moon, floor and buttons have their own boxes beside the scene, and the party table goes across the whole width.
    </td>
    <td width="50%">
      <img src="images/classic-scene.png" alt="The same battle on the Classic scene screen: the scene is as wide as the window, with the 1992 windows and buttons over it and the party table below"><br>
      <b>Classic scene:</b> The scene is as wide as the window. The windows, buttons and text of 1992 lie over it, with the party table below.
    </td>
  </tr>
</table>

Both keep the look of 1992 and fill a wide window without stretching anything. They work in English and in Japanese, and you can switch between all four screens while you play.

- **They play like the Original screen.** Menus open and close as they did in 1992. The **status bar**, **HD sprites**, **equipment preview**, corner minimap (`M`) and large area map (`N`) work here too. What belongs to Widescreen, such as the Database, enemy info, quick healing and the second screen, does not.
- **Some pages stay 4:3 in the middle:** status, equipment, save files, the fusion lists, the title and the endings, and the city map on Classic frame. On the pages with a frame, its color goes on to the edges of the window.
- **Windows can cover something,** as in 1992: part of the party table on Classic frame, and part of the scene or the table on Classic scene.
- **Narrow windows:** on a window that is hardly wider than 4:3, Classic frame shows the 4:3 picture. Portrait windows always do.

---

## Portrait Status, Equipment & Informative Shops

<table>
  <tr>
    <td width="50%">
      <img src="images/status.png" alt="Wide-screen character status sheet showing ROM sprite portrait, abilities, battle figures, alignment gauge, resistances and equipped gear"><br>
      <b>Portrait Status Sheets:</b> Inspect abilities, combat figures, EXP to next level, alignment, elemental resistances and gear on a unified character card with ROM sprite portraits.
    </td>
    <td width="50%">
      <img src="images/equip.png" alt="Wide-screen equipment screen comparing new armor against current gear with green and red stat deltas"><br>
      <b>Side-by-Side Equipment Comparison:</b> Preview exact stat gains and trade-offs alongside what is currently worn in that slot before equipping.
    </td>
  </tr>
</table>

- **Fast roster cycling (`C` / `V` or `L` / `R`):** In the camp **Status** menu, active party members and COMP reserves sit on clean tabs switched with **`C` / `V`** or your controller's **shoulder buttons (`L` / `R`)**. Once inside someone's status sheet, the same buttons step straight to the previous or next ally, with their names shown in the top bar, and backing out returns to the roster in half a second with your cursor right where you left off.
  - *(Note: Because the 1992 ROM never includes a full-body sprite of the main protagonist in any cutscene or battle, his portrait slot currently uses a townsman stand-in marked `PLACEHOLDER`, while the Heroine, Law Hero, Chaos Hero and all 255 demons display their authentic ROM sprites, including their mid-story outfit changes.)*

<img src="images/shop.png" alt="Wide-screen shop showing armor stats, defense and evasion changes for eligible party members and current inventory count" width="840">

- **No more blind shopping (`Comfort › Descriptions`, `Descriptions`):** In 1992, shops listed only item names and prices. You couldn't even tell who could wear a piece of armor or whether it was weaker than what you already had until after paying. With **Descriptions** on, highlighting any weapon, gun, bullet, armor piece or consumable shows its attack power, hit count, defense, evasion, stat bonuses, elemental resistances, **how many you already carry** and **who in your party can equip it with live green/red stat deltas**.

---

## Self-Drawing Dungeon & Overworld Tokyo Maps

<table>
  <tr>
    <td width="50%">
      <img src="images/map.png" alt="Full-page dungeon floor map showing explored corridors, doors, stairs, terminal icon, unexplored gray dots and a planned Auto-walk route"><br>
      <b>Dungeon Floor Maps:</b> Draws walls, doors, stairs, terminals, healers, shops and traps as you explore, with subtle gray dots marking openings you haven't stepped through yet.
    </td>
    <td width="50%">
      <img src="images/citymap.png" alt="Full-page Tokyo overworld map naming discovered districts and highlighting the active quest destination"><br>
      <b>Tokyo Overworld Map:</b> Tracks streets and bridges across Tokyo, labeling entrances you've discovered and marking active quest destinations in gold.
    </td>
  </tr>
</table>

Controlled by **Comfort › Area map** (`AreaMap`: `Off` · `Full map` · `Full map and minimap`):

- **Press `N`** (or **Left Trigger `L2` / `ZL`** on the wide screen) to open the full map, and press **`M`** at any time while walking to show or hide the live corner minimap.
- **Browse every floor you've visited:** On the wide screen, the panel on the left lets you inspect other floors of your current dungeon, the Tokyo overworld and previously explored buildings without casting a mapper spell.
- **Honest fog of war:** Only squares you have actually visited are drawn. Hidden passages and one-way doors stay secret until you pass through them once, and dream sequences, where the original game disables automap memory, keep maps off just as in 1992.

<img src="images/city.png" alt="Walking across the Mode 7 Tokyo overworld with floating entrance labels over visited locations and party status on the right" width="840">

- **Labeled Tokyo Overworld:** While traveling across Tokyo's Mode 7 map on the wide screen, entrances you have previously stepped into carry crisp floating name tags directly over the terrain (with gold highlights when **Quests** points there).

---

## The 5-Page Database (`B` / Right Trigger)

Press **`B`** (or **Right Trigger `R2` / `ZR`**) anywhere during wide-screen gameplay to pause the action, while the Super Famicom soundtrack keeps playing smoothly, and open the **Database**. Flip tabs with **`Q` / `E`** or **`L` / `R`**:

1. **Map:** Your interactive dungeon and Tokyo atlas (when *Area map* is enabled).
2. **Quests:** Story and side-quest tracker showing completed, current and optional objectives (when *Quest log* is enabled; see **[Combat Intel & Fusion](INTEL-AND-FUSION.md#quests)**).
3. **Log:** A scrollable 240-line history of recent dialogue, demon negotiations and battle messages from your current play session, so you never miss a fast-scrolled clue.
4. **Compendium:** The **Demonic Compendium** (when *Demonic Compendium* is enabled).
5. **Fusions:** Live **COMP Stock Fusion Planner** showing every demon your current roster can create (when *Fusion results* and English text are enabled; see **[Combat Intel & Fusion](INTEL-AND-FUSION.md#fusion-previews--stock-planner)**).

### Demonic Compendium

`Comfort › Demonic Compendium` (`Compendium`, sort order `DemonOrder`)

<img src="images/demons.png" alt="The Demonic Compendium showing an animated demon battle sprite, base stats, alignment bar, skills with full descriptions, discovered resistances, habitats and reverse fusion recipes" width="840">

Every demon you have recruited, fused or logged in the game's Devil Analyzer gets a full reference entry:

- **Authentic animated ROM battle art:** Drawn directly from your ROM at consistent scale so Pixies stand small beside towering Deities and Tyrants, complete with their subtle idle battle animations (held still automatically if *Less flashing* is enabled).
- **Complete stats, skills &amp; fusion recipes:** View base stats, Law/Neutral/Chaos alignment, full skill descriptions (marking enemy-exclusive moves like *Call Ally* or *Flee*), habitats where the demon appears and valid 2-demon fusion combinations that produce it.
- **Spoiler-respecting resistances:** Elemental affinities follow your **Enemy info** setting, showing what you've actually discovered in *Known* mode, or every affinity when *Enemy info* is set to *All*.
- **Instant sorting (`Enter` / Confirm):** Press **`Enter`** (or **A** on a controller) on the Compendium tab to cycle sorting between **Race**, **Name** and **Level**; Pascal keeps your selected demon highlighted and remembers your preferred sort order across sessions.
- *(Note: Just like an encyclopedia rather than Nocturne's paid summoning book, the 1992 Compendium is for reference only: you cannot buy demons back out of it, and unique story bosses are excluded.)*

---

## Point-and-Go Auto-Walk

<p align="center">
  <img src="images/walk.gif" alt="Opening the dungeon map, jumping to the staircase landmark and watching the party automatically navigate hallways and doors to arrive" width="800">
</p>

Dungeon backtracking across multi-floor towers and tunnels is effortless when **Intel › Auto-walk** (`AutoWalk`) is enabled (on by default in *Experimental*, or one toggle away in *Enhanced*):

1. Press **`N`** (or **Left Trigger**) to open the map, then press **`Enter`** (or **A**) to place the destination pointer.
2. Move square-by-square with the D-Pad/arrows, or press **`Q` / `E`** (**`L` / `R`**) to snap straight between stairs, terminals, healers, shops and quest markers. The bottom bar tells you what is there and the exact step count.
3. Press **`Enter`** (**A**) again and your party walks the shortest safe route automatically.

**Fair, safe pathfinding:**
- Auto-walk only routes through squares you have already explored (stepping onto an unknown tile is always left to you) and steers clear of damage floors, pitfalls, spinners and unintended warps/stairs along the way.
- It walks using real game inputs, so random encounters, moon phases and Magnetite upkeep proceed normally.
- Any random battle, NPC conversation or button press stops Auto-walk immediately. After a fight, simply press **`G`** (or reopen the map on a controller) to continue toward your destination.
