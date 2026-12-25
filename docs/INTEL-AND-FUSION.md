# Combat Intel, Negotiation & Fusion

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **Combat Intel & Fusion** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)**

---

*Shin Megami Tensei* (1992) hides nearly all of its combat and fusion math: in the stock game, even the built-in Devil Analyzer never reveals elemental weaknesses, fusion results are invisible until you commit to two ingredients, and demon negotiation feels opaque.

Pascal gives every tactical aid its own setting under **`Esc` › Intel** (wide screen) so you can choose anywhere from **zero hints**, to **organic discovery (`Known`)**, to **full transparency (`All`)**.

---

## Enemy Info & Remembered Affinities

<img src="images/known.png" alt="Wide-screen combat with Enemy Info set to Known: discovered weaknesses, immunities, and resistances appear in the enemy card while untried elements stay behind a question mark" width="840">

`Intel › Enemy info` (`EnemyInfo`) · **Off** · **Known** *(Enhanced & Experimental default)* · **All**

In **Known** mode, Pascal acts like a modern *Shin Megami Tensei* memory system without handing you free spoilers:

- **Learn by fighting:** There are 14 attack types in the game (*Sword, Gun, Fire, Ice, Electric, Force, Mind, Expel, Death, Magic, Nerve, Fang, Claw, Needle*). Once an attack connects against a demon—or against one of the last 18 bosses you struck—Pascal records whether that species is **Weak**, **Normal**, **Resists**, **Reflects**, **Absorbs**, or **Immune** to it. Untried elements stay grouped behind a **`?`**. (Whiffed attacks reveal nothing.)
- **Recruiting unlocks everything:** Any demon that has ever joined your party—through negotiation or fusion—is immediately known in full, including its level, alignment, HP bar, and all 14 affinities. Unfamiliar enemies display `Lv ?` until recruited or logged by the Devil Analyzer.
- **Live battle tracking:** Enemy HP bars, inflicted status ailments, and active party/enemy buff &amp; ward stacks update blow-by-blow as a round plays out.
- **Saved inside your cartridge SRAM:** Your demon knowledge is stored in 504 unused bytes of each save slot (`$E00`–`$FF7`) and inside save states. Each save file remembers what you knew at that point in your journey, and your `.srm` file remains 100% compatible with the stock 1992 game and other emulators.

Switch **Enemy info** to **All** at any time if you want full level, HP, and resistance cards for every regular enemy and boss immediately, or **Off** to show names only.

---

## Damage Forecast

<p align="center">
  <img src="images/combat-intel.gif" alt="Selecting Zionga in battle with a live Damage Forecast of weakness, damage, shock, and hit chance, then casting it as enemy HP bars drop per hit" width="800">
</p>

`Intel › Damage forecast` (`DamageForecast`) · **Off** *(default in all presets)* · **Known** · **All**

Highlighting any sword strike, gun, spell, or demon skill in combat displays a live preview calculated directly from the game's combat formulas and current buff/debuff stacks:

- **Expected damage &amp; hit count** (accounting for multi-hit weapons and group-wide magic)
- **Hit accuracy percentage**
- **Status ailment / shock / freeze / bind probability**
- **Expected knockouts** in the targeted enemy group, plus warnings for reflected or absorbed attacks

In **Known** mode, forecasts appear only for attack types whose affinity you have already discovered on that enemy (including bosses). Every preset leaves **Damage forecast** off by default so combat keeps its natural tension unless you want the numbers.

---

## Demon Negotiation (`Talk`)

<img src="images/talk.png" alt="Negotiating with a demon on the wide screen, showing reaction tags and exact join percentage beside each dialogue response" width="840">

`Intel › Talk` (`TalkHints`) · **Off** *(default in all presets)* · **Can it join** · **Known** · **All**

Talking to demons in 1992 has several hidden roadblocks—a demon will happily take your Macca and Magnetite even when recruitment is impossible because its level exceeds yours, its alignment clashes with yours, you already own one, or your COMP is full.

| Setting | What You See During Negotiation |
|---|---|
| **Off** | Pure 1992 guesswork |
| **Can it join** | Tells you right when choosing **TALK** whether recruitment is possible—and if not, the exact reason (*level too low, opposite alignment, already in stock, or COMP full*) without spoiling dialogue choices |
| **Known** | Adds per-answer reaction tags and the overall probability of recruiting the demon if you follow optimal replies, **only for demons you already know** |
| **All** | Shows eligibility, reply reactions, and recruitment odds for every demon |

*(Tip: **Can it join** is a great middle ground if you enjoy figuring out demon personalities yourself without wasting turns on impossible recruits!)*

---

## Fusion Previews & Stock Planner

<table>
  <tr>
    <td width="50%">
      <img src="images/fuse.png" alt="Choosing a second fusion ingredient in the Cathedral of Shadows with resulting demon names, levels, full stat card, skills, and alignment nudge"><br>
      <b>Cathedral of Shadows Preview</b> — Every pairing in the list shows its resulting demon immediately, with a full stat, skill, and portrait sheet beside the menu.
    </td>
    <td width="50%">
      <img src="images/fusions.png" alt="The Database Fusions tab listing every demon your current COMP stock can make from anywhere in the field"><br>
      <b>Anywhere Stock Fusion Planner</b> — Open the Database's <b>Fusions</b> tab (`B`) in any dungeon to see every 2-demon and 3-demon result your current COMP stock can produce.
    </td>
  </tr>
</table>

`Intel › Fusion results` (`FusionResults`) · **Off** · **On** *(Enhanced & Experimental default)* · **Full details** *(requires English text)*

- **No trial-and-error menu backing:** As you scroll ingredients for 2-demon, 3-demon, or sword fusions in Jakyou Manor, Pascal displays the resulting demon beside every candidate—flagging results whose level is too high, duplicates you already carry, results of an incompatible alignment, and the subtle `+0.1` Law or Chaos shift that fusing Law/Chaos demons gives the hero.
- **Discovery-friendly:** With **On**, a resulting demon's elemental resistances stay hidden until you know that demon; **Full details** reveals resistances for unfamiliar results too.

<img src="images/chance.png" alt="A Dark/Chaos fusion left to chance, showing exact percentage odds for each possible demon and a red freeze warning" width="840">

- **Chance tables &amp; 1992 freeze warnings:** Certain Dark and Foul fusions roll randomly from a hidden table—Pascal shows the exact percentage breakdown. Even more importantly, a handful of 3-demon combinations in the 1992 cartridge resolve to an invalid demon ID and **permanently hang the original game**; Pascal keeps the authentic fusion logic untouched so game state never diverges, while warning you clearly in red before you fuse (`Save first` / `The game would freeze`).

---

## Alignment Gauge & Choice Hints

<img src="images/question.png" alt="An alignment-shifting story question showing Law +5 and Chaos +5 tags beside Yes and No" width="840">

`Intel › Alignment` (`AlignmentHints`) · **Off** *(Original & Enhanced)* · **Gauge** · **Which answers** *(Experimental)* · **By how much**

Your hidden **Law — Neutral — Chaos** score governs which equipment you can wear, which demons obey you, which healers and churches accept you, and which of the three story routes you enter late in the game:

- **Gauge:** Adds a visual Law–Neutral–Chaos meter to your location and status panels, plus a brief notification whenever an action shifts your alignment.
- **Which answers:** Marks story dialogue choices, temple/Gaian healer visits, and combat actions that nudge you toward **Law** or **Chaos** (including `"Later"` for choices that lead into an alignment-shifting event, and `"For good"` when a decision permanently locks your route).
- **By how much:** Displays the exact point delta (such as `Law +5` or `Chaos +5`) beside each option.

---

## Quests

<img src="images/quests.png" alt="The Database Quests tab listing completed, active, and optional objectives with spoiler-light next-step locations" width="840">

`Intel › Quests` (`Journal`) · **Off** *(Original & Enhanced)* · **On** *(Experimental; requires English text)*

Lost after taking a break from a 35-hour playthrough? Turning on **Quests** populates the Database's **Quests** tab (`B`) with 68 main-story and optional side objectives derived live from your game flags—so it works seamlessly even on an existing save file:

- **Gold diamond (`◆`):** Your active story step, also summarized in the top-left dungeon/city corner and highlighted on your maps.
- **Blue outline (`◇`):** Available optional side quests.
- **Green check (`✓`):** Completed milestones.

If you prefer pure 1992 exploration where NPC rumors are your only compass, leave **Quests** off and flick it on only when you need a reminder of where you left off.
