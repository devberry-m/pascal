#include "game/journal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
/* Tests that leave src/ui/script.c out define this, and get words in place of the names. */
#ifndef PASCAL_JOURNAL_WITHOUT_SCRIPT
#include "ui/script.h"
#endif

/* WRAM offsets from $7E0000. */
enum {
  kInCity = 0x0404,    /* 0 in first-person areas */
  kNames = 0x0410,     /* four names of eight characters */
  kMapX = 0x070C,
  kMapY = 0x070D,
  kBag = 0x0780,       /* 30 pairs: item, how many */
  kFlags = 0x07C0,     /* one bit per flag, lowest first */
  kTerminals = 0x07F3, /* one bit per Terminal that was used */
  kScene = 0x0D19,     /* 1 in the last scene */
  kRecords = 0x1000,   /* four people, then twelve demons */
  kVisited = 0x3000,   /* one bit per square, 16 bytes per row, highest bit first */
};

enum { kBagSlots = 30, kPeople = 4, kRecordCount = 16, kRecordSize = 0x60, kMapWidth = 128, kMapHeight = 64 };

/* Within a record. */
enum { kInUse = 0x00, kStatus = 0x02, kLevel = 0x0A, kAlignment = 0x1C, kWorn = 0x42, kWornSlots = 7 };

static uint16_t Read16(int at) { return (uint16_t)(g_ram[at] | g_ram[at + 1] << 8); }

/* ---- The state of the game ---- */

static int Record(int i) { return kRecords + i * kRecordSize; }
static bool Present(int i) { return Read16(Record(i) + kInUse) & 0x8000; }
static bool Flag(int flag) { return g_ram[kFlags + (flag >> 3)] >> (flag & 7) & 1; }

/* The hero has a record and a name from the first question of a new game on. */
static bool InGame(void) { return Present(0) && g_ram[kNames] != 0x00 && g_ram[kNames] != 0xFF; }

static bool HasItem(int item) {
  for (int i = 0; i < kBagSlots; i++)
    if (g_ram[kBag + 2 * i] == item && g_ram[kBag + 2 * i + 1]) return true;
  for (int i = 0; i < kPeople; i++)
    for (int slot = 0; slot < kWornSlots && Present(i); slot++)
      if (Read16(Record(i) + kWorn + 2 * slot) == item) return true; /* an empty slot is $FFFF */
  return false;
}

/* The house of fusion wants a demon that is alive and not cursed, ill or stone. */
static bool HasHealthyDemon(void) {
  enum { kUnfit = 0xF640 };
  for (int i = kPeople; i < kRecordCount; i++)
    if (Present(i) && !(Read16(Record(i) + kStatus) & kUnfit)) return true;
  return false;
}

/* 0 Law, 1 Neutral, 2 Chaos: the bounds the story's own scenes use. */
static int Side(void) {
  const int alignment = g_ram[kRecords + kAlignment];
  return alignment < 0x70 ? 0 : alignment < 0x90 ? 1 : 2;
}

/* The first two went down with the old city. */
static int TerminalsUsed(void) {
  int count = 0;
  for (int i = 2; i < 14; i++) count += Read16(kTerminals) >> i & 1;
  return count;
}

static bool Visited(int x, int y) {
  return g_ram[kVisited + y * (kMapWidth / 8) + x / 8] & 0x80 >> (x & 7);
}

/* ---- The file ---- */

typedef enum TestKind {
  kTest_Flag, kTest_Item, kTest_With, kTest_Side, kTest_Ally, kTest_Level, kTest_Terminals,
  kTest_City, kTest_Inside, kTest_Been, kTest_Over,
} TestKind;

typedef struct Test {
  uint8_t kind;
  bool negated;
  uint8_t value[4]; /* a number, or x, y, or the first and last x and the first and last y */
} Test;

typedef enum LineKind { kLine_Open, kLine_Done, kLine_Title, kLine_Text, kLine_After, kLine_Place,
                       kLineKinds } LineKind;
static const char *const kLineNames[kLineKinds] = {"open", "done", "title", "text", "after", "place"};

typedef struct Line {
  uint8_t kind;
  uint8_t test_count;
  uint16_t first_test;
  const char *text;          /* or, */
  PascalJournalPlace place;  /* for a place */
} Line;

typedef struct Entry {
  const char *id, *chapter;
  bool side;
  int first_line, line_count;
} Entry;

enum { kMaxFile = 64 * 1024, kMaxTests = 1600, kMaxLines = 1400 };
static char s_file[kMaxFile];
static Test s_tests[kMaxTests];
static Line s_lines[kMaxLines];
static Entry s_entries[kPascalJournalMax];
static int s_test_count, s_line_count, s_entry_count;
static int s_row; /* of the file, for complaints */

static bool Complain(const char *what, const char *which) {
  fprintf(stderr, "[pascal] journal.txt, line %d: %s %s\n", s_row, what, which);
  return false;
}

static char *SkipBlanks(char *at) {
  while (*at == ' ' || *at == '\t') at++;
  return at;
}

/* Cuts the next word off. NULL at the end of the line. */
static char *NextWord(char **at) {
  char *word = SkipBlanks(*at), *end = word;
  if (!*word) return NULL;
  while (*end && *end != ' ' && *end != '\t') end++;
  *at = *end ? end + 1 : end;
  *end = 0;
  return word;
}

/* Reads `count` numbers with one of the given marks between each two; each must be at most its limit. */
static bool Numbers(const char *text, const char *marks, const int *limits, uint8_t *out, int count) {
  for (int i = 0; i < count; i++) {
    char *end;
    if (*text < '0' || *text > '9') return false;
    const long number = strtol(text, &end, 10);
    if (number > limits[i]) return false;
    out[i] = (uint8_t)number;
    if (*end != (i + 1 < count ? marks[i] : 0)) return false;
    text = end + 1;
  }
  return true;
}

static bool HexByte(const char *text, uint8_t *out) {
  static const char kDigits[] = "0123456789ABCDEF";
  const char *high = *text ? strchr(kDigits, text[0]) : NULL, *low = high && text[1] ? strchr(kDigits, text[1]) : NULL;
  if (!low || text[2]) return false;
  *out = (uint8_t)((high - kDigits) << 4 | (low - kDigits));
  return true;
}

static bool OneOf(const char *text, const char *const *names, int count, uint8_t *out) {
  for (int i = 0; i < count; i++)
    if (!strcmp(text, names[i])) {
      *out = (uint8_t)i;
      return true;
    }
  return false;
}

static bool ParseTest(char *word, Test *t) {
  static const char *const kWho[] = {"hero", "heroine", "law", "chaos"}, *const kSides[] = {"law", "neutral", "chaos"};
  static const int kSquare[] = {kMapWidth - 1, kMapHeight - 1}, kByte[] = {255},
                   kArea[] = {kMapWidth - 1, kMapWidth - 1, kMapHeight - 1, kMapHeight - 1};
  memset(t, 0, sizeof(*t));
  t->negated = *word == '!';
  if (t->negated) word++;
  char *value = strchr(word, ':');
  if (!value) {
    if (!strcmp(word, "ally")) t->kind = kTest_Ally;
    else if (!strcmp(word, "city")) t->kind = kTest_City;
    else if (!strcmp(word, "over")) t->kind = kTest_Over;
    else if (HexByte(word, t->value)) t->kind = kTest_Flag;
    else return Complain("unknown word", word);
    return true;
  }
  *value++ = 0;
  bool good = false;
  if (!strcmp(word, "item")) {
    t->kind = kTest_Item;
    good = HexByte(value, t->value);
  } else if (!strcmp(word, "with")) {
    t->kind = kTest_With;
    good = OneOf(value, kWho, 4, t->value);
  } else if (!strcmp(word, "side")) {
    t->kind = kTest_Side;
    good = OneOf(value, kSides, 3, t->value);
  } else if (!strcmp(word, "level")) {
    t->kind = kTest_Level;
    good = Numbers(value, "", kByte, t->value, 1);
  } else if (!strcmp(word, "terminals")) {
    t->kind = kTest_Terminals;
    good = Numbers(value, "", kByte, t->value, 1);
  } else if (!strcmp(word, "been")) {
    t->kind = kTest_Been;
    good = Numbers(value, ",", kSquare, t->value, 2);
  } else if (!strcmp(word, "inside")) {
    t->kind = kTest_Inside;
    good = Numbers(value, "-,-", kArea, t->value, 4);
  } else {
    return Complain("unknown word", word);
  }
  return good || Complain("cannot read what follows", word);
}

static bool ParseCondition(char *at, Line *line) {
  line->first_test = (uint16_t)s_test_count;
  line->test_count = 0;
  for (char *word; (word = NextWord(&at)) != NULL; line->test_count++) {
    if (s_test_count >= kMaxTests) return Complain("too many conditions at", word);
    if (!ParseTest(word, &s_tests[s_test_count])) return false;
    s_test_count++;
  }
  return true;
}

static bool AddLine(const Line *line) {
  if (s_line_count >= kMaxLines) return Complain("too many lines", "");
  s_lines[s_line_count++] = *line;
  s_entries[s_entry_count - 1].line_count++;
  return true;
}

static bool ParsePlaces(char *at, Line *line) {
  static const int kInsideLimits[] = {kMapWidth - 1, kMapHeight - 1}, kCityLimits[] = {127, 191};
  char *map = NextWord(&at);
  if (!map) return Complain("a place needs", "city X,Y or inside X,Y");
  for (; map; map = NextWord(&at)) {
    line->place.city = !strcmp(map, "city");
    if (!line->place.city && strcmp(map, "inside")) return Complain("a place is city or inside, not", map);
    const char *square = NextWord(&at);
    uint8_t xy[2];
    if (!square || !Numbers(square, ",", line->place.city ? kCityLimits : kInsideLimits, xy, 2))
      return Complain("cannot read the square after", map);
    line->place.x = xy[0];
    line->place.y = xy[1];
    if (!AddLine(line)) return false;
  }
  return true;
}

/* One line of the file, which it may cut into pieces. */
static bool ParseLine(char *at, const char **chapter) {
  static const char *const kStarts[] = {"chapter", "main", "side"};
  uint8_t kind;
  char *word = NextWord(&at);
  if (!word || *word == '#') return true;
  at = SkipBlanks(at);
  if (OneOf(word, kStarts, 3, &kind)) {
    if (!*at) return Complain("nothing follows", word);
    if (!kind) {
      *chapter = at;
      return true;
    }
    if (s_entry_count >= kPascalJournalMax) return Complain("too many entries at", at);
    s_entries[s_entry_count++] = (Entry){at, *chapter, kind == 2, s_line_count, 0};
    return true;
  }
  if (!OneOf(word, kLineNames, kLineKinds, &kind)) return Complain("unknown word", word);
  if (!s_entry_count) return Complain("this belongs to an entry:", word);
  Line line = {.kind = kind, .text = ""};
  if (kind == kLine_Open || kind == kLine_Done) return ParseCondition(at, &line) && AddLine(&line);
  if (*at == '[') {
    char *end = strchr(at, ']');
    if (!end) return Complain("no ] after", word);
    *end = 0;
    if (!ParseCondition(at + 1, &line)) return false;
    at = SkipBlanks(end + 1);
  }
  if (!*at) return Complain("nothing follows", word);
  if (kind == kLine_Place) return ParsePlaces(at, &line);
  line.text = at;
  return AddLine(&line);
}

static bool HasLine(const Entry *entry, LineKind kind) {
  for (int i = 0; i < entry->line_count; i++)
    if (s_lines[entry->first_line + i].kind == kind) return true;
  return false;
}

bool PascalJournal_Load(void) {
  static bool loaded;
  static const char kPath[] = "translations/en/journal.txt";
  if (loaded) return s_entry_count > 0;
  loaded = true;
  FILE *f = fopen(kPath, "r");
  if (!f) {
    fprintf(stderr, "[pascal] %s is missing\n", kPath);
    return false;
  }
  const size_t size = fread(s_file, 1, sizeof(s_file) - 1, f);
  if (size == sizeof(s_file) - 1) fprintf(stderr, "[pascal] %s is too long; its end is left out\n", kPath);
  fclose(f);
  s_file[size] = 0;
  const char *chapter = "";
  char *next;
  for (char *at = s_file; at; at = next) {
    next = strchr(at, '\n');
    if (next) *next++ = 0;
    char *end = at + strlen(at);
    while (end > at && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
    s_row++;
    ParseLine(at, &chapter); /* a bad line is reported and left out */
  }
  for (int i = 0; i < s_entry_count; i++)
    for (int kind = kLine_Open; kind <= kLine_Text; kind++)
      if (kind != kLine_Done && !HasLine(&s_entries[i], (LineKind)kind))
        fprintf(stderr, "[pascal] journal.txt: %s has no `%s`\n", s_entries[i].id, kLineNames[kind]);
  return s_entry_count > 0;
}

/* ---- Answers ---- */

static bool Holds(const Test *t) {
  const uint8_t *v = t->value;
  const bool in_city = g_ram[kInCity] != 0;
  const int x = g_ram[kMapX], y = g_ram[kMapY];
  switch (t->kind) {
    case kTest_Flag: return Flag(v[0]);
    case kTest_Item: return HasItem(v[0]);
    case kTest_With: return Present(v[0]);
    case kTest_Side: return Side() == v[0];
    case kTest_Ally: return HasHealthyDemon();
    case kTest_Level: return g_ram[kRecords + kLevel] >= v[0];
    case kTest_Terminals: return TerminalsUsed() >= v[0];
    case kTest_City: return in_city;
    case kTest_Inside: return !in_city && x >= v[0] && x <= v[1] && y >= v[2] && y <= v[3];
    case kTest_Been: return Visited(v[0], v[1]);
    case kTest_Over: return g_ram[kScene] == 1;
  }
  return false;
}

static bool LineHolds(const Line *line) {
  for (int i = 0; i < line->test_count; i++) {
    const Test *t = &s_tests[line->first_test + i];
    if (Holds(t) == t->negated) return false;
  }
  return true;
}

static const Line *FirstLine(const Entry *entry, LineKind kind) {
  for (int i = 0; i < entry->line_count; i++) {
    const Line *line = &s_lines[entry->first_line + i];
    if (line->kind == kind && LineHolds(line)) return line;
  }
  return NULL;
}

/* A name as the player gave it. Before that, a word that fits the sentence. */
static void PersonName(int person, bool english, char *out, size_t size) {
  static const char *const kNobody[kPeople] = {"you", "the girl", "your friend", "your other friend"};
  const uint8_t *name = &g_ram[kNames + 8 * person];
  snprintf(out, size, "%s", kNobody[person]);
#ifndef PASCAL_JOURNAL_WITHOUT_SCRIPT
  if (*name == 0x00 || *name == 0xFF) return;
  if (english) PascalScript_Name(name, out, size);
  else PascalScript_OriginalName(name, out, size);
#else
  (void)name, (void)english;
#endif
}

/* Puts in what stands in braces. Anything unknown stays as it is, so that a typing mistake can be seen. */
static void Expand(const char *text, bool english, char *out, size_t size) {
  static const char *const kInserts[] = {"{hero}", "{heroine}", "{law}", "{chaos}", "{terminals}"};
  size_t n = 0;
  while (*text && n + 1 < size) {
    int insert = 0;
    while (insert < 5 && strncmp(text, kInserts[insert], strlen(kInserts[insert]))) insert++;
    if (*text != '{' || insert == 5) {
      out[n++] = *text++;
      continue;
    }
    char value[64];
    if (insert < kPeople) PersonName(insert, english, value, sizeof(value));
    else snprintf(value, sizeof(value), "%d", TerminalsUsed());
    for (const char *c = value; *c && n + 1 < size; c++) out[n++] = *c;
    text += strlen(kInserts[insert]);
  }
  out[n] = 0;
}

typedef enum Standing { kStanding_Hidden, kStanding_Open, kStanding_Done } Standing;

static Standing StandingOf(const Entry *entry) {
  return FirstLine(entry, kLine_Done) ? kStanding_Done : FirstLine(entry, kLine_Open) ? kStanding_Open
      : kStanding_Hidden;
}

/* How long the first sentence is, without its period. */
static int FirstSentence(const char *text) {
  int n = 0;
  while (text[n] && !(text[n] == '.' && (text[n + 1] == ' ' || !text[n + 1]))) n++;
  return n;
}

static void Describe(const Entry *entry, bool done, bool english, PascalJournalEntry *out) {
  memset(out, 0, sizeof(*out));
  out->id = entry->id;
  out->chapter = entry->chapter;
  out->side = entry->side;
  out->done = done;
  const Line *title = FirstLine(entry, kLine_Title), *text = done ? FirstLine(entry, kLine_After) : NULL;
  if (!text) text = FirstLine(entry, kLine_Text);
  Expand(title ? title->text : "", english, out->title, sizeof(out->title));
  Expand(text ? text->text : "", english, out->text, sizeof(out->text));
  /* Cut before the names go in: a player may have put a period into one. */
  char first[sizeof(out->text)] = "";
  if (text) snprintf(first, sizeof(first), "%.*s", FirstSentence(text->text), text->text);
  Expand(first, english, out->goal, sizeof(out->goal));
  for (int i = 0; i < entry->line_count && !done; i++) {
    const Line *line = &s_lines[entry->first_line + i];
    if (line->kind == kLine_Place && out->place_count < kPascalJournalPlaces && LineHolds(line))
      out->places[out->place_count++] = line->place;
  }
}

/* The first entry of the main story that is open, or -1. */
static int CurrentEntry(void) {
  for (int i = 0; i < s_entry_count; i++)
    if (!s_entries[i].side && StandingOf(&s_entries[i]) == kStanding_Open) return i;
  return -1;
}

int PascalJournal_Read(PascalJournalEntry *entries, int max, bool english) {
  if (!PascalJournal_Load() || !InGame()) return 0;
  const int current = CurrentEntry();
  int count = 0;
  for (int i = 0; i < s_entry_count && count < max; i++) {
    const Standing standing = StandingOf(&s_entries[i]);
    if (standing == kStanding_Hidden) continue;
    Describe(&s_entries[i], standing == kStanding_Done, english, &entries[count]);
    entries[count++].current = i == current;
  }
  return count;
}

const PascalJournalEntry *PascalJournal_Current(void) {
  static PascalJournalEntry entry;
  if (!PascalJournal_Load() || !InGame()) return NULL;
  const int current = CurrentEntry();
  if (current < 0) return NULL;
  Describe(&s_entries[current], false, g_pascal_config.english, &entry);
  entry.current = true;
  return &entry;
}
