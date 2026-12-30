#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "gfx/layers.h"
#include "ui/text_layer.h"

/* What the game shows on its screen, as things rather than as pixels: its windows line by line,
 * its buttons, the list of the party and the cursor. It is read from the game's own tiles, so it
 * covers every menu the game has without knowing any of them. */

typedef enum PascalScreen {
  kPascalScreen_None,  /* dark */
  kPascalScreen_View,  /* the view above and the party below, with windows over them */
  kPascalScreen_City,
  kPascalScreen_Status, /* somebody's figures, or the new demon's in the fusion house */
  kPascalScreen_Files, /* where to save, or what to load */
  kPascalScreen_Other, /* pages of their own: figures, files, title, scenes */
} PascalScreen;

/* Something written on one line. */
typedef struct PascalPiece {
  int first, last;       /* columns of the game's grid of 32 */
  const uint16_t *cells; /* the line in the game's own characters, all 32 */
  const char *text;      /* in letters, or NULL when it can only be drawn from the cells */
  const char *brief;     /* a shorter form, or NULL */
  bool figures;          /* they belong to the right of their column */
  bool chosen;           /* the game marks it, as it does a button */
  bool name;             /* found in the translations; then what it names: */
  PascalThing thing;
  int number;
  uint32_t color;        /* the game's colour for it */
  char latin[kPascalColumns + 1];
} PascalPiece;

enum { kPascalPieces = 12, kPascalLines = 18, kPascalButtons = 6, kPascalMembers = 6, kPascalSigns = 4 };

typedef struct PascalLine {
  int row, y;                 /* row of the game's map, and its scanline */
  const PascalLabel *message; /* a message that begins on this line; it covers message->rows lines.
                                 * Pieces beside it are what stands behind a message of one line. */
  bool covered;               /* by a message that began further up */
  int count;
  PascalPiece piece[kPascalPieces];
} PascalLine;

typedef struct PascalMember {
  bool shown;
  int line_y;
  PascalPiece name, status;
  int hp, most_hp, mp; /* -1 where the game shows dots */
} PascalMember;

enum { kPascalFiles = 2, kPascalPeople = 4 };

/* One of the two files on the page for saving and loading, as far as it is written there. */
typedef struct PascalFile {
  PascalPiece place; /* the terminal; without a name if there is none */
  bool no_data; /* it was asked for and holds nothing */
  int people;
  PascalPiece person[kPascalPeople];
} PascalFile;

/* What the game is still writing, or taking away again, while there is no cursor on it. */
typedef enum PascalComing {
  kPascalComing_Nothing,
  kPascalComing_List,
  kPascalComing_Question, /* with its answers in the same text */
  kPascalComing_Rest,     /* what is left of a list for a moment */
} PascalComing;

/* A window with its frame, in rows and columns of the map. */
typedef struct PascalWindow { int left, top, right, bottom; } PascalWindow;
enum { kPascalWindows = 6 };

typedef struct PascalPage {
  PascalScreen screen;
  PascalComing coming;
  bool framed;                /* `Other`: the game's own frame, such as between two pages */
  bool empty;                 /* and nothing written in it yet */
  int windows;                /* how many windows are open; their lines are in one list */
  PascalWindow window[kPascalWindows]; /* the first of them */
  int left, right;            /* columns inside the widest of them */
  int lines;
  PascalLine line[kPascalLines];
  bool waiting;               /* the arrow that asks for a button is up */
  bool more_above, more_below; /* the arrows of a list that is longer than its window */
  int buttons, chosen;        /* chosen is -1 if none is marked */
  PascalPiece button[kPascalButtons];
  int signs;                  /* writing over the view, such as "STAIRS" */
  PascalPiece sign[kPascalSigns];
  bool party;                 /* the lower half is the list of the party */
  bool party_covered;         /* only its heading is left, under a long list such as a healer's */
  PascalMember member[kPascalMembers];
  /* Else what is there instead, such as the letters for a name. On a status page this is the list
   * laid over the left column: the bag, spells or things to wear. */
  int sheet_lines;
  PascalLine sheet[kPascalLines];
  /* The cursor's bar: which line of which list, and which columns. */
  int cursor_line;            /* in `line`, or -1 */
  bool menu; /* a heading of the game's menus is there: what follows is a list, however short */
  int cursor_member;          /* in `member`, or -1 */
  int cursor_first, cursor_last;
  int cursor_sheet;           /* in `sheet`, or -1 */
  /* A status page. */
  int record;                 /* whose, as an offset from the first */
  /* The page of the files. The question at its top is the only `line`. */
  PascalFile file[kPascalFiles];
  int file_chosen;            /* or -1 */
  int file_answer;            /* 0 yes, 1 no, while the game asks whether to go on, or -1 */
} PascalPage;

/* Reads the page of the current frame. Valid until the next call. Without `english`, pieces have
 * text only where the game writes in letters itself, and messages are in its own characters (ui/cells.h). */
const PascalPage *PascalPage_Read(const PascalLayers *layers, bool english);
/* Copies a page of PascalPage_Read with its texts, so that it outlasts the next call. `src` must not be such a copy. */
void PascalPage_Copy(PascalPage *dst, PascalTextLayer layers_copy[3], const PascalPage *src);
void PascalPage_Forget(void);
