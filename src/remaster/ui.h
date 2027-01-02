#pragma once
#include "game/alignment.h"
#include "game/items.h"
#include "patches/game_state.h"
#include "patches/tap.h"
#include "remaster/icons.h"
#include "remaster/page.h"
#include "remaster/paint.h"

/* The parts of the remaster layout. Each draws one thing from what the game shows and holds
 * in memory; none keeps anything the game would need to know about. */

typedef struct PascalFrame {
  PascalPaint paint;
  const PascalPage *page;
  PascalGameState state;
  /* Where things go, in units. */
  float margin;
  float pixel_aspect;                   /* of the game's pixels, by the display setting */
  float view_x, view_y, view_w, view_h; /* the game's view */
  float bar_y;                          /* the party below it, down to the strip */
  float strip_y, strip_h;               /* money and the like at the very bottom */
} PascalFrame;

/* skin.c: the look. Colours follow the high contrast setting. */
uint32_t PascalTheme_Edge(void);
uint32_t PascalTheme_Text(void);
uint32_t PascalTheme_Dim(void);
/* For a row of a list: small print has to stand out from the bar under the cursor. */
uint32_t PascalTheme_RowInk(bool chosen, uint32_t color);
uint32_t PascalTheme_Gold(void);
uint32_t PascalTheme_Good(void);
uint32_t PascalTheme_Bad(void);
uint32_t PascalTheme_Law(void);
uint32_t PascalTheme_Neutral(void);
uint32_t PascalTheme_Chaos(void);
uint32_t PascalTheme_Alignment(PascalAlignment alignment);

/* What a box is for, which decides how it looks: a window over the picture, glass that
 * the picture shows through, a part of a page, a button with or without the cursor, a small label. */
typedef enum PascalBox { kPascalBox_Window, kPascalBox_Glass, kPascalBox_Inset, kPascalBox_Button, kPascalBox_Chosen,
                         kPascalBox_Tag } PascalBox;
/* An edge other than PascalTheme_Edge marks the box; a label can go without one. */
void PascalUi_Box(PascalPaint *p, PascalBox kind, float x, float y, float w, float h, uint32_t edge);
/* The bar under the cursor. */
void PascalUi_Cursor(PascalPaint *p, float x, float y, float w, float h);
/* `part` of it filled, on a dark track. */
void PascalUi_Gauge(PascalPaint *p, float x, float y, float w, float h, float part, uint32_t from, uint32_t to);
void PascalUi_AlignmentScale(PascalPaint *p, float x, float y, float w, float h, float neutral, float chaos);
void PascalUi_Ground(PascalPaint *p, float x, float y, float w, float h);
void PascalUi_Header(PascalPaint *p, float h);
/* The line between the game's picture and what is beside or below it. */
void PascalUi_Sill(PascalPaint *p, float x, float y, float w, float h);

/* A piece in letters, or in the game's own characters if it has none. Returns its width. */
float PascalUi_Piece(PascalPaint *p, const PascalPiece *piece, PascalFace face, float size, float x, float y,
                     float most,
                     PascalAlign align, uint32_t color);

/* What the game itself has a name for is called as in the language that is on: in Japanese by the game's own characters.
 * Only the words that are Pascal's are always English. NULL if there is no such thing. */
const char *PascalUi_NameOf(PascalThing thing, int number); /* names.c, as are the next five */
void PascalUi_PersonName(const uint8_t *name, char *out, size_t size);
const char *PascalUi_HumanName(void);
const char *PascalUi_DogName(void);
const char *PascalUi_SideName(PascalLeaning side);
/* The same text with the sides' names in it as the game has them, for drawing; the voice stays English. Up to four
 * such texts can be in use at a time. */
const char *PascalUi_WithSides(const char *text);

/* A part of a canvas that can be tapped, and what for. `at_once`: the choice is made, not only looked at. */
typedef struct PascalTapArea { float x, y, w, h; PascalTap tap; bool at_once; } PascalTapArea;

void PascalUi_Party(PascalFrame *f);    /* cards.c */
void PascalUi_PartyMoved(void);   /* someone joined or left behind the back of the game's own list */
void PascalUi_PartyHealed(const PascalPage *page); /* the figures on the game's own list are out of date now */
void PascalUi_PartyColumn(PascalFrame *f, float x, float y, float w, float h);
void PascalUi_City(PascalFrame *f, const PascalLayers *layers); /* city.c: a page of its own */
/* The city by itself, as large as the game's picture, and the part of it that is good to show. */
void PascalUi_CityScene(const PascalLayers *layers, uint32_t *out);
void PascalUi_CityPart(int *left, int *top, int *right, int *bottom);
void PascalUi_Strip(PascalFrame *f);    /* hud.c, as are the next three */
float PascalUi_Place(PascalFrame *f, float x, float y, float w); /* returns the height */
float PascalUi_PlaceBand(PascalFrame *f, float x, float y, float w); /* the same, low and wide */
void PascalUi_Buttons(PascalFrame *f);
/* What a button of the first menu of a battle does to the alignment, in tenths: what winning and talking would. */
int PascalUi_ButtonEffect(const PascalPage *page, int button);
/* Where the buttons begin that reach down to `y`; past the right edge if none does. */
float PascalUi_ButtonsLeft(const PascalFrame *f, float y);
void PascalUi_Signs(PascalFrame *f);
/* Whether somebody asks something and waits for one of a few answers in words. */
bool PascalUi_Asking(const PascalFrame *f);
void PascalUi_Windows(PascalFrame *f);  /* windows.c, as is the next */
void PascalUi_Sheet(PascalFrame *f);
/* The list that is open, or the answers to a question, for a screen of its own. The first call reads it for the
 * others. Drawing fills in what can be tapped and returns how much that is. */
bool PascalUi_OpenList(PascalFrame *f, float *w, float *h);
int PascalUi_DrawOpenList(PascalFrame *f, float x, float bottom, PascalTapArea *areas, int most);
/* About the row under the cursor. Returns the height; draws nothing if `paint` is false. */
float PascalUi_OpenListDetails(PascalFrame *f, float x, float y, float w, bool paint);
/* fight.c: the enemies below `y` on the left, and the choice that is open. */
void PascalUi_Foes(PascalFrame *f, float y);
void PascalUi_Command(PascalFrame *f);
/* The same on a page of their own, as wide as asked for. Return the height; draw nothing if `paint` is false. */
float PascalUi_FoesPage(PascalFrame *f, float x, float y, float w, bool brief, bool paint);
float PascalUi_CommandBox(PascalFrame *f, float x, float y, float w, bool paint);
/* What the attack under the cursor would do. Returns the height; draws nothing if `paint` is false. */
float PascalUi_Forecast(PascalPaint *p, float x, float y, float w, bool paint);
void PascalUi_Replies(PascalPaint *p, float right, float y, float row, int rows, float *used);
void PascalUi_Status(PascalFrame *f);   /* status.c: a page of its own */
/* Over the list of whom to check: whether it shows the party or the reserves, and what turns it. */
void PascalUi_ListPages(PascalPaint *p, float x, float y);
void PascalUi_Files(PascalFrame *f);    /* files.c: a page of its own */
/* The moon as it looks: 0 is new, 8 full. */
void PascalUi_MoonText(int phase, char *text, size_t size);
void PascalUi_Minimap(PascalFrame *f);  /* map.c */
/* The lists of the fusion house, as a page of their own. False if none is open. */
bool PascalUi_Fusion(PascalFrame *f);  /* fuse.c */
/* A demon as its kind is. How it takes attacks is left open where the player does not know, unless `all`. Returns the
 * height. */
float PascalUi_DemonSheet(PascalPaint *p, int number, bool boss, bool all, float x, float y, float w); /* demon.c */
/* The same with its picture at the right. */
float PascalUi_DemonPage(PascalPaint *p, int demon, bool all, float x, float y, float w); /* book.c */
/* Whether the player knows how it takes that kind of attack: from having had the demon, or from having tried. */
bool PascalUi_TakesKnown(int number, bool boss, PascalKind kind);
/* The same by the player's own doing alone, whatever the settings tell. */
bool PascalUi_WasTried(int number, bool boss, PascalKind kind);
/* How it takes the kinds of attacks, in lines of one size, `label` wide before the words. `brief` leaves out what is
 * only resisted. Returns the height. */
typedef struct PascalTakes { int number; bool boss, all, brief; } PascalTakes;
float PascalUi_Takes(PascalPaint *p, const PascalTakes *t, float size, float label, float x, float y, float w,
                     bool paint);

/* notice.c: a line at the top of the picture for a few seconds, and changes of the alignment. */
void PascalUi_Notices(PascalFrame *f);
/* After a loaded state or a restart: the next alignment is not a change. */
void PascalUi_ForgetAlignment(void);
void PascalUi_ForgetWindows(void);
void PascalUi_ForgetParty(void);
void PascalUi_ForgetFusion(void);
void PascalUi_ForgetFight(void);
void PascalUi_Notify(const char *text, uint32_t color);
/* Keeps a notice up for as long as this is called every frame; it gives way to others. */
void PascalUi_NotifyWhile(const char *text, uint32_t color);
/* Such as "Law +5" or "Toward Chaos?", by the player's setting. In tenths, as game/alignment.h has them. */
void PascalUi_ChangeText(int tenths, bool certain, char *out, size_t size);
uint32_t PascalUi_ChangeColor(int tenths);
/* A small label that ends at `right`. Returns its width. */
float PascalUi_Chip(PascalPaint *p, float right, float y, uint32_t color, const char *text);

/* trophy.c: `over` is the part of its time that has passed. */
struct PascalToast;
void PascalUi_Toast(PascalPaint *p, const struct PascalToast *toast, float over);
int PascalUi_ToastEnd(void); /* its lower edge */
void PascalUi_Cup(PascalPaint *p, float x, float y, float size, uint32_t color);

/* Law on the left, chaos on the right, a mark for the value from 0 to 255. */
void PascalUi_AlignmentGauge(PascalPaint *p, float x, float y, float w, float h, int value);
/* What is known of a thing: its name, a sentence and a line of facts. Returns the height; draws
 * nothing if `paint` is false. */
float PascalUi_Details(PascalPaint *p, PascalThing thing, int number, float x, float y, float w, bool paint);
