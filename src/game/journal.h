#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The journal: what the player has done and what to do next. The conditions and the text are in
 * translations/en/journal.txt, which explains its own format; this module compares them with the running game.
 * It keeps no history: every answer comes from the game's memory as it is now, so any save works, and nothing here
 * changes that memory. Safe on any frame. Everything is empty while no game is running. */

enum { kPascalJournalMax = 128, kPascalJournalPlaces = 8 };

typedef struct PascalJournalPlace {
  bool city;    /* on the city map; otherwise on the first-person map */
  uint8_t x, y; /* as in PascalGameState */
} PascalJournalPlace;

typedef struct PascalJournalEntry {
  const char *id;      /* for tests; not for players */
  const char *chapter;
  char title[64];
  char text[400];      /* for a finished entry, what came of it */
  char goal[200];      /* the first sentence of `text`, which says what to do, without its period */
  bool done;
  bool side;           /* can be left undone */
  bool current;        /* the one goal to show when there is room for only one */
  /* Where to go: usually the entrance on the city map, then the square inside. Several goals can be
   * open at once. A finished entry has none. */
  PascalJournalPlace places[kPascalJournalPlaces];
  int place_count;
} PascalJournalEntry;

/* Reads the file, once. The others do it by themselves. False if it is missing or has no entries. */
bool PascalJournal_Load(void);
/* The entries that are open or done, in the order of the story. Returns how many, at most max. The names the player
 * gave are in letters if `english`, otherwise as the game writes them. */
int PascalJournal_Read(PascalJournalEntry *entries, int max, bool english);
/* The goal of the moment, or NULL. Valid until the next call. */
const PascalJournalEntry *PascalJournal_Current(void);
