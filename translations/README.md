# Translations

`en/` holds Pascal's own English script. An AI translated it from the Japanese, and
nobody has proofread it yet. Each line is a key, a space and the English:

| File | Key |
|---|---|
| `names.txt` | `table.index`: demons, items, spells, places and menu choices |
| `menus.txt` | `text.`, `wide.`, `unmarked.` or `picture.` and an address: strings outside the script. `door.` and a number: signs over doors |
| `bank08.txt` to `bank0b.txt` | `address.length`: a piece of dialogue in that ROM bank |
| `bank0f.txt`, `bank1a.txt` | The same for the endings and the credits |
| `descriptions.txt` | A key of `names.txt`: what the item or spell does, for the wide screen. `fixed.` replaces `skill.` once the broken spells are fixed |
| `places.txt` | `area.`, `part.`, `district.`, `kind.`, `shop.`, `sign.` or `event.` and a number: names for its maps |
| `journal.txt` | Quests and when they are done; the file explains itself |

A piece is the text between two pauses. In the English:

- `|` starts a new line. Other lines wrap by themselves.
- `{hero}`, `{item}`, `{number}` and the like stand for what the game writes
  there. Keep the ones the Japanese has; they may change places.
- Everything is drawn in one size, so a piece has to fit its box.
  `check_translation.py` lists the ones that do not.
- A name may have a shorter form after a `|`, for columns too narrow for the
  whole name: `Kushinada-Hime|Kushinada`.

To change a line you saw in the game, search for its English and edit it. The
file is read when the game starts.

To see the Japanese beside the keys, run `python3 tools/extract_script.py`. It
writes to `~/.cache/pascal/script`. That text is the game's: do not add
it here, and do not copy from another translation. Names and tone are in
`glossary.md`.

## The other scripts

The iOS, Aeon Genesis and Orden scripts are not here and must not be added: the game
reads them from the player's files, and shows them as they are there. Only line
breaks and pages are set anew, two words that ran together are parted, and an amount
stands before the word Macca.

`ios.txt` says where the app has the text for each key. It holds only numbers; the
file explains itself. Do not write text of the app into it.

Keep the scripts apart: do not use one to improve another.
