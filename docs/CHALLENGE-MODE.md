# Challenge Mode: Difficulty, Nuzlocke & Randomizer

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **Challenge Mode**

---

New ways to play *Shin Megami Tensei* for those who know it well, and an easier one for those who do not. Everything here is off until you turn it on under **`Esc` › Challenge** or **`Esc` › Rules**, works on both the 4:3 and the 16:9 screen, and can be combined as you like. With all of it off, the game plays exactly as it did in 1992.

<img src="images/challenge.png" alt="The Challenge tab of the settings with Merciless, a Nuzlocke run, random items and the level limit on" width="840">

- **Challenge** holds the bigger changes. Presets never touch them, and all but a Nuzlocke run can be switched on and off at any time, even in the middle of a battle.
- **Rules** holds the sliders for damage, experience, money, encounters and Magnetite, and the fixes for the **[broken spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-rules--broken-spells)**.

---

## Difficulty (`Difficulty`)

*Shin Megami Tensei* is hardest in its first hours and gets easier from there. Hard and Merciless are built around that: they add a little at first and most from the middle of the story on. Unlike many hard modes, they leave experience and money alone, because less of either only means more grinding. If you want that too, there are sliders for it under **Rules**.

| | Easy | Normal | Hard | Merciless |
|---|---|---|---|---|
| **Damage your party takes** | 65% | 100% | 115% to 130% | 125% to 140% |
| **…from bosses** | 65% | 100% | 100% to 200% | 108% to 250% |
| **Damage your party deals** | 130% | 100% | 95% to 85% | 90% to 80% |
| **…to bosses** | 130% | 100% | 95% to 72% | 90% to 68% |
| **Ordinary enemies choose with care** | Never | Never | 10% to 30% of the time | 15% to 40% of the time |
| **Bosses choose with care** | Never | Never | Always | Always |
| **A boss that was held cannot be held again for** | – | – | 1 turn | 2 turns |
| **Bosses have a fourth attack** | – | – | – | Yes |
| **Bosses act twice a round** | – | – | – | Below 15% HP early on, 40% late |

The first figure of a range counts for enemies of level 1 and the second for those of level 90. For the damage from bosses it is each boss that counts: some were pushovers in 1992 and some were not, so each has its own figure, found with thousands of simulated fights. The last enemies of the story already have 10,000 HP. They are not made any tougher, and hit as hard as ordinary enemies of their level.

- **Choosing with care:** In 1992 every enemy picked its attack and its target by luck alone. An enemy that chooses with care looks at who in your party is weak to what, who resists or reflects it, who is almost down and whether a buff or a healing spell would do more. The better a move is, the likelier it is, so enemies stay unpredictable. They know nothing of what you have ordered for the round.
- **Holding a boss:** In the original, shock, freeze, bind, sleep and charm can keep most bosses from ever acting. On Hard and Merciless these still cost a boss its turn, but it shakes off the next ones.
- **The fourth attack** is one from the game itself that suits the boss: a blow at everybody where there was none, or an ailment where there was only damage.
- **Damage forecast** (under **Intel**) counts the difficulty in.

---

## Nuzlocke Run (`Nuzlocke`)

The rules that Pokémon players invented for themselves, fitted to a game where you talk demons into joining:

1. **One demon for each area.** In every dungeon and every district of the city, only one demon can join you by talking. After that, others there answer as if you had no room. Demons from fusion and those that the story gives you are free.
2. **Who falls is gone.** When a demon falls, it is gone for good, also from your save files. Those are written at once, so closing the game does not bring it back. Pascal remembers its name.
3. **People can be brought back,** because the story needs them. But once all people in your party have fallen, the run is over. With [If the Hero Falls](#if-the-hero-falls-herofalls) set to **Game over**, it ends with the hero.
4. **No way back in time.** Rewinding and loading save states are switched off during a run. From the title screen you can load a state, but what is in there goes on as a standard game, and the save files of your run stay as they were. Saving at Terminals works as always.

**Starting one:** Turn on **Nuzlocke run** before you start a new game, or in its first minutes, before the first battle. After that it cannot be turned on anymore.

**Leaving one:** Select **Nuzlocke run** in the settings and confirm. The run goes on as a standard game with everything you have, and it can never become a Nuzlocke run again. The same happens to a run that is over: you can load its last save and play on, as a standard game.

**In the wide screen,** the bottom line shows whether a demon can still join in this area, the page of save files marks each run and counts its fallen, and **Talk** hints (under **Intel**) tell you when an area has been used. The **Challenge** page of the settings lists the demons you have lost.

<img src="images/nuzlocke.png" alt="The wide screen during a Nuzlocke run: the bottom line says that one demon can join here" width="840">

---

## Randomizer (`RandomItems`, `RandomDemons`, `Shuffle`)

Every playthrough gets its own shuffle when it first needs one, and keeps it. You can switch both options off and on again as often as you like and will find the same shuffle each time.

- **Random items › Finds:** Chests hold other items than usual, and demons drop and give other ones: incense, things to use, and gear that suits the level of the demons around. So an early chest will not hold the best sword of the game.
- **Random items › Finds and shops:** Shops trade their goods among each other as well. A replacement is the same kind of item and costs between half and twice the original price. Everything that was sold is still sold somewhere, and the most common cures stay where they are.
- **Random demons:** The demons you meet by chance trade places with others of about their level: at most two levels away among the weakest, and up to six later on. All of them can still be met somewhere. Bosses and demons of the story stay where they are.

**The same shuffle for friends:** While one of these options is on, its help text shows the number of your shuffle. Whoever writes that number into `pascal.ini` (`Shuffle = 12345`, from `1` to `65535`) before a new game gets the same finds, shops and demons. `Shuffle = 0` means a new one for each playthrough. A playthrough that already has its shuffle keeps it.

**What stays safe:** Key items, money in chests, and whatever the story, a trade or a fusion of swords needs stay where they are. The one-of-a-kind treasures only trade places with each other, so each of them is still there exactly once. Pascal's shop pages and its database show what is really there.

---

## If the Hero Falls (`HeroFalls`)

In 1992 a battle goes on until all people in the party have fallen. With **Game over**, it is lost as soon as the hero falls, as in *Nocturne* and *Persona*. Spells that kill outright count too, so do not go without protection from them.

## Level Limit (`LevelLimit`)

Whoever has reached the limit learns nothing more from battles until the story goes on. The limit starts at level 17, always lies a little above the next bosses, and is gone near the end. The help text of the setting tells you where it stands now. Nobody loses a level they already have.

## Items in Battle (`BattleItems`)

Choose **No limit**, **5**, **3**, **1** or **None** for your whole party. If you change the limit during a battle, items already used in that battle still count. Once you reach the limit, the game says that you have nothing to use. What demons ask for or give you in talks does not count, and outside of battle there is no limit.

## Demons With You (`PartyDemons`)

**Original**, **2**, **1** or **None**. The original lets three demons walk with you, and four later in the story. Demons that are already out stay until you send them back.

---

## Rules: The Sliders

All of them move in steps of 25% in the settings. Any whole number works in `pascal.ini`.

- **Damage taken (`DamageTaken`, `0%` to `200%`)** and **Damage dealt (`DamageDealt`, `0%` to `200%`):** What your party suffers and what it deals, on top of the difficulty. If Merciless is a little too much for you, `75%` damage taken keeps its clever enemies and new attacks. At `0%` every hit still counts for 1 HP. The damage forecast goes along with both.
- **Experience (`Experience`, `0%` to `200%`)** and **Money (`Money`, `0%` to `200%`):** What battles give. At `0%` experience, nobody ever gains a level from a battle.
- **Encounter rate (`EncounterRate`, `0%` to `200%`):** How often battles start by chance. `0%` turns them off; the battles of the story always happen.
- **Magnetite use (`MagnetiteUse`, `0%` to `200%`):** What your demons use up as you walk. At `0%` they walk for free, and at `200%` a full party is a luxury.
- **Broken spells (`SpellFixes`):** see **[Fixing 1992's Broken Spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-rules--broken-spells)**.

---

## Some Combinations to Try

| For | Turn on |
|---|---|
| **A second playthrough** | Hard · Random items: Finds and shops · Random demons |
| **The feeling of the newer games** | Hard · If the hero falls: Game over |
| **No grinding past the bosses** | Merciless · Level limit |
| **The lonely summoner** | Hard · Demons with you: 1 · Items in battle: 3 |
| **Everything at once** | Merciless · Nuzlocke run · Random demons · Level limit · If the hero falls: Game over |
| **Just the story** | Easy · Encounter rate 50% |
