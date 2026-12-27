#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Finds the English for text the game has on screen. The Japanese it looks for
 * is read from the player's own ROM; translations/en holds keys and English.
 * The English may also come from another translation the player has the files of. */

typedef enum PascalScript {
  kPascalScript_Own, kPascalScript_Ios, kPascalScript_AeonGenesis, kPascalScript_Orden, kPascalScriptCount,
} PascalScript;

enum { kPascalColumns = 32, kPascalBlank = 0xCF, kPascalMaxEnglish = 768, kPascalMaxPaged = 4 };

/* One row of characters: the font's tile in the low byte and the voicing mark
 * above it, if any, in the high byte. */
typedef struct PascalTextRow {
  uint16_t cells[kPascalColumns];
  int map_row;
} PascalTextRow;

/* What a name is the name of. The first ones are in the order of the game's tables. */
typedef enum PascalThing {
  kPascalThing_None, kPascalThing_Demon, kPascalThing_Boss, kPascalThing_Class, kPascalThing_Skill, kPascalThing_Item,
  kPascalThing_Person,
} PascalThing;

typedef struct PascalLabel {
  bool dialogue;       /* wrap it in the box; otherwise a name on one row */
  int row, rows;       /* which of the given rows it replaces */
  int first, last;     /* columns; for dialogue, those of the widest row */
  int shown;           /* bytes of the English to show while the game is typing */
  char english[kPascalMaxEnglish]; /* from PascalScript_Transcribe, a message in the game's own characters */
  const char *brief;   /* a shorter form of a name for narrow columns, or NULL */
  PascalThing thing;   /* for a name; `number` is its place in the game's table */
  int number;
  int paged[kPascalMaxPaged]; /* for dialogue: which texts in it have more than one page, counted from 1 */
} PascalLabel;

/* False if there are no translations. */
bool PascalScript_Load(void);
/* Whether the player has this script. Pascal's own is always there. */
bool PascalScript_Has(PascalScript script);
/* Shows this one from now on, or Pascal's own if it is not there. What it lacks is
 * taken from Pascal's own. English handed out before stays valid. */
void PascalScript_Use(PascalScript script);
/* The one to show for the player's setting: 0 for the first there is, the scripts in the order
 * of the list, or kPascalScriptCount for Pascal's own. */
PascalScript PascalScript_ForSetting(int setting);

/* Another translation may need more pages than the game stops for. Then the button that
 * would go on turns the page first. Without `on`, all pages are given at once. */
void PascalScript_SetPaging(bool on);
/* After a loaded state or a restart: every text begins on its first page again. */
void PascalScript_Forget(void);
/* Changes when English that was given for the same rows is no longer up to date. */
unsigned PascalScript_Version(void);
/* To be called for every frame that shows these labels. */
void PascalScript_Shown(const PascalLabel *labels, int count);
/* Whether the pages of the script in use are being turned. */
bool PascalScript_Pages(void);
/* The buttons the game may see. To be called once a frame while pages are turned. */
uint16_t PascalScript_Buttons(uint16_t pressed);
/* The endings go on by themselves, and there the pages turn by the clock. To be called when the
 * command at this address is about to pause for so many frames; returns how many it needs. */
int PascalScript_Pause(uint32_t address, int frames);

/* English for writing that is a picture, by where its tile numbers are, or NULL. */
const char *PascalScript_Picture(uint32_t address);
/* The sign over a door in the words of the script in use: false if it stays as the game has it. `written`
 * is what the game has typed of it so far, and `number` the sign it types. */
bool PascalScript_Sign(const char *written, int number, char *out, size_t size);
/* The English name of an entry of one of the game's tables, or NULL. */
const char *PascalScript_NameOf(PascalThing thing, int number);
/* Looks for names, with `dialogue` for whole messages too, and with `letters`
 * for single kana, as on the screen where the player types a name. */
int PascalScript_Translate(const PascalTextRow *rows, int count, bool dialogue, bool letters,
                           PascalLabel *labels, int max);
/* The same, but with whole messages in the game's own characters (see ui/cells.h), and without pages. Names are in
 * English here too. */
int PascalScript_Transcribe(const PascalTextRow *rows, int count, PascalLabel *labels, int max);
/* The rows the last scene has typed so far: it draws them with sprites, so they
 * are rebuilt from the script. Returns how many, 0 outside that scene. */
int PascalScript_SpriteRows(PascalTextRow *rows, int max);
/* The same for the three rows shown when the party has died. */
int PascalScript_GameOverRows(PascalTextRow *rows);

/* A name of up to eight characters as the game stores it, in letters. */
void PascalScript_Name(const uint8_t *name, char *out, size_t size);
/* The same in the game's own characters, false if there is none; and the name of an entry of its tables, or NULL. */
bool PascalScript_OriginalName(const uint8_t *name, char *out, size_t size);
const char *PascalScript_OriginalNameOf(PascalThing thing, int number);
struct PascalRollback;
void PascalScript_Rollback(struct PascalRollback *r);
