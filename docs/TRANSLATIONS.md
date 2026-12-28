# Translations & Script Patches

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **Translations** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **[Challenge Mode](CHALLENGE-MODE.md)**

---

## Live Overlay Translation (`T` to Flip Mid-Sentence)

<p align="center">
  <img src="images/live-switch.gif" alt="Switching live between the 1992 Japanese 4:3 screen, 4:3 English overlay and the 16:9 wide-screen English layout on the exact same battle frame" width="800">
</p>

`Language › Language` (`English`, `Script`) · Toggle hotkey: **`T`**

Unlike traditional ROM hacks that binary-patch English strings directly over Japanese ROM banks, which shifts code addresses and locks a playthrough to one translation, Pascal **always runs your unmodified Japanese 1.0 ROM underneath**. It matches the Japanese tiles drawn by the game against the ROM's script tables and renders English cleanly over the finished frame.

What that means for players:
- **Switch languages or scripts on the fly:** Press **`T`** at any moment, even in the middle of a dialogue box, demon negotiation or ending, to flip instantly between **Japanese** and your chosen **English** script.
- **Swap between four English translations** whenever you want to compare phrasing, demon names or alignment scenes without restarting or converting save files.
- **Zero gameplay drift:** Because the underlying 65C816 program never changes, combat RNG, save files and frame timing stay 100% authentic.

<table>
  <tr>
    <td width="50%">
      <img src="images/fight-stock.png" alt="Classic 4:3 Super Famicom battle screen in original Japanese"><br>
      <b>Classic 4:3: Original Japanese</b>
    </td>
    <td width="50%">
      <img src="images/fight-english.png" alt="Classic 4:3 Super Famicom battle screen with Pascal's English overlay"><br>
      <b>Classic 4:3: English Overlay (`T`)</b>
    </td>
  </tr>
</table>

---

## All Five Script Options Compared

| In the Menu | Origin | What You Need to Supply | Notes |
|---|---|---|---|
| **Japanese (original)** | Your stock 1992 Super Famicom ROM | Nothing extra | Untouched 1992 kana &amp; kanji rendering |
| **English: iOS** | Official Atlus English localization (2014 iOS v1.0.0, derived from the GBA port) | Your own **unencrypted** `.ipa` archive or the `megaten1` binary inside it | Official modern Atlus terminology (*Cathedral of Shadows*, *Macca*, *Messians*, *Gaians*) |
| **English: Aeon Genesis** | Landmark 2002 fan translation (v1.00) by Gideon Zhi, Ian Kelley &amp; Tom | The original **`smte.ips` patch file** (or the `.zip` archive it shipped in) | Classic early-2000s fan-translation phrasing |
| **English: Orden** | Community bug-fix &amp; terminology patch (v1.0) built over Aeon Genesis | Orden's **`.ips` patch file** (or `.zip`; if yours is in a `.rar`, unpack the `.ips` first) | Self-contained: you do **not** need Aeon Genesis loaded alongside Orden |
| **English: Pascal (AI)** | Included in `translations/en/` | **Nothing extra, works out of the box** | Clean-room AI translation directly from the 1992 Japanese ROM; checked automatically for box fit and placeholders, not proofread by a bilingual reader yet |

> [!IMPORTANT]
> **Never feed Pascal a pre-patched English ROM.** Always select your **clean, unpatched Japanese 1.0 ROM** as the game ROM, and pass the raw `.ips` patch file (or iOS binary) through the **Mods** menu below. Pascal reads those files in memory without modifying them.

---

## How to Load Official iOS, Aeon Genesis or Orden Scripts

1. Open Pascal's pre-game **Launcher** and go to the **Mods** tab.
2. Select **English scripts** (under **Other English scripts**) and pick whichever `.ipa` / `megaten1` or `.ips` / `.zip` files you own. Every slot is optional. Add one, two or all three.
3. Launch the game and open **`Esc` › Language › Language** (or use the **Language** bar at the top of the first-start preset screen).
   - Every script whose file passed verification appears in the selector immediately.
   - If a file could not be loaded (for instance, an App Store `.ipa` that is still FairPlay-encrypted, or a wrong patch version), the help text at the bottom of **`Esc` › Language** tells you the exact reason.

---

## Thoughtful Touches & Known Limits

- **Automatic pagination for longer scripts:** The iOS and fan-patch scripts were written for different text-box widths. Whenever a line runs longer than a 1992 box allows, Pascal splits it cleanly into pages. Pressing Confirm advances the page before handing input back to the game, and auto-advancing ending/credits scenes automatically extend their pause timers so every page stays readable.
- **Localized 3D corridor door signs:** In 1992, overhead corridor signs use romanized Japanese or Engrish (`JAKYOU`, `KAIFUKU`, `MESIA`, `JUNKS`, `ARMORS`). On the **16:9 wide screen**, door signs adapt to match your selected script (for example, `CATHEDRAL` / `HEALER` in iOS and Pascal, while Aeon Genesis and the classic 4:3 screen preserve the original 1992 signboards).
- **Fallback lines where external scripts differ:** About 104 lines and 34 names in the iOS binary (including the final lines of the Neutral ending, which the GBA/iOS port rewrote) and 7 lines / 29 names in the IPS patches have no direct 1:1 counterpart in the 1992 Super Famicom script; Pascal seamlessly fills those rare slots from its bundled English table so nothing ever shows up blank.
- **Japanese on the wide screen:** Messages keep the game's own characters and get the same window as English: centered, with the speaker's name on a tag, the answers beside it and party names in blue and enemy names in red during battle. People, demons, races, skills, items, terminals and the sides of Law, Neutral and Chaos keep their Japanese names on every page Pascal adds, from the party cards to the Compendium and the fusion lists.
- **Romanized player names:** Names you enter on the Japanese kana naming screen are automatically transliterated into Latin letters whenever English is active.
- **A to Z on the naming screen:** The first page has only kana. Press **X** on the Super Famicom pad (the upper button on a controller, `S` on the keyboard) for the page with A to Z and 0 to 9. A hint beside the letters names the button. On the wide screen it belongs to **Key hints**.
- **UI language &amp; minor visual edge cases:** Custom panels added by Pascal (such as the Database, Quests, item descriptions, area names and `Esc` settings) are always written in English, whatever the game's language; only the game's own names in them follow it. On the classic 4:3 screen, closing a menu can briefly overlap party names for ~0.1 seconds, and Japanese tiles appear for a single frame right after confirming a character name and at the start of one boss encounter.
- **Want to edit a line yourself?** Pascal's bundled script lives in plain UTF-8 text files under `translations/en/`. See **[translations/README.md](../translations/README.md)** to tweak any line and reload.
