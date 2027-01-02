# Challenge Mode: Difficulty, Nuzlocke & Randomizer

**[Overview](FEATURES.md)** · **[Getting Started](GETTING-STARTED.md)** · **[Wide-Screen & Maps](WIDESCREEN-AND-MAPS.md)** · **[Combat Intel & Fusion](INTEL-AND-FUSION.md)** · **[Translations](TRANSLATIONS.md)** · **[Gameplay & Accessibility](GAMEPLAY-AND-ACCESSIBILITY.md)** · **Challenge Mode**

---

New ways to play *Shin Megami Tensei* for those who know it well, and an easier one for those who do not. Everything here is off until you turn it on under **`Esc` › Challenge** or **`Esc` › Rules**, works on both the 4:3 and the 16:9 screen and can be combined as you like. With all of it off, the game plays exactly as it did in 1992.

<img src="images/challenge.png" alt="The Challenge tab of the settings with Merciless, random items and the level cap on" width="840">

- **Challenge** holds the bigger changes. Presets never touch them, and all but a Nuzlocke run can be switched on and off at any time, even in the middle of a battle.
- **Rules** holds the sliders for damage, experience, money, encounters and Magnetite, and the fixes for the **[broken spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-rules--spell-fixes)**.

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

The first figure of a range counts for enemies of level 1 and the second for those of level 90. For the damage from bosses it is each boss that counts: some were pushovers in 1992 and some were not, so each has its own figure, found with thousands of simulated fights. The last enemies of the story already have 10,000 HP. On Hard and Merciless they are not made any tougher, and hit as hard as ordinary enemies of their level; Easy still raises the damage you deal to 130%.

- **Choosing with care:** In 1992 every enemy picked its attack and its target by luck alone. An enemy that chooses with care looks at who in your party is weak to what, who resists or reflects it, who is almost down and whether a buff or a healing spell would do more. The better a move is, the likelier it is, so enemies stay unpredictable. They know nothing of what you have ordered for the round.
- **Holding a boss:** In the original, shock, freeze, bind, sleep and charm can keep most bosses from ever acting. On Hard and Merciless these still cost a boss its turn, but it shakes off the next ones.
- **The fourth attack** is one from the game itself that suits the boss: a blow at everybody where there was none, or an ailment where there was only damage.
- **Damage forecast** (under **Intel**) counts the difficulty in.

---

## Press Turn (`PressTurn`)

An early version of the battle system of *Shin Megami Tensei III: Nocturne*. It needs the widescreen layout, and a change to it takes effect from the next battle.

- Each side acts in turn, and each of its members brings one turn, shown as an icon. The faster side usually starts, and within a side the faster fighters act first.
- You give each command when its turn comes. **Pass** hands the turn to the next in line.
- Hitting a weakness earns a bonus turn. A miss or a blocked attack costs an extra turn, and a repelled or absorbed one ends your side's turns.
- The hero summons demons from **COMP**, and a demon sends itself back with **Return**.
- A talk that leaves the battle going costs the hero a turn in the next round.

Still missing or untested: the 4:3 screen, reading the turn menu aloud, the mouse, and much testing with bosses and controllers.

---

## Nuzlocke Run (`Nuzlocke`)

The rules that Pokémon players invented for themselves, adapted to a game where you talk demons into joining:

1. **One demon per area.** In every dungeon and every district of the city, you can recruit only one demon by talking. After that, others there answer as if you had no room. Demons from fusion and from the story do not count.
2. **Fallen demons are gone.** When a demon falls, it is gone for good, also from your save files. They are updated at once, so closing the game does not bring it back. Pascal remembers its name.
3. **Humans can be revived,** because the story needs them. If you lose a battle, you continue from your last save, without the demons you have lost.
4. **No going back.** You cannot rewind or load save states during a run. From the title screen you can load a state, but it continues as a standard game, and the save files of your run stay as they were. Saving at Terminals works as always.

**Starting one:** Turn on **Nuzlocke run** before you start a new game, or in its first minutes, before the first battle. After that it cannot be turned on anymore.

**Leaving one:** Select **Nuzlocke run** in the settings and confirm. The run continues as a standard game with everything you have, and it can never become a Nuzlocke run again.

**In the wide screen,** the bottom line shows whether you can still recruit a demon in this area, the save files show each run and how many demons it has lost, and **Negotiation hints** (under **Intel**) tell you when you have already recruited one. The **Challenge** page of the settings lists the most recent demons you have lost (up to twelve shown, out of sixteen kept in the save).

<img src="images/nuzlocke.png" alt="The wide screen during a Nuzlocke run: the bottom line shows that a recruit is available" width="840">

---

## Randomizer (`RandomItems`, `RandomDemons`, `Seed`)

Every playthrough gets its own seed when it first needs one, and keeps it. You can switch both options off and on as often as you like, and everything will be in the same place each time.

- **Random items › Chests and drops:** Chests hold other items than usual, and demons drop and give other ones: incense, things to use and gear that suits the level of the demons around. So an early chest will not hold the best sword of the game.
- **Random items › Chests, drops and shops:** Shops trade their goods among each other as well. A replacement is the same kind of item and costs between half and twice the original price. Everything that was sold is still sold somewhere, and the most common cures stay where they are.
- **Random demons:** The demons you meet by chance trade places with others of about their level: at most two levels away among the weakest, and up to six later on. All of them can still be met somewhere. Bosses and demons of the story stay where they are.

**Share your seed:** While one of these options is on, its help text shows your seed. Anyone who writes it into `pascal.ini` (`Seed = 12345`, from `1` to `65535`) before starting a new game gets the same items, shops and demons. `Seed = 0` means a new seed for each playthrough. A playthrough that already has a seed keeps it.

**What stays safe:** Key items, money in chests and whatever the story, a trade or a fusion of swords needs stay where they are. The one-of-a-kind treasures only trade places with each other, so each of them is still there exactly once. Pascal's shop pages and its database show what is really there.

---

## Level Cap (`LevelCap`)

Characters who have reached the cap get no experience from battles until the story moves on. The cap starts at level 17, is always a little above the next bosses and disappears near the end. The help text of the setting tells you the current cap. Nobody loses levels they already have.

## Battle Item Limit (`BattleItems`)

Choose **No limit**, **5 items**, **3 items**, **1 item** or **No items** for your whole party. If you change the limit during a battle, items already used in that battle still count. Once you reach the limit, the game says that you have nothing to use. Items that demons ask for or give you in negotiations do not count, and there is no limit outside of battle.

## Summon Limit (`PartyDemons`)

**Original**, **2 demons**, **1 demon** or **No demons**. The original game lets you have three demons with you, and four later in the story. Any extra demons you already have with you stay until you return them.

---

## Rules: The Sliders

All of them move in steps of 25% in the settings. Any whole number works in `pascal.ini`.

- **Damage taken (`DamageTaken`, `0%` to `200%`)** and **Damage dealt (`DamageDealt`, `0%` to `200%`):** What your party suffers and what it deals, on top of the difficulty. If Merciless is a little too much for you, `75%` damage taken keeps its clever enemies and new attacks. At `0%` hits deal at most 1 HP. The damage forecast goes along with both.
- **Experience (`Experience`, `0%` to `200%`)** and **Money (`Money`, `0%` to `200%`):** What battles give. At `0%` experience, nobody ever gains a level from a battle.
- **Encounter rate (`EncounterRate`, `0%` to `200%`):** How often battles start by chance. `0%` turns them off; the battles of the story always happen.
- **Magnetite use (`MagnetiteUse`, `0%` to `200%`):** What your demons use up as you walk. At `0%` they walk for free, and at `200%` a full party is a luxury.
- **Spell fixes (`SpellFixes`):** see **[Fixing 1992's Broken Spells](GAMEPLAY-AND-ACCESSIBILITY.md#fixing-1992s-broken-spells-rules--spell-fixes)**.

---

## Some Combinations to Try

| For | Turn on |
|---|---|
| **A second playthrough** | Hard · Random items: Chests, drops and shops · Random demons |
| **No grinding past the bosses** | Merciless · Level cap |
| **The lonely summoner** | Hard · Summon limit: 1 demon · Battle item limit: 3 items |
| **Everything at once** | Merciless · Nuzlocke run · Random demons · Level cap |
| **Just the story** | Easy · Encounter rate 50% |
