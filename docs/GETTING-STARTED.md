# Getting Started & Presets

**[Overview](FEATURES.md)** · **Getting Started** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **[Challenge Mode](CHALLENGE-MODE.md)**

---

**Pascal** runs the 1992 Super Famicom release of ***Shin Megami Tensei*** natively on Windows, Linux, macOS and [Android](#on-android). Because neither the repository nor any release download includes copyrighted game data or ROM-derived C code, your first launch uses a self-contained **Setup Pack** to translate your own Japanese 1.0 ROM into a native executable on your computer.

## First-Launch Setup Pack Flow

1. **Download and extract** the Setup Pack zip for your platform (`windows-x64` or `linux-x64`) into a normal writable folder.
   - **Linux:** Requires `glibc 2.35+` (Ubuntu 22.04+, SteamOS 3.x) plus standard X11/Wayland, OpenGL and ALSA/PulseAudio libraries. Unpack it on a normal Linux drive: the package contains links, which cards and sticks formatted as exFAT or FAT cannot hold.
   - **macOS:** The current release has no Mac package. You can [build Pascal from source](../README.md#build-from-source) instead. Apple's compiler comes with the Xcode Command Line Tools (`xcode-select --install`).
   - **Windows:** Everything needed to compile is bundled inside the zip. Unpack it to a folder with only plain English letters in its path, such as `C:\Pascal`. The build tools cannot read Japanese or accented letters there. Your ROM can be in any folder.
   - **Disk space:** The game itself is about 35 MB. The download also includes the compiler that builds it from your ROM, so allow about **1.3 GB** in all.
2. **Launch `pascal`** (`pascal.exe` on Windows) and select your clean, unpatched **Japanese revision 1.0 ROM** (`.sfc` or `.smc`, `1,572,864` bytes, unheadered).
   - If your cartridge dump is stored inside a `.zip` or carries an old 512-byte `.smc` copier header (`1,573,376` bytes), unpack it or run `python3 tools/verify_rom.py /path/to/your-dump` first (on Windows without Python installed, run `toolchain\python\python.exe tools\verify_rom.py C:\path\to\your-dump`). It leaves your original file untouched and writes a clean unheadered copy to `~/.cache/pascal/stock-j10.sfc`.
   - *(Optional)* If you also want to play with the official iOS script, the Aeon Genesis fan translation or Orden's bug-fix patch, open **Mods › Other English scripts** in the launcher and point it at the patch or app files you own (see **[Translations & Script Patches](TRANSLATIONS.md)**).
3. **Click `Generate & rebuild…`.** Pascal analyzes your ROM, emits C sources locally, compiles your playable executable into `build/` (taking roughly **2–5 minutes** once) and opens the launcher again. Click **PLAY**.
   - **If the build fails on Windows**, the window stays open and shows the error. The whole log is in `build\snesrecomp_rebuild.log`. Please attach it when you report the problem.
4. **Future launches** start immediately: either run `build/pascal` (`build\pascal.exe` on Windows) directly, or launch the top-level `pascal` again and it will hand off to `build/` automatically.

### Updating to a New Version

1. Close Pascal and unpack the new zip.
2. Copy everything inside the new folder into your old Pascal folder and replace the files there.
3. Start `pascal` (`pascal.exe` on Windows) at the top of the folder, not the one in `build/`, and click **Generate & rebuild** once more.

Your saves and settings are in `build/` and stay as they are. If you prefer a fresh folder, set up the new version there and copy `saves`, `pascal.ini`, `config.ini` and `keybinds.ini` from the old `build/` to the new one. If you imported another translation, copy `mods` as well.

---

## With RecompLauncher

[RecompLauncher](https://recomplauncher.com) can do the setup for you. Pick your ROM as `.sfc`, `.smc` or a `.zip` with
it, and it builds the game and starts it directly from then on. After an update it builds the game again by itself, from
a copy of the ROM that it keeps beside the game.

- **Settings:** the most important ones are on the game's page. All of them are in the game under **`Esc`**. Pascal still asks
  for a preset on the first start; what you set in RecompLauncher before that stays.
- **Pascal's own launcher** has the button setup, mods and other English scripts. To open it first, choose
  **Start With › Pascal's launcher**.
- **Saves and settings** are in the game's folder under `recompdata/build/`, with the saves in `saves/`. To bring those of
  an earlier Pascal folder along, copy `saves`, `pascal.ini`, `config.ini` and `keybinds.ini` from its `build/` to this one.
- **On Windows**, the library folder needs a path with only plain English letters, as for the package itself.

---

## On Android

> [!NOTE]
> **The Android app is new.** Please tell us how it runs on your device in an [issue](https://github.com/devberry-m/pascal/issues). Install `pascal-<version>-android.apk` from **Releases**. Later versions update it and keep your saves and settings. You can also [build the app yourself](TECHNICAL.md#android).

The app needs **Android 9 or later**. It holds no game data either, but there is nothing to generate: choose your Japanese 1.0 ROM once with **Browse For ROM** and press **PLAY**. If Android shows an empty list of recent files, open the menu in its upper left corner and go to **Downloads** or wherever your ROM is.

- **With a controller:** it plays as on a computer, built-in or connected. The controller you used last is the one that counts.
- **Without one:** buttons appear on the screen, with **Heal**, **Map**, **Database** and **Settings** at the top. Settings, pages and menus of the wide screen can also be tapped directly. The buttons go away when you use a controller and come back when you touch the picture.
- **On a tablet,** hold it sideways with **Auto-rotate** switched on. Large screens let you turn the game upright, where it only fills a strip at the top.
- **Android's Back** opens and closes Pascal's settings, as **`Esc`** does.
- **Two screens, as on the AYN Thor:** with the wide screen, the lower one shows the map while you explore, and menus, lists, answers and enemy info when they matter. All of it can be tapped. This comes on by itself on such handhelds; **Display › Second screen** turns it off, or on for other second screens such as a monitor. If the controller stops responding, touch the upper screen once: Android sends its buttons to the screen used last. A player has tried it on an AYN Thor Pro. If something looks wrong on yours, please tell us in [Issue #1](https://github.com/devberry-m/pascal/issues/1).
- **Your saves** are in `Android/data/io.github.devberry_m.pascal/files/saves`, which a computer can reach over USB on most devices. **Import** in the launcher takes a `.srm` from another device. Android asks whether to keep the app's data when you uninstall it; copy your saves first to be safe.

---

## Try It Right Away: The Demo Sandbox

<img src="images/first.png" alt="First launch preset selector showing Original, Enhanced, Experimental and Custom cards, a top Language selector and the Demo sandbox button" width="840">

*Shin Megami Tensei* opens with a slow, atmospheric buildup across early-90s Kichijoji before the full party, demon fusion and Tokyo's larger conflicts open up. If you want to test Pascal's wide-screen interface, Compendium, maps or script options right away, or check your controller and display setup without touching your own campaign, click **Demo sandbox** on the first-start screen (or anytime under **`Esc`**).

- **Where you start:** Tokyo's Shinjuku Terminal. The Heroine has just joined, your alignment is **Neutral**, and **both Gotou and Ambassador Thorman (Thor) are still ahead** so you can explore Shinjuku Mall, visit shops and the Cathedral of Shadows or push into the story split yourself.
- **Ready-to-play party:** Level 20 humans and level 8 to 19 demons with four allies summoned, four more waiting in your COMP stock, `¥50,000` and `6,000 MAG`.
- **Completely isolated:** Sandbox saves and save states live in `saves/sandbox/`, and any settings tweaks you test inside the sandbox revert to your personal configuration the moment you choose **Leave sandbox** under **`Esc`** (while **Start over** resets sandbox slot 1 back to the fresh Shinjuku save).

---

## Choosing a Preset

Presets are convenient starting profiles. Nothing is permanently tied to a save file, and you can switch presets or flip individual toggles mid-battle or mid-dungeon whenever you want.

| Preset | Who It's For | What It Turns On |
|---|---|---|
| **Original** | Purists looking for an authentic 1992 Super Famicom run | Classic 4:3 aspect ratio, original menus, original text &amp; step speed, original spell bugs intact and all UI/map/intel additions turned off |
| **Enhanced** | Players who want quality-of-life and interface improvements | **16:9 wide screen**, fast messages, self-drawing dungeon &amp; Tokyo maps, Demonic Compendium, fusion result previews, item/spell descriptions, sorted inventory, out-of-battle Quick Healing, returning to the title screen after saving &amp; quitting and fixes for 1992's broken buff/summon spells and gameplay bugs |
| **Experimental** | Players who also want modern navigation &amp; route transparency | Everything in **Enhanced**, plus **Enemy info (`Known`)**, the **Quest log**, point-and-go **Auto-walk**, faster dungeon movement and **Law / Chaos** alignment indicators on story choices |
| **Custom** | Anyone mixing and matching their own setup | Starts from *Enhanced* for a brand-new player (or from your current settings) and opens the **`Esc`** settings menu immediately |

### Side-by-Side Preset Breakdown

| Feature | Original | Enhanced | Experimental |
|---|---|---|---|
| **Screen layout** | Original 4:3 | Widescreen | Widescreen |
| **Message speed** | Original | Fast | Fast |
| **Faster walking** | Off | Off | **On** |
| **Area map** | Off | Full map and minimap | Full map and minimap |
| **Demonic Compendium, descriptions &amp; key hints** | Off | **On** | **On** |
| **Quick healing (`D` / `L3`) &amp; sorted items** | Off | **On** | **On** |
| **After saving ("Continue? → No")** | "Turn power off" halt | **Return to title screen** | **Return to title screen** |
| **Enemy info** | Off | Off | **Known** *(remembered as you test attacks)* |
| **Fusion results** | Off | **On** *(resistances hidden until demon is known)* | **On** |
| **Alignment choice markers** | Off | Off | **Gauge and answers** *(Law / Chaos tags)* |
| **Quest log &amp; Auto-walk** | Off | Off | **On** |
| **Broken 1992 spells (`Sukukaja`, `Sabbatmaon`, etc.)** | Off (original bugs) | **On** | **On** |
| **1992 gameplay bug fixes (`BugFixes`)** | Off (original behavior) | **On** | **On** |
| **Damage forecast &amp; Negotiation hints** | Off | Off | Off |
| **Damage, experience, money, encounter rate &amp; Magnetite upkeep** | 100% (1992) | 100% (1992) | 100% (1992) |

> [!NOTE]
> **What presets never overwrite:** Your **Language / Script**, **Controller button layout** (`A confirms` vs `Super Famicom`), **HD sprites**, **Menu sounds**, everything under **[Challenge](CHALLENGE-MODE.md)** and all four **Accessibility** options (*Less flashing*, *Readable font*, *Speech*, *High contrast*) are independent. Switching between *Original*, *Enhanced* and *Experimental* leaves them untouched.

---

## Changing Settings Live (`Esc`)

<img src="images/settings.png" alt="Pascal's in-game settings overlay open on the Intel tab, with a live preview of the dungeon beside the options" width="840">

Press **`Esc`** on the keyboard, or the **Guide** button or **Right Stick Click (`R3`)** on a controller, to open Pascal's settings at any moment.

- **Nine organized tabs** (*Display · Comfort · Intel · Challenge · Rules · Achievements · Controls · Accessibility · Language*): switch tabs with **`Q` / `E`**, **shoulder buttons (`L` / `R`)** or the **mouse**.
- **Live game preview:** A live miniature view of your current scene updates immediately as you flip options so you can see layout, font, contrast and HUD changes before closing the menu.
- **Clear explanations:** If an option doesn't apply in your current view (for example, wide-screen panels while you're on the Original screen or one of the Classic ones, or the options of those screens while you're on the wide one), it grays out and tells you why. Any setting you've customized away from your base preset carries a subtle marker.
- **Restart game:** Press twice within three seconds to warm-reset back to the title screen without closing the window (unsaved progress since your last terminal save is discarded, just like resetting the console).

---

## Controls & Shortcuts

You can change every key and button below while you play: see **[Changing Keys and Buttons](#changing-keys-and-buttons)**. The tables list the defaults. SNES buttons map to **Arrow keys**, **`X`** (Confirm / A), **`Z`** (Cancel / B), **`S`** (X), **`A`** (Y), **`C`** (L), **`V`** (R), **`Enter`** (Start) and **`Right Shift`** (Select).

### Pascal Controls

| Action | Keyboard | Controller | Availability |
|---|---|---|---|
| **Open Pascal Settings** | **`Esc`** | **Guide** or **Right Stick Click (`R3`)** | Everywhere |
| **Confirm / Cancel** | **`X`** / **`Z`** *(`Enter` / `Esc` in Pascal pages)* | **A / Cross** confirm, **B / Circle** cancel *(swappable under `Controls › Controller layout`)* | Everywhere |
| **Open Game Camp Menu** | **`X`** *(while walking)* | **Y / Triangle** *(or confirm button while walking)* | Exploration |
| **Toggle Japanese / English** | **`T`** | – | Everywhere, even mid-dialogue |
| **Open 5-Page Database** | **`B`** | **Right Trigger (`R2` / `ZR`)** | Wide screen |
| **Open Large Area Map** | **`N`** | **Left Trigger (`L2` / `ZL`)** *(wide screen)* | Both screens *(when Area map is on)* |
| **Toggle Corner Minimap** | **`M`** | – | Both screens |
| **Switch Database Tabs / Next Map Landmark** | **`Q`** / **`E`** | **L** / **R** shoulder buttons | Database &amp; Map |
| **Sort Compendium (`Race` · `Name` · `Level`)** | **`Enter`** | Confirm button (**A**) | Compendium tab |
| **Start / Resume Auto-Walk** | **`Enter`** on Map · **`G`** to resume | **A** on Map | Wide screen *(when Auto-walk is on)* |
| **Quick Heal Party** | **`D`** | **Left Stick Click (`L3`)** | Wide screen, out of battle |
| **Status: Party ↔ Reserves / Prev ↔ Next Member** | **`C`** / **`V`** | **L** / **R** shoulder buttons | Wide-screen Status |
| **Toggle Status Bar** | **`H`** | – | Original and Classic screens |
| **Hold for 1.5x, 2x or 3x Speed** | Your choice | Your choice | While playing |
| **Toggle 1.5x, 2x or 3x Speed** | Your choice | Your choice | While playing |
| **Save PNG Screenshot** | **`I`** *(or `Print Screen`)* | **Select + L** *(or controller `Share` button)* | Everywhere (`captures/`) |
| **Start / Stop 60 fps MP4 Video** | **`O`** | **Select + L3** *(left stick click)* | Everywhere (`captures/`, requires `ffmpeg`) |

### Changing Keys and Buttons

<img src="images/controls.png" alt="The Controls tab in the settings, listing every action with its key and its controller button" width="840">

Open **`Esc` › Controls**. Every action has one key and one controller button, from the game's own buttons to save states.

1. Choose the action, then **Keyboard** or **Controller** with **Left** and **Right**.
2. Press **`Enter`** (or the confirm button) and then the key or button you want. You can also click it with the mouse.

- **Combinations:** hold **`Ctrl`**, **`Alt`** or **`Shift`** and press a key, or hold **Select** and press a button, such as **Select + R2**. The game's own buttons take single keys and buttons only.
- **Already in use:** the two actions swap, and the settings tell you what changed.
- **Removing:** press **`Delete`**, or the game's X button on a controller (**Y / Triangle** by default).
- **Starting over:** **Reset to defaults** at the top restores all keys, all buttons and the controller layout. It asks first.
- **Always available:** **Settings** always keeps a key and a button. The arrow keys, **`Enter`** and **`Esc`** always work in menus, and the **Guide** button always opens the settings.

Changed keys and buttons have a gold mark. Hints on the screen show your own choice. Presets never change your controls.

### Your Save File

Your Terminal saves are written to `saves/save.srm` when you close the game. The file from before stays
next to it as `save.srm.bak` and only changes when there is something new to save.

If the save cannot be read when the game starts, Pascal tells you and goes on with the backup.
Nothing is written until you save again, and then the file that could not be read is kept as
`save.srm.unread`. If there is no save but a backup, Pascal tells you that too and leaves the backup alone.

To go back to the backup, close the game, move `save.srm` somewhere else and rename `save.srm.bak` to
`save.srm`.

### Playing Faster

Give **1.5x**, **2x** or **3x** speed a key or button under **`Esc` › Controls › Speed**. **Hold** lasts as long as you hold it. **Toggle** switches it on and off, and another speed takes over directly. The screen shows the speed while it is on. Music and sounds keep their tempo and pitch, and the settings, the Database and the map are not affected.

### Framework Hotkeys (`snesrecomp`)

| Action | Keyboard | Controller |
|---|---|---|
| **Quick Save / Quick Load State (Slots 1–10)** | **`Shift + F1`…`F10`** / **`F1`…`F10`** | – |
| **Visual Save-State Browser** | **`F11`** | **Select + R** |
| **Rewind (up to 6 seconds)** | **`F12`** | **Select + R3** *(right stick click)* |
| **Hold Fast-Forward** | **`Tab`** *(hold)* | – |
| **Fullscreen** | **`Alt + Enter`** | – |
| **Resize Window / Master Volume** | **`Ctrl + Up / Down`** · **`Numpad + / -`** | – |
| **Pause Frame / Show FPS / Hard Reset** | **`P`** / **`F`** / **`Ctrl + R`** | – |

*(Loading states and rewinding are switched off during a **[Nuzlocke run](CHALLENGE-MODE.md#nuzlocke-run-nuzlocke)**.)*
