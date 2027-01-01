#include "ui/script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game_rtl.h"
#include "script/app_text.h"
#include "script/pages.h"
#include "script/patch_file.h"
#include "script/patch_text.h"
#include "ui/cells.h"

/* WRAM offsets from $7E0000. */
enum {
  kTextPointer = 0x00C0, /* 24-bit; where the game is reading its script */
  kPersonNames = 0x0410, /* four names of eight characters */
};

/* Things the game writes into a line at run time. */
enum {
  kInsert = 0x4000, /* added to these in a pattern */
  kHero = 0, kHeroine, kLaw, kChaos, kWho, kParty, kDemon, kItem, kSkill, kClass,
  kPlace, kDrink, kNumber, kMag, kAsk, kInsertCount,
  kNewLine = 0x00FF,
};
static const char *const kInsertNames[] = {
  "hero", "heroine", "law", "chaos", "who", "party", "demon", "item", "skill", "class",
  "place", "drink", "number", "mag", "ask"};

enum { kDemonTable, kBossTable, kClassTable, kSkillTable, kItemTable, kDrinkTable, kPlaceTable };
static const struct Table {
  const char *name;
  uint32_t pointers;
  int count;
} kTables[] = {
  {"demon", 0x09F1BD, 256}, {"boss", 0x09F3BD, 54}, {"class", 0x09F429, 39},
  {"skill", 0x09F477, 128}, {"item", 0x09F577, 256}, {"drink", 0x09F782, 9},
  {"terminal", 0x08FF9B, 19}, {"choice", 0x09FD7C, 38}, {"talk", 0x09FEF1, 49},
  {"fusion", 0x08FF89, 9}, {"shop", 0x08FFC1, 8},
};
enum { kTableCount = sizeof(kTables) / sizeof(kTables[0]), kOtherTable = kTableCount };

typedef struct Name {
  char key[48];         /* as in translations/en */
  int table, entry, length;
  bool unmarked;        /* the game adds the voicing marks from elsewhere */
  uint32_t at;          /* the string, or for a table the pointer to it */
  uint16_t *cells;
  char *original;       /* the cells as text, once somebody asks */
  const char *english[kPascalScriptCount], *brief; /* the brief one is our own */
} Name;

typedef struct Piece {
  uint32_t address, end;
  int length;           /* pattern length */
  bool open;            /* more text may follow in its last row */
  uint16_t *pattern;
  const char *english[kPascalScriptCount]; /* \f between pages */
  int page, seen;       /* the page shown, and the last frame that showed it whole */
  int hold;             /* the game goes on by itself after so many frames, or 0 */
} Piece;

enum { kMaxPictures = 4 };
static struct { uint32_t address; const char *english; } s_pictures[kMaxPictures];
static int s_picture_count;
static struct { char original[kPascalSignSize]; const char *english[kPascalScriptCount]; } s_signs[kPascalSignCount];
static Name *s_names;
static Piece *s_pieces;
static int s_name_count, s_piece_count;
static PascalScript s_script;

static const char *English(const char *const *by_script) {
  return by_script[s_script] ? by_script[s_script] : by_script[kPascalScript_Own];
}

static const char *Brief(const Name *name) { return English(name->english) == name->english[0] ? name->brief : NULL; }

static uint8_t Rom(uint32_t address) { return *RomPtr(address); }
static uint32_t RomPointer(uint32_t at) {
  return (at & 0xFF0000) | Rom(at) | Rom(at + 1) << 8;
}

/* A character code as the tile and mark the game draws for it. */
static uint16_t Cell(uint8_t code) {
  enum { kVoiced = 0x9E00, kHalfVoiced = 0x9F00 };
  static const uint8_t kHiragana[] = {
    0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
    0x3E, 0x3F, 0x40, 0x41, 0x42, 0x3E, 0x3F, 0x40, 0x41, 0x42};
  if (code == 0) return kPascalBlank;
  if (code < 0x9C || code >= kPascalBlank) return code;
  if (code == 0xCE) return 0x5F | kVoiced;
  int row = code - 0x9C, katakana = row >= 25;
  if (katakana) row -= 25;
  return (uint16_t)((kHiragana[row] + (katakana ? 0x38 : 0)) | (row < 20 ? kVoiced : kHalfVoiced));
}

/* ---- Patterns ---- */

enum { kMaxPattern = 512 };
typedef struct Pattern {
  uint16_t cells[kMaxPattern + 1]; /* Tidy ends the last line as well */
  int length;
} Pattern;

static void Append(Pattern *p, int cell) {
  if (p->length < kMaxPattern) p->cells[p->length++] = (uint16_t)cell;
}

/* Demon talk, in most of bank $0A, has a command set of its own. */
static bool IsTalk(uint32_t address) { return address >= 0x0A8000 && address < 0x0AEF00; }

/* So have the endings, and the credits after them. */
/* The endings and the credits. */
static bool IsEnding(uint32_t address) { return address >> 16 == 0x1A; }

static int EndingArguments(uint32_t at) {
  enum { kCredits = 0x1AF802 };
  switch (Rom(at)) {
    case 0xD6: case 0xE6: return 4;
    case 0xD7: case 0xE1: case 0xEA: return 1;
    case 0xD0: case 0xD1: return at < kCredits;
    default: return 0;
  }
}

static int InsertFor(uint8_t code, uint8_t argument, bool talk) {
  if (talk) switch (code) {
    case 0xEC: return kItem;
    case 0xED: return kDemon;
    case 0xEE: return kClass;
    case 0xF4: return kNumber;
    case 0xF6: return kAsk;
    case 0xF8: return kHero;
    default: return -1;
  }
  switch (code) {
    case 0xE8: case 0xF5: return kDemon;
    case 0xEC: return kWho;
    case 0xED: return kHeroine;
    case 0xEE: return kLaw;
    case 0xEF: return kChaos;
    case 0xF0: return kHero;
    case 0xF1: return kParty;
    case 0xF3: return kItem;
    case 0xF4: return kSkill;
    case 0xF6: return kClass;
    case 0xFB: return kNumber;
    case 0xFE:
      switch (argument) {
        case 0x19: case 0x74: return kPlace;
        case 0x43: return kNumber;
        case 0x4D: return kDrink;
        case 0x66: return kMag;
      }
  }
  return -1;
}

/* Bytes after a command that may stand in the middle of a piece. */
static int Arguments(uint32_t at, bool talk) {
  const uint8_t code = Rom(at), next = Rom(at + 1);
  if (IsEnding(at)) return EndingArguments(at);
  if (talk) return code == 0xF7 || code == 0xFB ? 2
                 : code == 0xE5 || code == 0xE6 || code == 0xEA || code == 0xDF || code == 0xE1;
  switch (code) {
    case 0xD0: case 0xD1: case 0xD5: case 0xE0: case 0xE1: case 0xE4: case 0xE7: case 0xFD: return 1;
    case 0xE5: return 2;
    case 0xDA: case 0xDC: return 3;
    case 0xDE: case 0xEB: return 4;
    case 0xD6: return Rom(at + 2) ? 4 : 2;
    case 0xD7: return next >= 0x80 && next < 0xFF ? 2 : 1;
    case 0xFE:
      switch (next) {
        case 0x19: case 0x28: case 0x43: case 0x4D: case 0x66: case 0x74: return 1;
        case 0x45: return 3;
        default: return 2;
      }
    default: return 0;
  }
}

/* Reads script bytes from `at` up to `end`, or up to an end code if it is 0. */
static void ReadPattern(Pattern *p, uint32_t at, uint32_t end, bool talk, int depth) {
  while (end ? at < end : Rom(at) != 0xFF) {
    const uint8_t code = Rom(at);
    const int insert = InsertFor(code, Rom(at + 1), talk);
    if (code < 0xD0) {
      Append(p, Cell(code));
    } else if (insert >= 0) {
      Append(p, kInsert | insert);
    } else if (code == (talk ? 0xEB : 0xF2)) { /* a common phrase */
      const uint32_t group = RomPointer(talk ? 0x0A8000 : 0x088000);
      if (depth < 4) ReadPattern(p, RomPointer(group + 2 * Rom(at + 1)), 0, talk, depth + 1);
      at++;
    } else if (code == (talk ? 0xF0 : 0xF9)) {
      Append(p, kNewLine);
    }
    if (code >= 0xD0) at += Arguments(at, talk);
    at++;
  }
}

/* Drops blanks at both ends of every line, and empty lines. */
static void Tidy(Pattern *p) {
  int out = 0, line = 0;
  for (int i = 0; i <= p->length; i++) {
    const uint16_t cell = i < p->length ? p->cells[i] : kNewLine;
    if (cell == kNewLine) {
      while (out > line && p->cells[out - 1] == kPascalBlank) out--;
      if (out > line) p->cells[out++] = kNewLine, line = out;
    } else if (cell != kPascalBlank || out > line) {
      p->cells[out++] = cell;
    }
  }
  p->length = out ? out - 1 : 0;
}

/* ---- Loading ---- */

static char *Copy(const void *data, size_t size) {
  char *copy = malloc(size);
  if (copy) memcpy(copy, data, size);
  return copy;
}

/* A name may have a shorter form after a bar. */
static void SetEnglish(Name *name, const char *key, const char *english) {
  snprintf(name->key, sizeof(name->key), "%s", key);
  char *text = Copy(english, strlen(english) + 1), *bar = text ? strchr(text, '|') : NULL;
  if (bar) *bar = 0;
  name->english[kPascalScript_Own] = text;
  name->brief = bar ? bar + 1 : NULL;
}

/* `step` is 2 for the few strings kept as 16-bit tile numbers. */
static void AddName(const char *key, int table, int entry, uint32_t from, int length, int step, const char *english) {
  const uint32_t at = table == kOtherTable ? from : RomPointer(from);
  Pattern p = {.length = 0};
  /* Prices follow some choices after a gap; they need no translation. */
  for (int i = 0; i < length && Rom(at + i) != 0xFF; i += step) {
    if (p.length && Rom(at + i) == kPascalBlank && Rom(at + i + step) == kPascalBlank) break;
    Append(&p, Cell(Rom(at + i)));
  }
  Tidy(&p);
  if (!p.length) return;
  Name *name = &s_names[s_name_count++];
  *name = (Name){.table = table, .entry = entry, .length = p.length, .at = step == 1 ? from : 0,
                 .cells = (uint16_t *)Copy(p.cells, p.length * 2)};
  SetEnglish(name, key, english);
}

/* `parts` is address.length, or several joined by +. */
static void AddUnmarked(const char *key, const char *english) {
  const char *parts = strchr(key, '.') + 1;
  Pattern p = {.length = 0};
  unsigned at, length;
  for (const char *s = parts; s && sscanf(s, "%6x.%x", &at, &length) == 2; s = strchr(s, '+') ? strchr(s, '+') + 1
       : NULL)
    for (unsigned i = 0; i < length && p.length < kMaxPattern; i++) Append(&p, Rom(at + i));
  /* The headings of the status screen are single words, cut to four letters in the fan translations. */
  enum { kSentence = 16 };
  const uint32_t from = p.length >= kSentence && !strchr(parts, '+') ? (uint32_t)strtoul(parts, NULL, 16) : 0;
  s_names[s_name_count] = (Name){.table = kOtherTable, .length = p.length, .unmarked = true, .at = from,
                                 .cells = (uint16_t *)Copy(p.cells, p.length * 2)};
  SetEnglish(&s_names[s_name_count++], key, english);
}

static void AddPiece(uint32_t at, uint32_t length, const char *english) {
  enum { kLongest = 0x1000 }; /* anything above is a damaged key */
  if (length > kLongest) return;
  const bool talk = IsTalk(at);
  Pattern p = {.length = 0};
  ReadPattern(&p, at, at + length, talk, 0);
  const uint8_t after = Rom(at + length);
  const bool closed = IsEnding(at) || (talk ? after == 0xF3 || after == 0xF1 || after == 0xEF || after == 0xF2
                           : after == 0xFC || after == 0xFA || after == 0xF8 || after == 0xD8 || after == 0xD4);
  const bool open = !closed && p.length && p.cells[p.length - 1] != kNewLine;
  Tidy(&p);
  if (!p.length) return;
  s_pieces[s_piece_count++] = (Piece){.address = at, .end = at + length, .length = p.length, .open = open,
                                      .pattern = (uint16_t *)Copy(p.cells, p.length * 2),
                                      .english = {Copy(english, strlen(english) + 1)}};
}

static void AddLine(char *line) {
  line[strcspn(line, "\r\n")] = 0;
  char *english = strchr(line, ' ');
  if (line[0] == '#' || !english) return;
  *english++ = 0;
  unsigned at, length;
  int used = 0;
  if (sscanf(line, "%6x.%x%n", &at, &length, &used) == 2 && !line[used]) AddPiece(at, length, english);
  else if (sscanf(line, "text.%6x.%x", &at, &length) == 2) AddName(line, kOtherTable, 0, at, length, 1, english);
  else if (sscanf(line, "wide.%6x.%x", &at, &length) == 2) AddName(line, kOtherTable, 0, at, length, 2, english);
  else if (sscanf(line, "picture.%6x", &at) == 1 && s_picture_count < kMaxPictures) {
    s_pictures[s_picture_count].address = at;
    s_pictures[s_picture_count++].english = Copy(english, strlen(english) + 1);
  }
  else if (sscanf(line, "door.%2x", &at) == 1 && at < kPascalSignCount)
    s_signs[at].english[kPascalScript_Own] = Copy(english, strlen(english) + 1);
  else if (!strncmp(line, "unmarked.", 9)) AddUnmarked(line, english);
  else for (int i = 0; i < kTableCount; i++) {
    const size_t size = strlen(kTables[i].name);
    if (strncmp(line, kTables[i].name, size) || line[size] != '.') continue;
    const int entry = (int)strtol(line + size + 1, NULL, 16);
    if (entry >= 0 && entry < kTables[i].count)
      AddName(line, i, entry, kTables[i].pointers + 2 * (uint32_t)entry, 40, 1, english);
  }
}

/* ---- Other translations ---- */

static bool s_has[kPascalScriptCount] = {true};
static bool s_has_pages[kPascalScriptCount], s_paging;
static unsigned s_version;

static int ComparePieces(const void *a, const void *b) {
  const PascalPatchPiece *x = a, *y = b;
  return x->address != y->address ? (x->address > y->address) - (x->address < y->address)
                                  : (x->length > y->length) - (x->length < y->length);
}

/* The places of all pieces in order, with the boxes they are shown in; their number is s_piece_count. */
static PascalPatchPiece *SortedPieces(void) {
  PascalPatchPiece *pieces = calloc((size_t)s_piece_count + 1, sizeof(*pieces));
  for (int i = 0; pieces && i < s_piece_count; i++)
    pieces[i] = (PascalPatchPiece){.address = s_pieces[i].address, .length = s_pieces[i].end - s_pieces[i].address};
  if (!pieces || !PascalPatch_Stock()) return free(pieces), NULL;
  qsort(pieces, (size_t)s_piece_count, sizeof(*pieces), ComparePieces);
  PascalPatchText_Boxes(PascalPatch_Stock(), pieces, s_piece_count);
  return pieces;
}

static PascalPatchPiece *FindPiece(PascalPatchPiece *pieces, uint32_t address, uint32_t length) {
  const PascalPatchPiece key = {.address = address, .length = length};
  return bsearch(&key, pieces, (size_t)s_piece_count, sizeof(*pieces), ComparePieces);
}

/* Takes over the English of all pieces. */
static void Adopt(PascalScript script, PascalPatchPiece *pieces) {
  PascalPatchText_Share(PascalPatch_Stock(), pieces, s_piece_count);
  for (int i = 0; i < s_piece_count; i++) {
    const PascalPatchPiece *found = FindPiece(pieces, s_pieces[i].address, s_pieces[i].end - s_pieces[i].address);
    const char *english = found ? found->english : NULL;
    s_pieces[i].english[script] = english;
    s_has_pages[script] |= english && strchr(english, '\f');
  }
  s_has[script] = true;
}

static void ReadPatch(PascalScript script, const uint8_t *image) {
  PascalPatchPiece *pieces = image ? SortedPieces() : NULL;
  if (!pieces) return;
  PascalPatchText_Read(PascalPatch_Stock(), image, pieces, s_piece_count);
  Adopt(script, pieces);
  free(pieces);
  for (int i = 0; i < s_name_count; i++) {
    Name *name = &s_names[i];
    if (name->at) name->english[script] = name->table == kOtherTable ? PascalPatchText_Line(image, name->at)
                                                                     : PascalPatchText_Name(image, name->at);
  }
  for (int i = 0; i < kPascalSignCount; i++) {
    char sign[kPascalSignSize];
    s_signs[i].english[script] = PascalPatchText_Sign(image, i, sign) ? Copy(sign, sizeof(sign)) : s_signs[i].original;
  }
}

static PascalPatchPiece *s_boxes; /* while the app is read */

static void TakeFromApp(const char *key, char *const *page, int count) {
  unsigned at, length;
  int used = 0;
  if (sscanf(key, "%6x.%x%n", &at, &length, &used) == 2 && !key[used]) {
    PascalPatchPiece *box = FindPiece(s_boxes, at, length);
    if (box) {
      free(box->english);
      box->english = **page ? PascalPages_Set(page, count, box->room ? box->room : 3, box->waits, box->rows)
          : Copy("", 1);
    }
    return;
  }
  if (sscanf(key, "door.%2x", &at) == 1 && at < kPascalSignCount && **page) {
    free((void *)s_signs[at].english[kPascalScript_Ios]);
    s_signs[at].english[kPascalScript_Ios] = Copy(*page, strlen(*page) + 1);
    return;
  }
  for (int i = 0; i < s_name_count; i++)
    if (!strcmp(s_names[i].key, key) && **page) {
      free((void *)s_names[i].english[kPascalScript_Ios]);
      s_names[i].english[kPascalScript_Ios] = Copy(*page, strlen(*page) + 1);
    }
}

static void ReadApp(void) {
  PascalPatchPiece *pieces = SortedPieces();
  if (!pieces) return;
  for (int i = 0; i < s_piece_count; i++) {
    const PascalPatchPiece *box = FindPiece(pieces, s_pieces[i].address, s_pieces[i].end - s_pieces[i].address);
    if (box && !box->waits) s_pieces[i].hold = box->hold;
  }
  s_boxes = pieces;
  if (PascalAppText_Read(TakeFromApp)) {
    Adopt(kPascalScript_Ios, pieces);
  } else {
    for (int i = 0; i < s_piece_count; i++) free(pieces[i].english);
    for (int i = 0; i < kPascalSignCount; i++) {
      free((void *)s_signs[i].english[kPascalScript_Ios]);
      s_signs[i].english[kPascalScript_Ios] = NULL;
    }
    for (int i = 0; i < s_name_count; i++) {
      free((void *)s_names[i].english[kPascalScript_Ios]);
      s_names[i].english[kPascalScript_Ios] = NULL;
    }
  }
  s_boxes = NULL;
  free(pieces);
}

bool PascalScript_Has(PascalScript script) {
  return (int)script >= 0 && script < kPascalScriptCount && PascalScript_Load() && s_has[script];
}

void PascalScript_Use(PascalScript script) {
  if (!PascalScript_Has(script)) script = kPascalScript_Own;
  if (script == s_script) return;
  s_script = script;
  s_version++;
  for (int i = 0; i < s_piece_count; i++) s_pieces[i].page = 0;
}

PascalScript PascalScript_ForSetting(int setting) {
  if (setting > 0 && setting < kPascalScriptCount &&
      PascalScript_Has((PascalScript)setting)) return (PascalScript)setting;
  for (int i = 1; i < kPascalScriptCount && setting != kPascalScriptCount; i++)
    if (PascalScript_Has((PascalScript)i)) return (PascalScript)i;
  return kPascalScript_Own;
}

bool PascalScript_Load(void) {
  enum { kMaxNames = 2048, kMaxPieces = 5000 };
  static const char *const kFiles[] = {"names", "menus", "bank08", "bank09", "bank0a", "bank0b", "bank0f", "bank1a"};
  if (s_names) return s_name_count || s_piece_count; /* the text and the speech both ask */
  s_names = calloc(kMaxNames, sizeof(*s_names));
  s_pieces = calloc(kMaxPieces, sizeof(*s_pieces));
  if (!s_names || !s_pieces) return false;
  for (size_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); i++) {
    char row[1024];
    snprintf(row, sizeof(row), "translations/en/%s.txt", kFiles[i]);
    FILE *f = fopen(row, "r");
    if (!f) {
      fprintf(stderr, "[pascal] %s is missing\n", row);
      continue;
    }
    while (s_name_count < kMaxNames && s_piece_count < kMaxPieces && fgets(row, sizeof(row), f)) AddLine(row);
    fclose(f);
  }
  for (int i = 0; PascalPatch_Stock() && i < kPascalSignCount; i++)
    if (!PascalPatchText_Sign(PascalPatch_Stock(), i, s_signs[i].original)) *s_signs[i].original = 0;
  ReadApp();
  ReadPatch(kPascalScript_AeonGenesis, PascalPatch_Image(kPascalPatch_AeonGenesis));
  ReadPatch(kPascalScript_Orden, PascalPatch_Image(kPascalPatch_Orden));
  return s_name_count || s_piece_count;
}

const char *PascalScript_Picture(uint32_t address) {
  for (int i = 0; i < s_picture_count; i++)
    if (s_pictures[i].address == address) return s_pictures[i].english;
  return NULL;
}

bool PascalScript_Sign(const char *written, int number, char *out, size_t size) {
  enum { kSecondCopy = 15 }; /* after the war the game counts on: four signs change, the others are there twice */
  if (!PascalScript_Load() || !*written) return false;
  if (number >= kPascalSignCount) number -= kSecondCopy;
  int sign = 0;
  while (sign < kPascalSignCount && strcmp(s_signs[sign].original, written)) sign++;
  const bool whole = sign < kPascalSignCount;
  if (!whole && number >= 0 && number < kPascalSignCount &&
      !strncmp(s_signs[number].original, written, strlen(written))) sign = number;
  const char *english = sign < kPascalSignCount ? English(s_signs[sign].english) : NULL;
  if (!english) return false;
  snprintf(out, size, "%.*s", whole ? (int)size : (int)strlen(written), english);
  return true;
}

/* ---- Names ---- */

/* The player types names in kana; English shows them in letters. */
static void Romanize(const uint8_t *name, char *out, size_t room) {
  static const char *const kSounds[] = { /* from character $25 */
    "a", "i", "u", "e", "o", "ka", "ki", "ku", "ke", "ko", "sa", "shi", "su", "se", "so",
    "ta", "chi", "tsu", "te", "to", "na", "ni", "nu", "ne", "no", "ha", "hi", "fu", "he", "ho",
    "ma", "mi", "mu", "me", "mo", "ya", "yu", "yo", "ra", "ri", "ru", "re", "ro", "wa", "o", "n",
    "a", "o", "ya", "yu", "yo", "tsu", "u", "-", "", "",
    "a", "i", "u", "e", "o", "ka", "ki", "ku", "ke", "ko", "sa", "shi", "su", "se", "so",
    "ta", "chi", "tsu", "te", "to", "na", "ni", "nu", "ne", "no", "ha", "hi", "fu", "he", "ho",
    "ma", "mi", "mu", "me", "mo", "ya", "yu", "yo", "ra", "ri", "ru", "re", "ro", "wa", "o", "n",
    "a", "i", "e", "o", "ya", "yu", "yo", "tsu"};
  static const char *const kVoiced[] = { /* from character $9C, both kana */
    "ga", "gi", "gu", "ge", "go", "za", "ji", "zu", "ze", "zo", "da", "ji", "zu", "de", "do",
    "ba", "bi", "bu", "be", "bo", "pa", "pi", "pu", "pe", "po"};
  char text[64] = "";
  size_t n = 0;
  bool doubled = false;
  for (int i = 0; i < 8 && name[i] != 0xFF && n < sizeof(text) - 4; i++) {
    const uint8_t c = name[i];
    if (c >= 0x01 && c <= 0x0A) { text[n++] = (char)('0' + c - 1); continue; }
    if (c >= 0x0B && c <= 0x24) { text[n++] = (char)('A' + c - 0x0B); continue; }
    if (c == 0x58 || c == 0x92) { doubled = true; continue; }
    const char *sound = c >= 0x25 && c <= 0x92 ? kSounds[c - 0x25]
                      : c >= 0x9C && c < 0xCE ? kVoiced[(c - 0x9C) % 25]
                      : c == 0xCE ? "vu" : "";
    if (*sound == '-' || !*sound) continue;
    const bool small_y = (c >= 0x55 && c <= 0x57) || (c >= 0x8F && c <= 0x91);
    const bool small_vowel = c == 0x53 || c == 0x54 || c == 0x59 || (c >= 0x8B && c <= 0x8E);
    if (small_y && n && text[n - 1] == 'i') {
      n--;
      if (n && (text[n - 1] == 'h' || text[n - 1] == 'j')) sound++; /* sha, ja */
    } else if (small_vowel && n) {
      n--; /* fa, ti */
    }
    if (doubled && n) text[n++] = *sound;
    doubled = false;
    while (*sound) text[n++] = *sound++;
  }
  if (!n) text[n++] = '-'; /* only marks that need a sound beside them */
  text[n] = 0;
  if (text[0] >= 'a') text[0] = (char)(text[0] - 'a' + 'A');
  snprintf(out, room, "%s", text);
}

static int MatchKana(const uint8_t *name, const uint16_t *cells, int room, char *out, size_t size) {
  int n = 0;
  for (; n < 8 && name[n] != 0xFF && name[n]; n++)
    if (n >= room || cells[n] != Cell(name[n])) return 0;
  if (n) Romanize(name, out, size);
  return n;
}

/* Matches one of the four characters' names; returns its length. */
void PascalScript_Name(const uint8_t *name, char *out, size_t size) {
  Romanize(name, out, size);
}

static int MatchPerson(int person, const uint16_t *cells, int room, char *out, size_t size) {
  return MatchKana(&g_ram[kPersonNames + 8 * person], cells, room, out, size);
}

/* The same for the names in the two save files, which the load screen lists. */
static int MatchSaved(const uint16_t *cells, int room, char *out, size_t size) {
  enum { kFileSize = 0x1000, kNames = 0x0710 };
  int best = 0;
  if (g_sram_size < 2 * kFileSize) return 0;
  for (int i = 0; i < 8; i++) {
    char name[48];
    const int n = MatchKana(&g_sram[i / 4 * kFileSize + kNames + i % 4 * 8], cells, room, name, sizeof(name));
    if (n > best && (n == room || cells[n] == kPascalBlank)) best = n, snprintf(out, size, "%s", name);
  }
  return best;
}

const char *PascalScript_NameOf(PascalThing thing, int number) {
  if (!PascalScript_Load()) return NULL;
  for (int i = 0; i < s_name_count; i++)
    if (s_names[i].table == (int)thing - 1 && s_names[i].entry == number) return English(s_names[i].english);
  return NULL;
}

/* Appends a cell in three bytes if there is room for it. */
static size_t PutCell(uint16_t cell, char *out, size_t used, size_t room) {
  if (used + kPascalCell_Bytes >= room) return used;
  PascalCell_Put(out + used, cell);
  out[used + kPascalCell_Bytes] = 0;
  return used + kPascalCell_Bytes;
}

bool PascalScript_OriginalName(const uint8_t *name, char *out, size_t size) {
  size_t used = 0;
  *out = 0;
  for (int i = 0; i < 8 && name[i] != 0xFF && name[i]; i++) used = PutCell(Cell(name[i]), out, used, size);
  return used > 0;
}

const char *PascalScript_OriginalNameOf(PascalThing thing, int number) {
  if (!PascalScript_Load()) return NULL;
  for (int i = 0; i < s_name_count; i++) {
    Name *name = &s_names[i];
    if (name->table != (int)thing - 1 || name->entry != number) continue;
    const size_t size = (size_t)name->length * kPascalCell_Bytes + 1;
    if (!name->original && name->length && (name->original = calloc(1, size)))
      for (int k = 0, used = 0; k < name->length; k++) used = (int)PutCell(name->cells[k], name->original, used, size);
    return name->original;
  }
  return NULL;
}

static bool SameCells(const Name *name, const uint16_t *cells, int length) {
  for (int i = 0; i < length; i++)
    if (name->cells[i] != (name->unmarked ? cells[i] & 0xFF : cells[i])) return false;
  return true;
}

static int MatchTables(int first, int last, const uint16_t *cells, int room, const char **english) {
  int best = 0;
  for (int i = 0; i < s_name_count; i++) {
    const Name *name = &s_names[i];
    if (name->table < first || name->table > last || name->length <= best || name->length > room ||
        !SameCells(name, cells, name->length)) continue;
    best = name->length;
    *english = English(name->english);
  }
  return best;
}

static bool IsDigit(uint16_t cell) { return cell >= 0x01 && cell <= 0x0A; }

static int MatchNumber(const uint16_t *cells, int room, char *out) {
  int n = 0;
  while (n < room && n < 10 && IsDigit(cells[n])) out[n] = (char)('0' + cells[n] - 1), n++;
  out[n] = 0;
  return n;
}

/* Returns how many cells the inserted text takes, or 0 if it is not there. */
static int MatchInsert(int insert, const uint16_t *cells, int room, char *out, size_t size) {
  enum { kYen = 0x5B, kMacca = 0x5C, kMagLeft = 0xA7, kMagRight = 0xA8 };
  const char *english = NULL;
  int n = 0;
  switch (insert) {
    case kHero: case kHeroine: case kLaw: case kChaos:
      return MatchPerson(insert - kHero, cells, room, out, size);
    case kWho: case kParty:
      /* The longest wins: a short name may begin another. */
      for (int person = 0; person < 4; person++) {
        char name[48];
        const int length = MatchPerson(person, cells, room, name, sizeof(name));
        if (length > n) n = length, snprintf(out, size, "%s", name);
      }
      if (n && insert == kParty && n + 2 <= room && cells[n] == 0x34 && cells[n + 1] == 0x35) {
        strncat(out, "'s party", size - strlen(out) - 1);
        return n + 2;
      }
      if (insert == kParty) return n;
      const int demon = MatchTables(kDemonTable, kBossTable, cells, room, &english);
      if (demon <= n) return n;
      n = demon;
      break;
    case kDemon: n = MatchTables(kDemonTable, kBossTable, cells, room, &english); break;
    case kItem: n = MatchTables(kItemTable, kItemTable, cells, room, &english); break;
    case kSkill: n = MatchTables(kSkillTable, kSkillTable, cells, room, &english); break;
    case kClass: n = MatchTables(kClassTable, kClassTable, cells, room, &english); break;
    case kPlace: n = MatchTables(kPlaceTable, kPlaceTable, cells, room, &english); break;
    case kDrink: n = MatchTables(kDrinkTable, kDrinkTable, cells, room, &english); break;
    case kNumber: return MatchNumber(cells, room, out);
    case kMag:
      snprintf(out, size, "MAG");
      return room >= 2 && cells[0] == kMagLeft && cells[1] == kMagRight ? 2 : 0;
    case kAsk:
      if (room > 1 && (cells[0] == kYen || cells[0] == kMacca)) {
        char digits[12];
        n = MatchNumber(cells + 1, room - 1, digits);
        snprintf(out, size, cells[0] == kYen ? "%s yen" : "%s Macca", digits);
        return n ? n + 1 : 0;
      }
      n = MatchNumber(cells, room, out);
      if (n) {
        strncat(out, " MAG", size - strlen(out) - 1);
        return n + 2 <= room && cells[n] == kMagLeft ? n + 2 : 0;
      }
      n = MatchTables(kItemTable, kItemTable, cells, room, &english);
      break;
  }
  if (n) snprintf(out, size, "%s", english);
  return n;
}

/* ---- Dialogue ---- */

typedef struct Values {
  int count;
  int kinds[16];
  char text[16][48];
  const uint16_t *cells[16]; /* where it stands on the screen, and how long it is there */
  int length[16];
} Values;

typedef struct Match {
  const Piece *piece;
  int matched;          /* pattern cells found on screen */
  int row, column;      /* where the next piece may start */
  int last;             /* last column used in any row */
  Values values;
} Match;

static int FirstCell(const PascalTextRow *row, int from) {
  while (from < kPascalColumns && row->cells[from] == kPascalBlank) from++;
  return from;
}

/* Two blanks or the edge end a line; single ones stand between words. */
static bool EndsAt(const PascalTextRow *row, int column) {
  return column >= kPascalColumns || (row->cells[column] == kPascalBlank &&
         (column + 1 >= kPascalColumns || row->cells[column + 1] == kPascalBlank));
}

/* Whether the game is reading this piece just now. */
static bool IsCurrent(const Piece *piece);

static bool MatchPiece(const Piece *piece, const PascalTextRow *rows, int count, int row, int column, Match *m) {
  enum { kArrowColumn = 27 };
  *m = (Match){.piece = piece};
  column = FirstCell(&rows[row], column);
  int i = 0;
  while (i < piece->length) {
    const uint16_t want = piece->pattern[i];
    if (want == kNewLine) {
      if (!EndsAt(&rows[row], column)) return false;
      if (row + 1 >= count || rows[row + 1].map_row > rows[row].map_row + 4) break;
      column = FirstCell(&rows[++row], 0);
      i++;
      continue;
    }
    if (column >= kPascalColumns) break;
    if (want & kInsert) {
      Values *v = &m->values;
      if (v->count == 16) return false;
      const int n = MatchInsert(want & 0xFF, rows[row].cells + column, kPascalColumns - column,
                                v->text[v->count], sizeof(v->text[0]));
      if (!n) break;
      v->cells[v->count] = rows[row].cells + column, v->length[v->count] = n;
      v->kinds[v->count++] = want & 0xFF;
      column += n;
      /* The last scene leaves a gap after a name. */
      if (column + 1 < kPascalColumns && i + 1 < piece->length &&
          piece->pattern[i + 1] == rows[row].cells[column + 1] &&
          rows[row].cells[column] == kPascalBlank && piece->pattern[i + 1] != kPascalBlank) column++;
    } else if (rows[row].cells[column] == want ||
               (column == kArrowColumn && i + 1 == piece->length && rows[row].cells[column] == kPascalBlank)) {
      column++; /* the wait arrow takes the place of a full line's last letter */
    } else {
      break;
    }
    if (column - 1 > m->last) m->last = column - 1;
    i++;
  }
  while (i < piece->length && i && (piece->pattern[i - 1] == kPascalBlank || piece->pattern[i - 1] == kNewLine)) i--;
  m->matched = i;
  m->row = row;
  m->column = column;
  if (i == piece->length) return piece->open || EndsAt(&rows[row], column);
  /* The game may still be typing: then nothing else follows, but for what is
   * left of the text before. */
  const bool current = i && IsCurrent(piece);
  if (!i || (row + 1 < count && !current)) return false;
  /* The endings type names a letter at a time: the start of one matches nothing yet. */
  if (current && i < piece->length && column < kPascalColumns) {
    int next = i;
    while (next + 1 < piece->length && (piece->pattern[next] == kNewLine ||
                                        piece->pattern[next] == kPascalBlank)) next++;
    if (piece->pattern[next] & kInsert) {
      column = FirstCell(&rows[row], column);
      while (column < kPascalColumns && rows[row].cells[column] != kPascalBlank) m->last = column > m->last ? column
          : m->last, column++;
    }
  }
  return FirstCell(&rows[row], column) == kPascalColumns;
}

static bool IsCurrent(const Piece *piece) {
  enum { kInEnding = 0x0D19, kEndingOffset = 0x0D0F };
  static const uint32_t kEndingTexts[] = {0x1AF002, 0x1AF802, 0x0FF3A0};
  uint32_t pointer = g_ram[kTextPointer] | g_ram[kTextPointer + 1] << 8 | (uint32_t)g_ram[kTextPointer + 2] << 16;
  if (pointer >= piece->address && pointer <= piece->end + 2) return true;
  for (int i = 0; i < 3 && g_ram[kInEnding] == 1; i++) {
    pointer = kEndingTexts[i] + (g_ram[kEndingOffset] | g_ram[kEndingOffset + 1] << 8);
    if (pointer >= piece->address && pointer <= piece->end + 2) return true;
  }
  return false;
}

typedef struct Choice {
  Match match;
  bool current, whole;
  bool unsure; /* too little is typed to tell which piece it is */
  size_t shared; /* so much of the English is the same in all that it may be */
} Choice;

static size_t Shared(const char *a, const char *b) {
  size_t n = 0;
  while (a[n] && a[n] == b[n]) n++;
  return n;
}

static void Consider(Choice *best, const Match *m) {
  const Choice next = {*m, IsCurrent(m->piece), m->matched == m->piece->length, false, SIZE_MAX};
  if (best->match.piece) {
    if (m->matched != best->match.matched) {
      if (m->matched < best->match.matched) return;
    } else if (next.current != best->current) {
      if (best->current) return;
    } else if (next.whole != best->whole) {
      if (best->whole) return;
    } else {
      if (!next.whole && !next.current) {
        const size_t shared = Shared(English(best->match.piece->english), English(m->piece->english));
        best->unsure = true;
        if (shared < best->shared) best->shared = shared;
      }
      return;
    }
  }
  *best = next;
}

/* ---- Pages ---- */

enum { kStale = 8 }; /* frames after which a text counts as gone */

void PascalScript_SetPaging(bool on) {
  if (s_paging != on) s_version++;
  s_paging = on;
}

unsigned PascalScript_Version(void) { return s_version; }
bool PascalScript_Pages(void) { return s_paging && s_has_pages[s_script]; }

static int LastPage(const Piece *piece) {
  int pages = 0;
  for (const char *s = strchr(English(piece->english), '\f'); s; s = strchr(s + 1, '\f')) pages++;
  return pages;
}

/* The text whose pages turn by the clock, since when, and how long each stays. */
static struct { Piece *piece; int start, frames; } s_timed;
static uint16_t s_before;
static bool s_held_back; /* until it is let go, the game must not see the press that turned a page */

static bool IsFresh(const Piece *piece) {
  return piece->seen > 0 && snes_frame_counter >= piece->seen && snes_frame_counter - piece->seen <= kStale;
}

void PascalScript_Forget(void) {
  for (int i = 0; i < s_piece_count; i++) s_pieces[i].page = s_pieces[i].seen = 0;
  s_timed.piece = NULL;
  s_before = 0;
  s_held_back = false;
  s_version++;
}

static void ShowPage(Piece *piece) {
  const int last = LastPage(piece);
  const bool starts = !IsFresh(piece);
  piece->seen = snes_frame_counter > 0 ? snes_frame_counter : 1;
  if (piece->hold && starts) s_timed.piece = piece, s_timed.start = snes_frame_counter,
      s_timed.frames = piece->hold / (last + 1) + 1;
  if (piece != s_timed.piece) return;
  const int elapsed = snes_frame_counter >= s_timed.start ? snes_frame_counter - s_timed.start : 0;
  const int due = elapsed / s_timed.frames;
  if (due > piece->page && piece->page < last) piece->page++, s_version++;
  if (piece->page == last) s_timed.piece = NULL;
}

void PascalScript_Shown(const PascalLabel *labels, int count) {
  for (int i = 0; i < count && s_paging; i++)
    for (int k = 0; k < kPascalMaxPaged && labels[i].dialogue && labels[i].paged[k]; k++)
      ShowPage(&s_pieces[labels[i].paged[k] - 1]);
}

/* The text on screen that has another page for the player to turn to, or NULL. */
static Piece *Unfinished(void) {
  for (int i = 0; i < s_piece_count && PascalScript_Pages(); i++)
    if (IsFresh(&s_pieces[i]) && !s_pieces[i].hold && !IsEnding(s_pieces[i].address) &&
        s_pieces[i].page < LastPage(&s_pieces[i])) return &s_pieces[i];
  return NULL;
}

/* Whether nothing is written between two places of an ending. */
static bool IsSilent(uint32_t from, uint32_t to) {
  for (; from < to; from += 1 + (uint32_t)EndingArguments(from))
    if (Rom(from) < 0xD0 || InsertFor(Rom(from), 0, false) >= 0) return false;
  return true;
}

int PascalScript_Pause(uint32_t address, int frames) {
  enum { kPerLetter = 4, kAtLeast = 90, kNear = 24 }; /* some 15 letters a second */
  Piece *piece = NULL;
  for (int i = 0; i < s_piece_count && PascalScript_Pages() && !piece; i++) {
    Piece *p = &s_pieces[i];
    if (IsEnding(p->address) && address >= p->address && address < p->end + kNear && LastPage(p) &&
        IsSilent(address < p->end ? address : p->end, address < p->end ? p->end : address)) piece = p;
  }
  if (!piece || piece == s_timed.piece || piece->page == LastPage(piece)) return frames;
  const int pages = LastPage(piece) + 1;
  int longest = 0;
  for (const char *s = English(piece->english); *s; s += strcspn(s, "\f"), s += *s == '\f') {
    const int length = (int)strcspn(s, "\f");
    if (length > longest) longest = length;
  }
  int each = frames / pages;
  if (each < longest * kPerLetter) each = longest * kPerLetter;
  if (each < kAtLeast) each = kAtLeast;
  s_timed.piece = piece, s_timed.start = snes_frame_counter, s_timed.frames = each;
  return each * pages;
}

uint16_t PascalScript_Buttons(uint16_t pressed) {
  enum { kArrows = 0x0F00 };
  const uint16_t buttons = pressed & (uint16_t)~kArrows;
  const uint16_t fresh = buttons & (uint16_t)~s_before;
  s_before = buttons;
  if (!buttons) s_held_back = false;
  Piece *more = Unfinished();
  if (more && fresh) more->page++, s_version++, s_held_back = true;
  return more || s_held_back ? pressed & kArrows : pressed;
}

/* The page of a text that is to be shown. It begins anew when the game types it again. */
static int CurrentPage(Piece *piece, bool whole) {
  if (!whole || !IsFresh(piece)) piece->page = piece->seen = 0;
  return piece->page;
}

void PascalScript_Rollback(PascalRollback *r) {
  enum { kKept = 64 };
  typedef struct SavedPiece { int index, page, seen; } SavedPiece;
  typedef struct Saved {
    int timed_piece, timed_start, timed_frames, active_count;
    unsigned version;
    uint16_t before, held_back;
    SavedPiece active[kKept];
  } Saved;
  Saved s = {0};
  s.timed_piece = s_timed.piece && s_pieces ? (int)(s_timed.piece - s_pieces) : -1;
  s.timed_start = s_timed.start, s.timed_frames = s_timed.frames;
  s.version = s_version, s.before = s_before, s.held_back = s_held_back;
  if (!r->in) {
    for (int i = 0; i < s_piece_count && s.active_count < kKept; i++)
      if (IsFresh(&s_pieces[i]) || &s_pieces[i] == s_timed.piece)
        s.active[s.active_count++] = (SavedPiece){i, s_pieces[i].page, s_pieces[i].seen};
  }
  PascalRollback_Move(r, &s, sizeof(s));
  if (r->in && r->ok) {
    for (int i = 0; i < s_piece_count; i++) s_pieces[i].page = s_pieces[i].seen = 0;
    for (int i = 0; i < s.active_count && i < kKept; i++) {
      const int at = s.active[i].index;
      if (at >= 0 && at < s_piece_count)
        s_pieces[at].page = s.active[i].page, s_pieces[at].seen = s.active[i].seen;
    }
    s_timed.piece = s_pieces && s.timed_piece >= 0 && s.timed_piece < s_piece_count
        ? &s_pieces[s.timed_piece] : NULL;
    s_timed.start = s.timed_start, s_timed.frames = s.timed_frames;
    s_version = s.version, s_before = s.before, s_held_back = s.held_back != 0;
  }
}

/* Appends a page of the piece's English, or all of it if that is -1, with its inserts filled in. *common: where the
 * first `shared` bytes of the English end in it. */
static size_t Expand(const Match *m, int page, char *out, size_t room, size_t shared, size_t *common) {
  size_t n = 0;
  *common = 0;
  int used[kInsertCount] = {0}, at_page = 0;
  const char *const english = English(m->piece->english);
  for (const char *s = english; *s && n + 1 < room;) {
    if ((size_t)(s - english) <= shared) *common = n;
    if (*s == '\f' && page >= 0) {
      if (at_page++ == page) break;
      n = 0, s++;
      continue;
    }
    const char *close = *s == '{' ? strchr(s, '}') : NULL;
    if (!close) {
      out[n++] = *s == '|' ? '\n' : *s == '\f' ? ' ' : *s;
      s++;
      continue;
    }
    int kind = 0;
    while (kind < kInsertCount && (strncmp(kInsertNames[kind], s + 1, close - s - 1) ||
                                   kInsertNames[kind][close - s - 1])) kind++;
    /* Repeated inserts of one kind are taken in order; the last one stays. */
    int seen = 0, pick = -1;
    for (int i = 0; kind < kInsertCount && i < m->values.count; i++)
      if (m->values.kinds[i] == kind && seen++ <= used[kind]) pick = i;
    char name[48] = "";
    if (pick >= 0) used[kind]++;
    else if (kind <= kChaos) Romanize(&g_ram[kPersonNames + 8 * kind], name, sizeof(name)); /* not typed yet */
    n += (size_t)snprintf(out + n, room - n, "%s", pick >= 0 ? m->values.text[pick] : name);
    if (n >= room) n = room - 1;
    s = close + 1;
  }
  out[n] = 0;
  return n;
}

/* The game holds its text for a moment after every "...", see PascalHook_HoldMessage. */
enum { kDots = 3, kMaxPauses = 24 };

/* Where the pauses are in the piece, or in its English. */
static int PausesIn(const Piece *piece, size_t *at) {
  const uint16_t dot = Cell(0x93);
  int count = 0, run = 0;
  for (int i = 0; i < piece->length; i++) {
    run = piece->pattern[i] == dot ? run + 1 : 0;
    if (run == kDots && count < kMaxPauses) at[count++] = (size_t)i + 1, run = 0;
  }
  return count;
}

static int PausesInEnglish(const char *text, size_t *at) {
  int count = 0, run = 0;
  for (size_t i = 0; text[i]; i++) {
    run = text[i] == '.' ? run + 1 : 0;
    if (run == kDots && count < kMaxPauses) at[count++] = i + 1, run = 0;
  }
  return count;
}

/* How much of the English goes with what is typed so far. With as many pauses in both, each comes at its own "...",
 * and not in the middle of a word. Text that comes line by line never stops within a word. */
static size_t TypedEnglish(const Match *m, const char *text, size_t length) {
  size_t from[kMaxPauses], to[kMaxPauses], start = 0, begin = 0, end = (size_t)m->piece->length, stop = length;
  const size_t typed = (size_t)m->matched;
  const int count = PausesIn(m->piece, from);
  if (count && count == PausesInEnglish(text, to))
    for (int i = 0; i < count; i++) {
      if (typed < from[i]) {
        end = from[i], stop = to[i];
        break;
      }
      start = from[i], begin = to[i];
    }
  size_t n = end > start ? begin + (stop - begin) * (typed - start) / (end - start) : begin;
  if (g_pascal_config.message_speed && n < length && !strchr(" \n", text[n]))
    while (n > begin && !strchr(" \n", text[n - 1])) n--;
  return n;
}

/* Appends the piece as the game writes it. *shown: how much of that is on the screen. */
static size_t ExpandOriginal(const Match *m, char *out, size_t room, size_t *shown) {
  size_t n = 0;
  int insert = 0;
  *shown = 0;
  *out = 0;
  for (int i = 0; i < m->piece->length; i++) {
    const uint16_t cell = m->piece->pattern[i];
    if (i == m->matched) *shown = n;
    if (cell == kNewLine) {
      if (n + 1 < room) out[n++] = '\n', out[n] = 0;
    } else if (!(cell & kInsert)) {
      n = PutCell(cell, out, n, room);
    } else if (insert < m->values.count) {
      for (int k = 0; k < m->values.length[insert]; k++) n = PutCell(m->values.cells[insert][k], out, n, room);
      insert++;
    } else if ((cell & 0xFF) <= kChaos) { /* not typed yet */
      const uint8_t *name = &g_ram[kPersonNames + 8 * (cell & 0xFF)];
      for (int k = 0; k < 8 && name[k] != 0xFF && name[k]; k++) n = PutCell(Cell(name[k]), out, n, room);
    }
  }
  if (m->matched >= m->piece->length) *shown = n;
  return n;
}

/* The rows of a list are indented, and hold nothing but a name. */
static bool IsChoice(const PascalTextRow *row) {
  enum { kTextLeft = 4 };
  const char *english;
  char name[48];
  const int first = FirstCell(row, 0), room = kPascalColumns - first;
  if (first <= kTextLeft) return false;
  int length = MatchTables(0, kOtherTable, row->cells + first, room, &english);
  for (int person = 0; person < 4 && !length; person++) length =
      MatchPerson(person, row->cells + first, room, name, sizeof(name));
  return length && EndsAt(row, first + length);
}

/* A letter ends with a name far to the right, which is no choice. */
static bool IsSignature(const PascalTextRow *row) {
  enum { kFarRight = 16 };
  char name[48];
  const int first = FirstCell(row, 0);
  int length = 0;
  for (int person = 0; person < 4 && !length && first >= kFarRight && first < kPascalColumns; person++)
    length = MatchPerson(person, row->cells + first, kPascalColumns - first, name, sizeof(name));
  return length && EndsAt(row, first + length);
}

/* Translates as many pieces as follow each other from this row on, or with `original` only tells what they are.
 * Returns the number of rows used. */
static int TranslateDialogue(const PascalTextRow *rows, int count, int row, bool original, PascalLabel *label) {
  const int start = row;
  int column = 0, last = 0, paged = 0;
  size_t n = 0;
  *label = (PascalLabel){.dialogue = true, .row = start, .first = FirstCell(&rows[row], 0)};
  while (row < count) {
    const bool signature = row > start && !column && IsSignature(&rows[row]);
    if (!column && !signature && IsChoice(&rows[row])) break;
    Choice choice = {0};
    Match m;
    const uint16_t head = rows[row].cells[FirstCell(&rows[row], column) % kPascalColumns];
    for (int i = 0; i < s_piece_count; i++) {
      const uint16_t want = s_pieces[i].pattern[0];
      if (want != head && !(want & kInsert)) continue;
      if (MatchPiece(&s_pieces[i], rows, count, row, column, &m)) Consider(&choice, &m);
    }
    const Match best = choice.match;
    if (!best.piece) break;
    const size_t before = n;
    if (original && n && column)
      for (int gap = FirstCell(&rows[row], column) - column; gap > 0; gap--)
        n = PutCell(kPascalBlank, label->english, n, sizeof(label->english));
    else if (n && n + 1 < sizeof(label->english)) label->english[n++] = column ? ' ' : '\n';
    if (original && signature)
      for (int gap = FirstCell(&rows[row], 0) - label->first; gap > 0; gap--)
        n = PutCell(kPascalBlank, label->english, n, sizeof(label->english));
    const bool whole = choice.whole;
    int page = -1;
    if (!original && s_paging && LastPage(best.piece)) {
      Piece *piece = &s_pieces[best.piece - s_pieces];
      page = CurrentPage(piece, whole);
      if (!page && !n && *English(piece->english) == '\f') page = piece->page = 1; /* nothing is before it here */
      if (whole && paged < kPascalMaxPaged) label->paged[paged++] = (int)(piece - s_pieces) + 1;
      if (page) n = 0; /* what came before was on the first page */
    }
    size_t typed = 0, common = 0;
    const size_t length = original ? ExpandOriginal(&best, label->english + n, sizeof(label->english) - n, &typed)
        : Expand(&best, page, label->english + n, sizeof(label->english) - n, choice.shared, &common);
    if (!length && n > before) label->english[n = before] = 0;
    if (!original) typed = whole ? length : TypedEnglish(&best, label->english + n, length);
    if (!original && !whole && choice.unsure && typed > common) typed = common;
    label->shown = (int)(n + typed);
    n += length;
    if (best.last > last) last = best.last;
    row = best.row;
    column = best.column;
    if (!whole || FirstCell(&rows[row], column) == kPascalColumns || !best.piece->open) {
      row++;
      column = 0;
      if (!whole) break;
      if (row < count && rows[row].map_row > rows[row - 1].map_row + 4) break;
    }
  }
  label->last = last;
  label->rows = row - start + (column ? 1 : 0);
  return label->rows;
}

/* ---- Menus ---- */

/* A kana on its own: where the player types a name. */
static bool MatchLetter(const PascalTextRow *row, int column, char *out, size_t size) {
  enum { kFirstKana = 0x25, kLongVowel = 0x5A, kMacca = 0x5C, kLastKana = 0x92, kSmallTsu = 0x92 };
  const int code = row->cells[column] & 0xFF;
  if (code < kFirstKana || code > kLastKana || (code >= kLongVowel && code <= kMacca)) return false;
  if (column == 0 || column + 1 >= kPascalColumns || row->cells[column - 1] != kPascalBlank ||
      row->cells[column + 1] != kPascalBlank) return false;
  uint8_t name[8] = {(uint8_t)code, 0xFF};
  for (int voiced = 0x9C; row->cells[column] >> 8 && voiced < 0xCF; voiced++)
    if (Cell((uint8_t)voiced) == row->cells[column]) name[0] = (uint8_t)voiced;
  Romanize(name, out, size);
  if (code == 0x58 || code == kSmallTsu) snprintf(out, size, "tsu");
  else if (code < 0x53 || (code > kMacca && code < 0x8B))
    for (char *s = out; *s; s++) *s = (char)(*s & ~0x20); /* small kana stay small */
  return true;
}

/* A character of a word, plain or with its voicing mark (see Cell). */
static bool IsKana(uint16_t cell) {
  const int mark = cell >> 8, character = cell & 0xFF;
  return character >= 0x25 && character < 0x93 && (!mark || mark == 0x9E || mark == 0x9F);
}

/* The page of the two files writes FILE beside each of them. */
static bool ListsFiles(const PascalTextRow *rows, int count) {
  enum { kColumn = 3 };
  static const uint8_t kFile[] = {0x10, 0x13, 0x16, 0x0F};
  for (int row = 0; row < count; row++) {
    int same = 0;
    while (same < (int)sizeof(kFile) && rows[row].cells[kColumn + same] == kFile[same]) same++;
    if (same == sizeof(kFile)) return true;
  }
  return false;
}

/* Where a word is more likely the name of a person than the word the game has for something. A hero may be called
 * Ken, which is the word for sword. Lists and the status page have names on the left; the party's table, further
 * down, has a number before each. The status page has its own words down there, without a number. */
typedef enum Place { kPlaceOfWords, kPlaceOfNames, kPartyTable } Place;
static Place PlaceAt(const PascalTextRow *row, int column) {
  enum { kLastColumn = 12, kLastRow = 21 };
  bool number = false;
  if (column > kLastColumn) return kPlaceOfWords;
  for (int i = 0; i < column; i++) {
    if (IsKana(row->cells[i])) return kPlaceOfWords;
    number |= IsDigit(row->cells[i]);
  }
  return row->map_row <= kLastRow ? kPlaceOfNames : number ? kPartyTable : kPlaceOfWords;
}

static int TranslateNames(const PascalTextRow *rows, int row, int from, bool letters, bool files, PascalLabel *labels,
                          int max) {
  enum { kMenuWidth = 8, kClassWidth = 6, kColon = 0x9A }; /* menus cut names */
  const uint16_t *cells = rows[row].cells;
  const Name *class_before = NULL; /* what the last name means if it is a class */
  int found = 0;
  for (int column = from; column < kPascalColumns && found < max; column++) {
    if (cells[column] == kPascalBlank || (column && cells[column - 1] != kPascalBlank &&
        !(found && labels[found - 1].last == column - 1) && cells[column - 1] >= 0x25 &&
            cells[column - 1] != kColon)) continue;
    PascalLabel *label = &labels[found];
    *label = (PascalLabel){.row = row, .rows = 1, .first = column};
    const int room = kPascalColumns - column;
    const char *english = NULL;
    const Name *as_class = NULL;
    int n = 0;
    bool label_word = false;
    for (int i = 0; i < s_name_count; i++) {
      const Name *name = &s_names[i];
      const int cut = name->table == kClassTable ? kClassWidth : kMenuWidth;
      const int length = name->length > cut && (name->table <= kItemTable || name->table == kClassTable) &&
                         !SameCells(name, cells + column, name->length < room ? name->length : room)
                         ? cut : name->length;
      if (n && length == n && name->table == kClassTable && label->thing != kPascalThing_Class &&
          SameCells(name, cells + column, length)) as_class = name;
      if (length <= n || length > room || !SameCells(name, cells + column, length)) continue;
      if (length < room && length != kMenuWidth && IsKana(cells[column + length])) continue; /* a longer word */
      label_word = name->unmarked;
      n = length, english = English(name->english), label->brief = Brief(name);
      label->thing = name->table <= kItemTable ? (PascalThing)(name->table + 1) : kPascalThing_None;
      label->number = name->entry;
    }
    for (int person = 0; person < 4; person++) {
      char text[48];
      const int length = MatchPerson(person, cells + column, room, text, sizeof(text));
      bool wins = length > n;
      if (length && length == n) {
        const Place place = PlaceAt(&rows[row], column);
        wins = place == kPlaceOfNames ? label_word : place == kPartyTable && label->thing != kPascalThing_Demon &&
            label->thing != kPascalThing_Boss && label->thing != kPascalThing_Person;
      }
      if (wins && (length == room || cells[column + length] == kPascalBlank || length == kMenuWidth)) {
        n = length, label_word = false;
        english = label->brief = NULL;
        label->thing = kPascalThing_Person, label->number = person;
        snprintf(label->english, sizeof(label->english), "%s", text);
      }
    }
    if (!n || files) {
      char text[48];
      const int length = MatchSaved(cells + column, room, text, sizeof(text));
      if (length && length >= n) {
        n = length, english = label->brief = NULL;
        label->thing = kPascalThing_None;
        snprintf(label->english, sizeof(label->english), "%s", text);
      }
    }
    if (!n && letters && MatchLetter(&rows[row], column, label->english, sizeof(label->english))) n = 1;
    if (!n) continue;
    if (english) snprintf(label->english, sizeof(label->english), "%s", english);
    const bool demon = label->thing == kPascalThing_Demon || label->thing == kPascalThing_Boss;
    if (demon && class_before) { /* a class is spelled like the demon Yama; lists have the class before the name */
      PascalLabel *before = label - 1;
      snprintf(before->english, sizeof(before->english), "%s", English(class_before->english));
      before->brief = Brief(class_before), before->shown = (int)strlen(before->english);
      before->thing = kPascalThing_Class, before->number = class_before->entry;
    }
    class_before = demon ? as_class : NULL;
    label->last = column + n - 1;
    label->shown = (int)strlen(label->english);
    column += n - 1;
    found++;
  }
  return found;
}

static int Translate(const PascalTextRow *rows, int count, bool dialogue, bool letters, bool original,
                     PascalLabel *labels, int max) {
  int found = 0;
  const bool files = ListsFiles(rows, count);
  for (int row = 0; row < count && found < max;) {
    const int used = dialogue && !files ? TranslateDialogue(rows, count, row, original, &labels[found]) : 0;
    if (used) {
      const PascalLabel *said = &labels[found++];
      /* The status screen has names beside its question. */
      if (used == 1) found += TranslateNames(rows, row, said->last + 1, letters, files, labels + found,
                                              max - found);
      row += used;
    } else {
      found += TranslateNames(rows, row, 0, letters, files, labels + found, max - found);
      row++;
    }
  }
  return found;
}

int PascalScript_Translate(const PascalTextRow *rows, int count, bool dialogue, bool letters,
                           PascalLabel *labels, int max) {
  return Translate(rows, count, dialogue, letters, false, labels, max);
}

int PascalScript_Transcribe(const PascalTextRow *rows, int count, PascalLabel *labels, int max) {
  return Translate(rows, count, true, false, true, labels, max);
}

static void BlankRows(PascalTextRow *rows, int count, int top) {
  for (int i = 0; i < count; i++) {
    rows[i].map_row = top + 2 * i;
    for (int x = 0; x < kPascalColumns; x++) rows[i].cells[x] = kPascalBlank;
  }
}

int PascalScript_GameOverRows(PascalTextRow *rows) {
  enum { kTop = 11, kLeft = 6, kMarks = 0x02D2B7 };
  /* Each row is kept in two parts, for the two columns of sprites. */
  static const struct { uint32_t at; int length; } kParts[3][2] = {
    {{0x02D2C7, 14}, {0x02D2E5, 5}}, {{0x02D2EF, 6}, {0x02D305, 13}}, {{0x02D327, 12}, {0, 0}}};
  BlankRows(rows, 3, kTop);
  for (int row = 0; row < 3; row++)
    for (int part = 0, column = kLeft; part < 2; part++)
      for (int i = 0; i < kParts[row][part].length; i++) rows[row].cells[column++] = Rom(kParts[row][part].at + i);
  for (int i = 0; i < 14; i++) /* only the first row has voicing marks */
    if (Rom(kMarks + i) == 0x9E) rows[0].cells[kLeft + i] |= 0x9E00;
  return 3;
}

int PascalScript_SpriteRows(PascalTextRow *rows, int max) {
  enum { kInEnding = 0x0D19, kTyped = 0x0D0F, kNameTyped = 0x0D15, kHeroineName = 0x0418,
         kText = 0x0FF3A0, kSecondText = 0x48, kTextEnd = 0x8D, kTop = 19, kLeft = 4 };
  const int typed = g_ram[kTyped] | g_ram[kTyped + 1] << 8;
  if (g_ram[kInEnding] != 1 || typed > kTextEnd) return 0;
  int row = 0, column = kLeft;
  BlankRows(rows, max, kTop);
  for (int at = typed < kSecondText ? 0 : kSecondText; at <= typed && row < max; at++) {
    const uint8_t code = Rom(kText + at);
    if (code == 0xF9) {
      row++;
      column = kLeft;
    } else if (code == 0xED) {
      const int length = at < typed ? 8 : g_ram[kNameTyped];
      for (int i = 0; i < length && i < 8 && g_ram[kHeroineName + i] != 0xFF && column < kPascalColumns; i++)
        rows[row].cells[column++] = Cell(g_ram[kHeroineName + i]);
      if (at < typed) column++;
    } else if (at < typed && column < kPascalColumns) {
      rows[row].cells[column++] = Cell(code);
    }
  }
  return row + (column > kLeft);
}
