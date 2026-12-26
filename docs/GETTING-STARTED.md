# Getting Started & Presets

**[Overview](FEATURES.md)** · **Getting Started** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)**

---

**Pascal** runs the 1992 Super Famicom release of ***Shin Megami Tensei*** natively on Windows, Linux, and macOS. Because neither the repository nor any release download includes copyrighted game data or ROM-derived C code, your first launch uses a self-contained **Setup Pack** to translate your own Japanese 1.0 ROM into a native executable on your computer.

## First-Launch Setup Pack Flow

1. **Download and extract** the Setup Pack zip for your platform (`windows-x64`, `linux-x64`, `macos-arm64`, or `macos-x64`) into a normal writable folder.
   - **Linux:** Requires `glibc 2.35+` (Ubuntu 22.04+, SteamOS 3.x) plus standard X11/Wayland, OpenGL, and ALSA/PulseAudio libraries. Unpack it on a normal Linux drive: the package contains links, which cards and sticks formatted as exFAT or FAT cannot hold.
   - **macOS:** Requires the Xcode Command Line Tools (`xcode-select --install`) so Apple's compiler is available for the local build.
   - **Windows:** Everything needed to compile is bundled inside the zip.
   - **Disk space:** The game itself is about 35 MB. The download also includes the compiler that builds it from your ROM, so allow about **1.3 GB** in all on Windows and Linux.
2. **Launch `pascal`** (`pascal.exe` on Windows) and select your clean, unpatched **Japanese revision 1.0 ROM** (`.sfc` or `.smc`, `1,572,864` bytes, unheadered).
   - If your cartridge dump is stored inside a `.zip` or carries an old 512-byte `.smc` copier header (`1,573,376` bytes), unpack it or run `python3 tools/verify_rom.py /path/to/your-dump` first—it leaves your original file untouched and writes a clean unheadered copy to `~/.cache/pascal/stock-j10.sfc`.
   - *(Optional)* If you also want to play with the official iOS script, the Aeon Genesis fan translation, or Orden's bug-fix patch, open **Mods › Other English scripts** in the launcher and point it at the patch or app files you own (see **[Translations & Script Patches](TRANSLATIONS.md)**).
3. **Click `Generate & rebuild…`.** Pascal analyzes your ROM, emits C sources locally, compiles your playable executable into `build/` (taking roughly **2–5 minutes** once), and launches straight into the game.
4. **Future launches** start immediately—either run `build/pascal` (`build\pascal.exe` on Windows) directly, or launch the top-level `pascal` again and it will hand off to `build/` automatically.

---

## Try It Right Away: The Demo Sandbox

<img src="images/first.png" alt="First launch preset selector showing Original, Enhanced, Experimental, and Custom cards, a top Language selector, and the Demo sandbox button" width="840">

*Shin Megami Tensei* opens with a slow, atmospheric buildup across early-90s Kichijoji before the full party, demon fusion, and Tokyo's larger conflicts open up. If you want to test Pascal's wide-screen interface, Compendium, maps, or script options right away—or check your controller and display setup without touching your own campaign—click **Demo sandbox** on the first-start screen (or anytime under **`Esc`**).

- **Where you start:** Tokyo's Shinjuku Terminal. The Heroine has just joined, your alignment is **Neutral**, and **both Gotou and Ambassador Thorman (Thor) are still ahead** so you can explore Shinjuku Mall, visit shops and the Cathedral of Shadows, or push into the story split yourself.
- **Ready-to-play party:** Level 20 humans and demons with four allies summoned, four more waiting in your COMP stock, `¥50,000`, and `6,000 MAG`.
- **Completely isolated:** Sandbox saves and save states live in `saves/sandbox/`, and any settings tweaks you test inside the sandbox revert to your personal configuration the moment you choose **Leave sandbox** under **`Esc`** (while **Start over** resets sandbox slot 1 back to the fresh Shinjuku save).

---

## Choosing a Preset

Presets are convenient starting profiles—nothing is permanently tied to a save file, and you can switch presets or flip individual toggles mid-battle or mid-dungeon whenever you want.

| Preset | Who It's For | What It Turns On |
|---|---|---|
| **Original** | Purists looking for an authentic 1992 Super Famicom run | Classic 4:3 aspect ratio, original menus, original text &amp; step speed, original spell bugs intact, and all UI/map/intel additions turned off |
| **Enhanced** | Players who want *Shin Megami Tensei* brought in line with modern Atlus dungeon RPGs | **16:9 wide screen**, fast messages, self-drawing dungeon &amp; Tokyo maps, Demonic Compendium, **Enemy info (`Known`)**, fusion result previews, item/spell descriptions, sorted inventory, out-of-battle Quick Healing, returning to the title screen after saving &amp; quitting, and fixes for 1992's broken buff/summon spells |
| **Experimental** | Players who also want modern navigation &amp; route transparency | Everything in **Enhanced**, plus the **Quests** objective tracker, point-and-go **Auto-walk**, faster dungeon movement, and **Law / Chaos** alignment indicators on story choices |
| **Custom** | Anyone mixing and matching their own setup | Starts from *Enhanced* for a brand-new player (or from your current settings) and opens the **`Esc`** settings menu immediately |

### Side-by-Side Preset Breakdown

| Feature | Original | Enhanced | Experimental |
|---|---|---|---|
| **Screen layout** | Classic 4:3 | 16:9 Wide | 16:9 Wide |
| **Message speed** | Original | Fast | Fast |
| **Faster dungeon steps** | Off | Off | **On** |
| **Area map** | Off | Page + Corner minimap | Page + Corner minimap |
| **Demonic Compendium, descriptions &amp; key hints** | Off | **On** | **On** |
| **Quick healing (`D` / `L3`) &amp; sorted items** | Off | **On** | **On** |
| **After saving ("Continue? → No")** | "Turn power off" halt | **Return to title screen** | **Return to title screen** |
| **Enemy info** | Off | **Known** *(remembered as you test attacks)* | **Known** |
| **Fusion results** | Off | **On** *(resistances hidden until demon is known)* | **On** |
| **Alignment choice markers** | Off | Off | **Which answers** *(Law / Chaos tags)* |
| **Quests &amp; Auto-walk** | Off | Off | **On** |
| **Broken 1992 spells (`Sukukaja`, `Sabbatmaon`, etc.)** | Original bugs | **Fixed** | **Fixed** |
| **Damage forecast &amp; Talk negotiation odds** | Off | Off | Off |
| **Encounter rate &amp; Magnetite upkeep** | 100% (1992) | 100% (1992) | 100% (1992) |

> [!NOTE]
> **What presets never overwrite:** Your **Language / Script**, **Controller button layout** (`A confirms` vs `Super Famicom`), **HD sprites**, and all four **Accessibility** options (*Less flashing*, *Readable font*, *Speech*, *High contrast*) are independent—switching between *Original*, *Enhanced*, and *Experimental* leaves them untouched.

---

## Changing Settings Live (`Esc`)

<img src="images/settings.png" alt="Pascal's in-game settings overlay open on the Intel tab, with a live preview of the dungeon beside the options" width="840">

Press **`Esc`** on the keyboard—or the **Guide** button or **Right Stick Click (`R3`)** on a controller—to open Pascal's settings at any moment.

- **Six organized tabs** (*Display · Comfort · Intel · Challenge · Accessibility · Language*): switch tabs with **`Q` / `E`**, **shoulder buttons (`L` / `R`)**, or the **mouse**.
- **Live game preview:** A live miniature view of your current scene updates immediately as you flip options so you can see layout, font, contrast, and HUD changes before closing the menu.
- **Clear explanations:** If an option doesn't apply in your current view (for example, wide-screen panels while you're using the classic 4:3 screen, or fusion previews while playing in Japanese), it grays out and tells you why. Any setting you've customized away from your base preset carries a subtle marker.
- **Restart game:** Press twice within three seconds to warm-reset back to the title screen without closing the window (unsaved progress since your last terminal save is discarded, just like resetting the console).

---

## Controls & Shortcuts

Game button bindings can be customized in the pre-game launcher (`config.ini`). Out of the box, SNES buttons map to **Arrow keys**, **`X`** (Confirm / A), **`Z`** (Cancel / B), **`S`** (X), **`A`** (Y), **`C`** (L), **`V`** (R), **`Enter`** (Start), and **`Right Shift`** (Select).

### Pascal Controls

| Action | Keyboard | Controller | Availability |
|---|---|---|---|
| **Open Pascal Settings** | **`Esc`** | **Guide** or **Right Stick Click (`R3`)** | Everywhere |
| **Confirm / Cancel** | **`X`** / **`Z`** *(`Enter` / `Esc` in Pascal pages)* | **A / Cross** confirm, **B / Circle** cancel *(swappable under `Comfort › Controller`)* | Everywhere |
| **Open Game Camp Menu** | **`X`** *(while walking)* | **Y / Triangle** *(or confirm button while walking)* | Exploration |
| **Toggle Japanese / English** | **`T`** | — | Everywhere, even mid-dialogue |
| **Open 5-Page Database** | **`B`** | **Right Trigger (`R2` / `ZR`)** | Wide screen |
| **Open Large Area Map** | **`N`** | **Left Trigger (`L2` / `ZL`)** *(wide screen)* | Both screens *(when Area map is on)* |
| **Toggle Corner Minimap** | **`M`** | — | Both screens |
| **Switch Database Tabs / Next Map Landmark** | **`Q`** / **`E`** | **L** / **R** shoulder buttons | Database &amp; Map |
| **Sort Compendium (`Race` · `Name` · `Level`)** | **`Enter`** | Confirm button (**A**) | Compendium tab |
| **Start / Resume Auto-Walk** | **`Enter`** on Map · **`G`** to resume | **A** on Map | Wide screen *(when Auto-walk is on)* |
| **Quick Heal Party** | **`D`** | **Left Stick Click (`L3`)** | Wide screen, out of battle |
| **Status: Party ↔ Reserves / Prev ↔ Next Member** | **`C`** / **`V`** | **L** / **R** shoulder buttons | Wide-screen Status |
| **Toggle Classic 4:3 Status Strip** | **`H`** | — | Classic 4:3 screen |
| **Save PNG Screenshot** | **`I`** *(or `Print Screen`)* | **Select + L** *(or controller `Share` button)* | Everywhere (`captures/`) |
| **Start / Stop 60 fps MP4 Video** | **`O`** | **Select + L3** *(left stick click)* | Everywhere (`captures/`, requires `ffmpeg`) |

### Framework Hotkeys (`snesrecomp`)

| Action | Keyboard | Controller |
|---|---|---|
| **Quick Save / Quick Load State (Slots 1–10)** | **`Shift + F1`…`F10`** / **`F1`…`F10`** | — |
| **Visual Save-State Browser** | **`F11`** | **Select + R** |
| **Rewind (up to 6 seconds)** | **`F12`** | **Select + R3** *(right stick click)* |
| **Hold Fast-Forward** | **`Tab`** *(hold)* | — |
| **Fullscreen** | **`Alt + Enter`** | — |
| **Resize Window / Master Volume** | **`Ctrl + Up / Down`** · **`Numpad + / -`** | — |
| **Pause Frame / Show FPS / Hard Reset** | **`P`** / **`F`** / **`Ctrl + R`** | — |
