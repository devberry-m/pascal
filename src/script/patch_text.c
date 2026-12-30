#include "script/patch_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "script/pages.h"
#include "script/patch_file.h"

#define Byte PascalPatch_Byte

enum { kSets = 4, kMaxGroups = 32, kMaxEvents = 3000, kMaxUnits = 400 };
enum { kStory, kEnding, kTalk, kCredits }; /* the command sets; demon talk and the endings have their own */

static const struct { uint32_t groups; int count; uint32_t end, english; } kSet[kSets] = {
  {0x088000, 13, 0x08FF89, 0x308000}, {0x098000, 11, 0x09FBEA, 0x30A000},
  {0x0A8000, 32, 0, 0x30C000}, {0x0B8000, 11, 0x0BF02C, 0x30E000}};

static uint32_t Word(const uint8_t *image, uint32_t at) { return Byte(image, at) | Byte(image, at + 1) << 8; }
static uint32_t Long(const uint8_t *image, uint32_t at) { return Word(image, at)
                                                         | (uint32_t)Byte(image, at + 2) << 16; }
static uint32_t Near(const uint8_t *image, uint32_t at) { return (at & 0xFF0000) | Word(image, at); }

/* Entries in a group's table: up to where the next table or the first message begins. */
static int GroupSize(const uint8_t *stock, int set, int group) {
  const uint32_t start = Near(stock, kSet[set].groups + 2 * group);
  uint32_t end = kSet[set].end ? kSet[set].end : Near(stock, Near(stock, kSet[set].groups));
  for (int i = 0; i < kSet[set].count; i++) {
    const uint32_t other = Near(stock, kSet[set].groups + 2 * i);
    if (other > start && other < end) end = other;
  }
  return (int)(end - start) / 2;
}

static bool IsRom(uint32_t address) { return address >> 16 < 0x40 && address & 0x8000; }

/* In the translation both tables hold addresses of three bytes. */
static uint32_t EnglishMessage(const uint8_t *image, int set, int group, int index) {
  const uint32_t table = Long(image, kSet[set].english + 3 * group);
  return IsRom(table) && IsRom(table + 3 * index) ? Long(image, table + 3 * index) : 0;
}

static bool IsAdded(uint32_t address) { return IsRom(address) && address >> 16 >= 0x30; }

/* ---- Walking through a message ---- */

typedef enum Kind { kLetter, kLine, kInserted, kPhrase, kBreak, kCommand } Kind;
typedef struct Event {
  uint32_t at, outer;    /* its address, and that of the phrase command it came through */
  const uint8_t *bytes;
  uint8_t kind;
  uint16_t size;         /* size counts the command and its arguments */
  bool anchor;
  int match;             /* the same command in the other language, or -1 */
} Event;

static uint8_t EventByte(const Event *e, unsigned index) {
  return index < e->size ? e->bytes[index] : 0;
}
typedef struct Walk {
  const uint8_t *image;
  int mode, count, set, group;
  uint32_t end;          /* where the message ends if it has no end mark, or 0 */
  Event event[kMaxEvents];
} Walk;

static const char *InsertName(int mode, uint8_t code, uint8_t next) {
  if (mode == kTalk) switch (code) {
    case 0xEC: return "item";
    case 0xED: return "demon";
    case 0xEE: return "class";
    case 0xF4: return "number";
    case 0xF6: return "ask";
    case 0xF8: return "hero";
    default: return NULL;
  }
  switch (code) {
    case 0xE8: case 0xF5: return mode == kStory || code == 0xF5 ? "demon" : NULL;
    case 0xEC: return "who";
    case 0xED: return "heroine";
    case 0xEE: return "law";
    case 0xEF: return "chaos";
    case 0xF0: return "hero";
    case 0xF1: return "party";
    case 0xF3: return "item";
    case 0xF4: return "skill";
    case 0xF6: return "class";
    case 0xFB: return "number";
    case 0xFE:
      if (mode == kStory) switch (next) {
        case 0x19: case 0x74: return "place";
        case 0x43: return "number";
        case 0x4D: return "drink";
        case 0x66: return "mag";
      }
  }
  return NULL;
}

static int StoryArguments(const uint8_t *image, uint32_t at) {
  static const uint8_t kPlain[0x30] = { /* from $D0 */
    1, 1, 2, 1, 1, 1, 0, 0, 0, 4, 3, 4, 3, 2, 4, 0, 1, 1, 0, 1, 1, 2, 0, 1, 0, 2, 1, 4, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 2, 1, 0, 0, 0, 0, 1, 0, 0};
  static const uint8_t kExtended[0x74] = {
    2, 1, 1, 1, 2, 3, 2, 1, 2, 1, 2, 2, 1, 2, 0, 0, 0, 0, 0, 1, 1, 2, 1, 1, 1, 0, 6, 6, 1, 2, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 3, 2, 1, 1, 0, 2, 1, 1, 0, 0, 0, 0, 2, 0, 1, 1, 2, 0,
    1, 2, 0, 0, 1, 2, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 0, 2, 0, 0, 1, 2, 0, 0, 1,
    0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0};
  const uint8_t code = Byte(image, at), next = Byte(image, at + 1);
  if (code == 0xD6) return Byte(image, at + 2) ? 4 : 2;
  if (code == 0xD7) return next >= 0x80 && next < 0xFF ? 2 : 1;
  if (code == 0xD8) return 1 + 2 * (next + 1);
  if (code != 0xFE) return kPlain[code - 0xD0];
  if (next == 0x30 && Byte(image, at + 2)) { /* a list up to $FF */
    int count = 2;
    while (count < 200 && Byte(image, at + 1 + count) != 0xFF) count++;
    return count + 1;
  }
  return 1 + (next < sizeof(kExtended) ? kExtended[next] : 0);
}

static int TalkArguments(const uint8_t *image, uint32_t at) {
  static const uint8_t kPlain[0x30] = {
    1, 2, 1, 1, 2, 2, 2, 2, 2, 1, 0, 2, 2, 0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 4, 1, 1, 1, 1, 0, 0, 0, 1,
    0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 1, 2, 2, 1, 1, 0};
  const uint8_t code = Byte(image, at), next = Byte(image, at + 1);
  if (code == 0xDA) return 1 + (next == 0 ? 2 : next <= 2);
  if (code == 0xF2) return 1 + 2 * (next + 1);
  return kPlain[code - 0xD0];
}

static int EndingArguments(uint8_t code, bool credits) {
  switch (code) {
    case 0xD6: case 0xE6: return 4;
    case 0xD7: case 0xE1: case 0xEA: return 1;
    case 0xDF: return credits;
    case 0xD0: case 0xD1: return !credits;
    default: return 0;
  }
}

/* Whether both languages have this command in the same place. Pauses and the speed of the
 * writing are not a sign of that: the translation has some of its own. */
static bool IsAnchor(int mode, const Event *e) {
  const uint8_t code = EventByte(e, 0), next = EventByte(e, 1);
  if (e->kind != kCommand) return false;
  if (mode == kStory) return code != 0xDF && !(code == 0xFE && next == 0x07);
  return mode == kTalk || (code != 0xE1 && code != 0xEA);
}

static uint32_t Message(const Walk *w, int index) {
  return w->image == PascalPatch_Stock()
      ? Near(w->image, Near(w->image, kSet[w->set].groups + 2 * w->group) + 2 * index)
      : EnglishMessage(w->image, w->set, w->group, index);
}

/* A page ends where the game waits for a button or empties its box. */
static bool IsBreak(int mode, uint8_t code) {
  if (mode == kTalk) return code == 0xF3 || code == 0xF1;
  return code == 0xFC || code == 0xFA || (mode == kStory && code == 0xD4);
}

static void Go(Walk *w, uint32_t at, uint32_t outer, int depth) {
  enum { kDeepest = 6 };
  static const uint8_t kZeroByte = 0;
  const bool talk = w->mode == kTalk, story = w->mode == kStory;
  const uint32_t max_banks = w->image == PascalPatch_Stock() ? 0x30u : 0x40u;
  const size_t image_cap = (size_t)max_banks * 0x8000u;
  for (; (at & 0x8000u) && (at >> 16 & 0x3Fu) < max_banks && w->count < kMaxEvents &&
         (depth || !w->end || at < w->end); at++) {
    const uint8_t code = Byte(w->image, at), next = Byte(w->image, at + 1);
    const size_t offset = (size_t)(at >> 16 & 0x3Fu) * 0x8000u + (at & 0x7FFFu);
    Event *e = &w->event[w->count++];
    *e = (Event){.at = at, .outer = outer, .bytes = offset < image_cap ? &w->image[offset] : &kZeroByte,
                 .kind = kLetter, .size = 1, .match = -1};
    if (code < 0xD0) continue;
    int size = 1 + (talk ? TalkArguments(w->image, at) : story ? StoryArguments(w->image, at)
                    : EndingArguments(code, w->mode == kCredits));
    if (offset + (size_t)size > image_cap) size = (int)(image_cap - offset);
    if (size < 1) size = 1;
    e->size = (uint16_t)size;
    e->kind = InsertName(w->mode, code, next) ? kInserted : code == (talk ? 0xF0 : 0xF9) ? kLine
            : IsBreak(w->mode, code) ? kBreak : kCommand;
    if ((talk && code == 0xEB) || (story && code == 0xF2)) {
      e->kind = kPhrase;
      const Walk phrases = {.image = w->image, .set = talk ? 2 : 0, .group = 0};
      const uint32_t start = Message(&phrases, next);
      if (depth < kDeepest && IsRom(start)) Go(w, start, outer ? outer : at, depth + 1);
    } else if (code == 0xFF) {
      w->count--; /* a phrase goes on where it was called */
      return;
    } else if (story && code == 0xD3) { /* carries on in another message, which the English may have joined */
      const uint32_t start = Message(w, next);
      if (depth < kDeepest && IsRom(start)) Go(w, start, 0, depth + 1);
      return;
    } else if (talk && code == 0xE9) {
      return;
    }
    at += size - 1;
  }
}

/* ---- Text ---- */

/* The translation's letters. A second alphabet, in italics, is for people with an accent. */
static const char *Letter(uint8_t code) {
  static char one[2];
  static const char kSigns[] = "&>/':."; /* from $96 */
  char c = 0;
  if (code == 0 || code == 0xCF) c = ' ';
  else if (code <= 0x0A) c = (char)('0' + code - 1);
  else if (code <= 0x24) c = (char)('A' + code - 0x0B);
  else if (code <= 0x3E) c = (char)('a' + code - 0x25);
  else if (code == 0x3F) c = ',';
  else if (code == 0x5A) c = '-';
  else if (code == 0x5B) return "¥";
  else if (code == 0x5C) return "Macca ";
  else if (code >= 0x44 && code <= 0x59) c = (char)('A' + code - 0x44);
  else if (code >= 0x5D && code <= 0x60) c = (char)('W' + code - 0x5D);
  else if (code >= 0x61 && code <= 0x78) c = (char)('a' + code - 0x61);
  else if (code >= 0x79 && code <= 0x7B) c = (char)('x' + code - 0x79);
  else if (code == 0x94) c = '!';
  else if (code == 0x95) c = '?';
  else if (code >= 0x96 && code <= 0x9B) c = kSigns[code - 0x96];
  else if (code == 0xA7) return "MAG";
  one[0] = c;
  return one;
}

typedef struct Text {
  int length;
  char text[kPascalMaxText];
} Text;

static void Add(Text *t, const char *text) {
  const size_t size = strlen(text);
  if (t->length + size >= sizeof(t->text)) return;
  memcpy(t->text + t->length, text, size + 1);
  t->length += (int)size;
}

/* ---- Side by side ---- */

typedef struct Unit {
  PascalPatchPiece *piece;
  int from;          /* event */
  int length, room, hold;
  int box;           /* which of the boxes, where the message has several */
  bool new_line;     /* it does not go on in the line of the piece before */
  bool speaker, waits, rows;
} Unit;

typedef struct Page {
  int length;
  bool speaker;
  char *text;
} Page;

static int Compare(const void *a, const void *b) {
  const uint32_t x = ((const PascalPatchPiece *)a)->address, y = ((const PascalPatchPiece *)b)->address;
  return (x > y) - (x < y);
}

static bool Within(const Event *e, const PascalPatchPiece *p) {
  return (e->at >= p->address && e->at < p->address + p->length) ||
         (e->outer >= p->address && e->outer < p->address + p->length);
}

/* The lines the box has when the message itself does not say. In a battle it has two. */
static int UsualRoom(const Walk *w) {
  if (w->mode == kTalk || (w->set == 3 && w->group < 2)) return 2;
  return w->mode == kStory ? 3 : 4;
}

/* The pieces of our script in this message. Marks the commands between them. */
static int FindUnits(Walk *w, PascalPatchPiece *pieces, int count, Unit *unit) {
  enum { kColon = 0x9A, kBlank = 0xCF };
  int found = 0, room = UsualRoom(w);
  int box = 0, line = 0, start = 0; /* the lines of the box so far, and those before its first piece */
  bool new_line = true;
  for (int i = 0; i < w->count;) {
    Event *e = &w->event[i];
    if (e->kind == kBreak && w->mode == kStory && EventByte(e, 0) == 0xD4) room = EventByte(e, 1);
    if (e->kind == kBreak || (w->mode == kCredits && EventByte(e, 0) == 0xE6)) box++, line = 0;
    if (e->kind == kLine) line++, new_line = true;
    PascalPatchPiece *piece = NULL;
    if (e->kind <= kPhrase && found < kMaxUnits) {
      PascalPatchPiece key = {.address = e->at};
      piece = bsearch(&key, pieces, (size_t)count, sizeof(*pieces), Compare);
      /* Several keys may begin at one address, the longest first or last. */
      while (piece && piece + 1 < pieces + count && piece[1].address == e->at &&
             piece[1].length > piece->length) piece++;
    }
    if (!piece) {
      e->anchor = IsAnchor(w->mode, e);
      i++;
      continue;
    }
    if (!found || unit[found - 1].box != box) start = line;
    Unit *u = &unit[found++];
    *u = (Unit){.piece = piece, .from = i, .box = box, .new_line = new_line};
    new_line = false;
    int lines = 1, last = 0, text_end = i, indented = 0;
    bool first_line = true;
    for (; i < w->count && Within(&w->event[i], piece); i++) {
      const Event *in = &w->event[i];
      if (in->kind <= kPhrase) text_end = i + 1;
      if (in->kind == kLetter) u->length++, last = in->bytes[0] != 0xCF && in->bytes[0] ? in->bytes[0] : last;
      if (in->kind == kInserted) u->length += 4, last = 0;
      if (in->kind == kLine) {
        if (first_line) u->speaker = last == kColon;
        first_line = false;
        lines++;
        new_line = true;
      } else if (in->kind <= kPhrase) {
        indented += new_line && in->kind == kLetter && in->bytes[0] == kBlank;
        new_line = false;
      }
    }
    for (int k = text_end; k < i && w->mode != kStory && w->mode != kTalk; k++) w->event[k].anchor =
        IsAnchor(w->mode, &w->event[k]);
    line += lines - 1;
    u->rows = indented > 1;
    u->room = (line + 1 > room ? line + 1 : room) - start;
    /* A sound or a pause may come before the game waits. */
    int next = i;
    while (next < w->count && w->event[next].kind == kCommand) next++;
    const uint8_t close = next < w->count ? EventByte(&w->event[next], 0) : 0;
    u->waits = (w->mode == kStory && close == 0xFC) || (w->mode == kTalk && close == 0xF3) ||
               w->mode == kEnding || w->mode == kCredits;
    for (int k = i; w->mode == kStory && k < next; k++)
      if (EventByte(&w->event[k], 0) == 0xFE && EventByte(&w->event[k], 1) == 0x07)
        u->hold += EventByte(&w->event[k], 2);
    if (close != 0xFA) u->hold = 0;
  }
  return found;
}

/* Finds the commands that both have, in the same order. */
static void MatchCommands(Walk *a, Walk *b) {
  static int x[kMaxEvents], y[kMaxEvents];
  int n = 0, m = 0;
  for (int i = 0; i < a->count; i++) if (a->event[i].anchor) x[n++] = i;
  for (int i = 0; i < b->count; i++) if (IsAnchor(b->mode, &b->event[i])) y[m++] = i;
  uint16_t *best = calloc((size_t)(n + 1) * (size_t)(m + 1), sizeof(*best));
  if (!best) return;
#define BEST(i, j) best[(size_t)(i) * (size_t)(m + 1) + (size_t)(j)]
#define SAME(i, j) (a->event[x[i]].size == b->event[y[j]].size && \
                    !memcmp(a->event[x[i]].bytes, b->event[y[j]].bytes, a->event[x[i]].size))
  for (int i = n - 1; i >= 0; i--)
    for (int j = m - 1; j >= 0; j--)
      BEST(i, j) = SAME(i, j) ? BEST(i + 1, j + 1) + 1
                 : BEST(i + 1, j) > BEST(i, j + 1) ? BEST(i + 1, j) : BEST(i, j + 1);
  for (int i = 0, j = 0; i < n && j < m;) {
    if (SAME(i, j)) a->event[x[i]].match = y[j], i++, j++;
    else if (BEST(i + 1, j) >= BEST(i, j + 1)) i++;
    else j++;
  }
#undef BEST
#undef SAME
  free(best);
}

static void AddPage(Page *page, int *count, Text *t) {
  bool any = false;
  for (const char *s = t->text; *s; s++) any |= *s != ' ' && *s != '\n';
  if (any && *count < kMaxUnits) {
    Page *p = &page[(*count)++];
    *p = (Page){.length = t->length, .speaker = PascalPages_HasSpeaker(t->text), .text = malloc((size_t)t->length + 1)};
    if (p->text) memcpy(p->text, t->text, (size_t)t->length + 1);
    else (*count)--;
  }
  t->length = 0;
  t->text[0] = 0;
}

/* The English pages between two events. With `sentences`, every sentence is one. */
static int FindPages(const Walk *w, int from, int to, bool sentences, Page *page) {
  static Text t;
  int count = 0;
  t.length = 0, t.text[0] = 0;
  for (int i = from; i < to; i++) {
    const Event *e = &w->event[i];
    if (e->kind == kLetter) {
      const bool blank = e->bytes[0] == 0xCF;
      if (sentences && blank && t.length && strchr(".!?", t.text[t.length - 1])) AddPage(page, &count, &t);
      Add(&t, Letter(e->bytes[0]));
    } else if (e->kind == kInserted) {
      const char *ins = InsertName(w->mode, EventByte(e, 0), EventByte(e, 1));
      if (ins) Add(&t, "{"), Add(&t, ins), Add(&t, "}");
    } else if (e->kind == kLine) {
      if (sentences && t.length && strchr(".!?", t.text[t.length - 1])) AddPage(page, &count, &t);
      else Add(&t, "\n");
    } else if (e->kind == kBreak) {
      AddPage(page, &count, &t);
    }
  }
  AddPage(page, &count, &t);
  return count;
}

/* Deals the pages out to the units, in order and at least one each, so that the lengths
 * match best. `first` receives each unit's first page. */
static int Deal(const Unit *unit, int units, const Page *page, int pages, int *first) {
  enum { kNever = 1 << 28, kWrongSpeaker = 40 };
  int japanese = 1, english = 1;
  for (int i = 0; i < units; i++) japanese += unit[i].length;
  for (int i = 0; i < pages; i++) english += page[i].length;
  int *cost = malloc((size_t)(units + 1) * (size_t)(pages + 1) * 2 * sizeof(*cost));
  if (!cost) return kNever;
  int *from = cost + (units + 1) * (pages + 1);
#define AT(table, u, p) table[(u) * (pages + 1) + (p)]
  for (int u = 0; u <= units; u++)
    for (int p = 0; p <= pages; p++) {
      AT(cost, u, p) = u || p ? kNever : 0;
      int length = 0;
      for (int start = p - 1; u && start >= u - 1; start--) {
        length += page[start].length;
        const int before = AT(cost, u - 1, start);
        if (before >= kNever) continue;
        const int total = before + abs(length - unit[u - 1].length * english / japanese) +
                          (unit[u - 1].speaker != page[start].speaker) * kWrongSpeaker;
        if (total < AT(cost, u, p)) AT(cost, u, p) = total, AT(from, u, p) = start;
      }
    }
  const int result = AT(cost, units, pages);
  for (int u = units, p = pages; u && result < kNever; u--) p = first[u - 1] = AT(from, u, p);
#undef AT
  free(cost);
  return result;
}

static void Assign(const Unit *unit, int units, const Walk *english, int from, int to) {
  static Page page[kMaxUnits];
  static int first[kMaxUnits + 1];
  int pages = FindPages(english, from, to, false, page);
  if (pages && pages < units) {
    for (int i = 0; i < pages; i++) free(page[i].text);
    pages = FindPages(english, from, to, true, page);
  }
  if (!pages) return;
  /* With fewer sentences than pieces, the last ones share the last sentence. */
  const int own = units < pages ? units : pages;
  const int cost = Deal(unit, own, page, pages, first) / own + (units - own) * 100;
  first[own] = pages;
  for (int i = 0; i < units; i++) {
    const int k = i < own ? i : own - 1;
    PascalPatchPiece *piece = unit[i].piece;
    if (piece->english && piece->cost <= cost) continue;
    char *text[kMaxUnits];
    int count = 0;
    for (int p = first[k]; p < first[k + 1]; p++) text[count++] = page[p].text;
    char *made = PascalPages_Set(text, count, piece->room, piece->waits, piece->rows);
    if (!made) continue;
    if (i >= own && unit[i].box == unit[i - 1].box) *made = 0; /* it is already there */
    if (strlen(made) == 1) *made = 0; /* the full stop after what the piece before says, or a slip */
    free(piece->english);
    piece->english = made, piece->cost = cost;
  }
  for (int i = 0; i < pages; i++) free(page[i].text);
}

static void Align(Walk *japanese, Walk *english, PascalPatchPiece *pieces, int count) {
  static Unit unit[kMaxUnits];
  const int units = FindUnits(japanese, pieces, count, unit);
  if (!units) return;
  MatchCommands(japanese, english);
  int done = 0, from = 0;
  for (int i = 0; i <= japanese->count && done < units; i++) {
    if (i < japanese->count && japanese->event[i].match < 0) continue;
    const int to = i < japanese->count ? japanese->event[i].match : english->count;
    int next = done;
    while (next < units && unit[next].from < i) next++;
    if (next > done) Assign(unit + done, next - done, english, from, to);
    done = next, from = to;
  }
}

/* In the lists of common phrases a few have lost their end mark, and run on into the next one. */
static uint32_t PhraseEnd(const Walk *w, uint32_t at, int size) {
  uint32_t end = 0;
  for (int i = 0; i < size; i++) {
    const uint32_t other = Message(w, i);
    if (other > at && (!end || other < end)) end = other;
  }
  return end;
}

static void NoteBoxes(Walk *w, PascalPatchPiece *pieces, int count) {
  static Unit unit[kMaxUnits];
  for (int i = FindUnits(w, pieces, count, unit) - 1; i >= 0; i--) {
    PascalPatchPiece *piece = unit[i].piece;
    /* One that is shown in several places must fit the smallest of its boxes. */
    piece->waits = unit[i].waits && (!piece->room || piece->waits);
    piece->hold = unit[i].hold;
    piece->rows = unit[i].rows;
    piece->room = piece->room && piece->room < unit[i].room ? piece->room : unit[i].room;
  }
}

/* Puts a page break before the English. */
static void MoveToNextPage(PascalPatchPiece *piece) {
  const size_t size = strlen(piece->english) + 1;
  char *moved = malloc(size + 1);
  if (!moved) return;
  *moved = '\f';
  memcpy(moved + 1, piece->english, size);
  free(piece->english);
  piece->english = moved;
}

/* Marks the pieces without English that have none beside them either. */
static void MarkAlone(Walk *w, PascalPatchPiece *pieces, int count) {
  static Unit unit[kMaxUnits];
  const int units = FindUnits(w, pieces, count, unit);
  for (int i = 0, next; i < units; i = next) {
    bool english = false;
    for (next = i; next < units && unit[next].box == unit[i].box; next++)
      english |= unit[next].piece->english && *unit[next].piece->english;
    /* In the endings nothing else takes the place of a text. */
    for (int k = i; k < next; k++) unit[k].piece->alone |= !english || w->mode == kEnding || w->mode == kCredits;
  }
}

static void DivideBoxes(Walk *w, PascalPatchPiece *pieces, int count) {
  static Unit unit[kMaxUnits];
  const int units = FindUnits(w, pieces, count, unit);
  Text page = {0};    /* what the box shows so far */
  bool turned = false; /* that has more pages */
  for (int i = 0; i < units; i++) {
    PascalPatchPiece *piece = unit[i].piece;
    if (!i || unit[i].box != unit[i - 1].box) page = (Text){0}, turned = false;
    /* What is not translated there stays our own, which is short. */
    if (!piece->english || !*piece->english || *piece->english == '\f') continue;
    Text begin = {0}, joined = page;
    Add(&begin, piece->english);
    begin.text[strcspn(begin.text, "\f")] = 0;
    if (page.length) Add(&joined, unit[i].new_line ? "|" : " ");
    Add(&joined, begin.text);
    if (page.length && (turned || !PascalPages_Fits(joined.text, unit[i].room))) {
      MoveToNextPage(piece);
      page = (Text){0};
      Add(&page, begin.text);
    } else {
      page = joined;
    }
    turned = strchr(piece->english + 1, '\f') != NULL;
  }
}

typedef enum Task { kRead, kBoxes, kAlone, kDivide } Task;

/* Walks every message of the original, to read with its translation beside it. */
static void WalkAll(const uint8_t *stock, const uint8_t *image, PascalPatchPiece *pieces, int count, Task task) {
  enum { kFirstOrdinary = 0x1D, kLastOrdinary = 0x1F }; /* groups of set 2 that are not demon talk */
  static Walk japanese, english;
  for (int set = 0; set < kSets; set++)
    for (int group = 0; group < kSet[set].count; group++) {
      const int size = GroupSize(stock, set, group);
      const int mode = set == 2 && (group < kFirstOrdinary || group > kLastOrdinary) ? kTalk : kStory;
      for (int i = 0; i < size; i++) {
        /* The lists of common phrases are not messages themselves. */
        if (task == kAlone && set % 2 == 0 && !group) continue;
        japanese = (Walk){.image = stock, .mode = mode, .set = set, .group = group};
        if (task != kRead) {
          Go(&japanese, Message(&japanese, i), 0, 0);
          (task == kBoxes ? NoteBoxes : task == kAlone ? MarkAlone : DivideBoxes)(&japanese, pieces, count);
          continue;
        }
        english = (Walk){.image = image, .mode = mode, .set = set, .group = group};
        const uint32_t at = EnglishMessage(image, set, group, i);
        if (!IsAdded(at)) continue;
        if (group == 0 && set % 2 == 0) english.end = PhraseEnd(&english, at, size);
        Go(&japanese, Message(&japanese, i), 0, 0);
        Go(&english, at, 0, 0);
        Align(&japanese, &english, pieces, count);
      }
    }
  /* The endings, the credits and the last scene, by the addresses in the code that reads them. */
  static const struct { uint32_t base, offset; int less, mode; } kScenes[] = {
    {0x0FEBC1, 0, 0, kEnding}, {0x0FEBC1, 0x0FE9A7, 0, kEnding}, {0x0FEBC1, 0x0FE953, 0, kEnding},
        {0x0FF5D6, 0, 0, kCredits},
    {0x0FF437, 0, 0, kEnding}, {0x0FF437, 0x0FF310, 0x0FF313, kEnding}};
  for (size_t i = 0; i < sizeof(kScenes) / sizeof(kScenes[0]); i++) {
    Walk *const walks[] = {&japanese, &english};
    for (int k = 0; k < (task == kRead ? 2 : 1); k++) {
      Walk *w = walks[k];
      *w = (Walk){.image = k ? image : stock, .mode = kScenes[i].mode};
      uint32_t at = Long(w->image, kScenes[i].base);
      if (kScenes[i].offset) at += Word(w->image, kScenes[i].offset);
      if (kScenes[i].less) at -= Word(w->image, (uint32_t)kScenes[i].less);
      if (IsRom(at)) Go(w, at, 0, 0);
    }
    if (task == kRead) Align(&japanese, &english, pieces, count);
    else (task == kBoxes ? NoteBoxes : task == kAlone ? MarkAlone : DivideBoxes)(&japanese, pieces, count);
  }
}

void PascalPatchText_Read(const uint8_t *stock, const uint8_t *image, PascalPatchPiece *pieces, int count) {
  WalkAll(stock, image, pieces, count, kRead);
}

void PascalPatchText_Boxes(const uint8_t *stock, PascalPatchPiece *pieces, int count) {
  WalkAll(stock, NULL, pieces, count, kBoxes);
}

void PascalPatchText_Share(const uint8_t *stock, PascalPatchPiece *pieces, int count) {
  WalkAll(stock, NULL, pieces, count, kAlone);
  for (int i = 0; i < count; i++)
    if (!pieces[i].english && !pieces[i].alone) pieces[i].english = calloc(1, 1);
  WalkAll(stock, NULL, pieces, count, kDivide);
}

static char *ReadLine(const uint8_t *image, uint32_t address, bool sentence) {
  enum { kLongest = 40, kYen = 0x5B };
  Text t = {0};
  bool whole = false;
  for (int i = 0; i < kLongest; i++) {
    const uint8_t code = Byte(image, address + (uint32_t)i);
    if (code >= 0xD0 || (code == kYen && !sentence) || (code == 0xCF && t.length &&
                                                        Byte(image, address + (uint32_t)i + 1) == 0xCF)) break;
    Add(&t, Letter(code));
    if (sentence && (whole = strchr(".!?", *Letter(code)) != NULL)) break;
  }
  PascalPages_Reflow(t.text, false);
  if (!*t.text || (sentence && !whole)) return NULL;
  char *copy = malloc(strlen(t.text) + 1);
  return copy ? strcpy(copy, t.text) : NULL;
}

char *PascalPatchText_Name(const uint8_t *image, uint32_t pointer) {
  return ReadLine(image, Near(image, pointer), false);
}

char *PascalPatchText_Line(const uint8_t *image, uint32_t address) { return ReadLine(image, address, true); }

bool PascalPatchText_Sign(const uint8_t *image, int sign, char text[kPascalSignSize]) {
  enum { kSigns = 0x07F081, kWidth = kPascalSignSize - 1, kEnd = 0xFF, kBlank = 0xCF, kA = 0xBD, kX = 0xDC, kC = 0xEB };
  static const char kFirst[] = "AB?EFHLMNORSTUW", kLast[] = "CDGIKPQVY'J";
  int n = 0;
  for (int i = 0; i < kWidth; i++) {
    const uint8_t code = Byte(image, kSigns + (uint32_t)(sign * kWidth + i));
    if (code == kEnd) break;
    if (!code || code == kBlank) continue; /* they stand in the middle */
    const char c = code == kX ? 'X' : code >= kC && code < kC + sizeof(kLast) - 1 ? kLast[code - kC]
                 : code >= kA && code < kA + sizeof(kFirst) - 1 ? kFirst[code - kA] : '?';
    if (c == '?') return false;
    text[n++] = c;
  }
  text[n] = 0;
  return n > 0;
}
