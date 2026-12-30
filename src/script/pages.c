#include "script/pages.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/menufont.h"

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

/* How wide it is in the lettering of the menus, with likely words for what the game inserts. */
static int Width(const char *text, size_t length) {
  static const struct { const char *name, *sample; } kSamples[] = {
    {"hero", "Takahiro"}, {"heroine", "Takahiro"}, {"law", "Takahiro"}, {"chaos", "Takahiro"},
        {"who", "Hinokagutsuchi"},
    {"party", "Takahiro's party"}, {"demon", "Hinokagutsuchi"}, {"item", "Masakado's Armor"}, {"skill", "Mediarahan"},
    {"class", "Divine Beast"}, {"place", "Government Bldg"}, {"drink", "Speed Cocktail"}, {"number", "10000"},
    {"mag", "MAG"}, {"ask", "10000 Macca"}};
  int width = 0;
  for (size_t i = 0; i < length; i++) {
    const char *close = text[i] == '{' ? memchr(text + i, '}', length - i) : NULL;
    for (size_t k = 0; close && k < sizeof(kSamples) / sizeof(kSamples[0]); k++) {
      const size_t size = strlen(kSamples[k].name);
      if (size != (size_t)(close - text) - i - 1 || memcmp(kSamples[k].name, text + i + 1, size)) continue;
      width += Width(kSamples[k].sample, strlen(kSamples[k].sample));
    }
    if (close) {
      i = (size_t)(close - text);
      continue;
    }
    if ((text[i] & 0xC0) == 0x80) continue; /* the rest of a letter */
    const PascalMenuGlyph *glyph = PascalMenuFont_Glyph((unsigned char)text[i] < 0x80 ? text[i] : 0xA5);
    width += (glyph ? glyph->width : 6) + kMenuFontGap;
  }
  return width;
}

/* The end of the first line of the text: src/ui/text.c breaks it at the same places. */
static const char *LineEnd(const char *text) {
  enum { kWidth = (27 - 4) * 8 + kMenuFontGap };
  const char *fits = NULL;
  for (const char *s = text;; s++) {
    if (*s && *s != ' ' && *s != '|') continue;
    if (fits && Width(text, (size_t)(s - text)) > kWidth) return fits;
    if (*s != ' ') return s;
    fits = s;
  }
}

static int Lines(const char *text) {
  int lines = 1;
  for (const char *end = LineEnd(text); *end; end = LineEnd(end + 1)) lines++;
  return lines;
}

/* Like src/ui/text.c, which sets lines closer when there are more than the box has. */
static bool Fits(int lines, int room) { return lines <= room || (lines - 1) * 10 + 9 <= room * 14 + 1; }

bool PascalPages_Fits(const char *text, int room) { return Fits(Lines(text), room); }

/* The game's sign for the money comes before the number, the word after it. */
static void MoveUnit(char *text, size_t cap) {
  static const char kUnit[] = " Macca";
  const size_t unit = sizeof(kUnit) - 1;
  for (char *s = text; (s = strstr(s, kUnit + 1)) != NULL; s++) {
    char *number = s + unit - 1;
    if (*number == ' ') number++;
    size_t length = *number >= '0' && *number <= '9' ? strspn(number, "0123456789,") : 0;
    if (!strncmp(number, "{number}", 8)) length = 8;
    if (!length) continue;
    const size_t rest = strlen(number + length) + 1;
    char value[16];
    snprintf(value, sizeof(value), "%.*s", (int)length, number);
    const size_t old_span = (size_t)((number + length) - s);
    const size_t new_span = strlen(value) + unit;
    if (new_span > old_span && (size_t)(s - text) + new_span + rest > cap) continue;
    memmove(s + new_span, number + length, rest);
    memcpy(s, value, strlen(value));
    memcpy(s + strlen(value), kUnit, unit);
  }
}

static int Inserts(const char *line, size_t length) {
  int count = 0;
  for (size_t i = 0; i < length; i++) count += line[i] == '{';
  return count;
}

static void PutOut(char *out, size_t *n, size_t cap, char c) {
  if (*n + 1 < cap) out[(*n)++] = c;
}

/* Their lines end at 24 letters. Keeps the ends that say something, such as the one
 * after a speaker's name, and leaves the others to our own lettering. */
void PascalPages_Reflow(char *text, bool rows) {
  enum { kTheirWidth = 24 };
  char out[kPascalMaxText] = "";
  size_t n = 0;
  int column = 0, last_line = 0, inserts = 0; /* what the last line has inserted */
  for (const char *s = text; *s;) {
    const size_t line = strcspn(s, "\n");
    size_t from = 0, to = line;
    while (from < to && s[from] == ' ') from++;
    while (to > from && s[to - 1] == ' ') to--;
    if (to > from) {
      int word = 0;
      for (size_t i = from; i < to && s[i] != ' '; i++) word++;
      const int more = Inserts(s + from, to - from);
      /* Such as a new sentence although there was room, or the next row of a list. */
      const bool keep = n && (out[n - 1] == ':' || s[from] == '>' ||
                              (!inserts && last_line + 1 + word < kTheirWidth && strchr(".!?\"", out[n - 1])) ||
                              (inserts > 1 && more > 1 && out[n - 1] != ',') ||
                              (rows && out[n - 1] != ',' && (last_line + 1 + word < kTheirWidth || s[from] == '-')));
      const bool divided = n > 1 && out[n - 1] == '-' && out[n - 2] != '-' && out[n - 2] != ' ';
      if (n && (keep || !divided)) PutOut(out, &n, sizeof(out), keep ? '|' : ' ');
      if (rows && keep && isalpha((unsigned char)s[from]) && isalpha((unsigned char)s[to - 1])) {
        PutOut(out, &n, sizeof(out), ' ');
        PutOut(out, &n, sizeof(out), ' ');
      }
      column = 0;
      bool inserted = false;
      for (size_t i = from; i < to; i++) {
        if (s[i] == ' ' && n > 0 && out[n - 1] == ' ') continue;
        PutOut(out, &n, sizeof(out), s[i]);
        inserted = s[i] == '{' || (inserted && s[i] != '}');
        column += s[i] == '{' ? 8 : !inserted && s[i] != '}';
      }
      last_line = column;
      inserts = more;
    }
    s += line + (s[line] != 0);
  }
  out[n] = 0;
  memcpy(text, out, n + 1);
  MoveUnit(text, kPascalMaxText);
}

/* Whether it begins with who speaks. */
bool PascalPages_HasSpeaker(const char *text) {
  const char *end = strpbrk(text, "|\n");
  return end && end > text && end[-1] == ':';
}

/* Where to divide a text that is too long for the box: after a sentence, or else after a part
 * of one, if either fills a good part of the page. No few words are left over for the next one. */
static const char *PageEnd(const char *text, int room) {
  enum { kFew = 24 };
  const char *end = text, *sentence = NULL, *row = NULL, *part = NULL, *middle = NULL;
  const size_t length = strlen(text);
  for (int lines = 0; *end && Fits(lines + 1, room); lines++) end = LineEnd(end + (end > text));
  const size_t page = (size_t)(end - text);
  for (const char *s = text + 1; s <= end; s++) {
    if (*s != ' ' && *s != '|') continue;
    if (strchr(".!?", s[-1])) sentence = s;
    if (*s == '|') row = s;
    if (strchr(",;:-", s[-1])) part = s;
    if ((size_t)(s - text) <= length / 2 || !middle) middle = s;
  }
  if (sentence && (size_t)(sentence - text) * 2 > page) return sentence;
  if (row && (size_t)(row - text) * 2 > page) return row;
  if (part && (size_t)(part - text) * 2 > page) return part;
  return length - page < kFew && middle ? middle : end;
}

/* Sets the pages anew so that each fits the box: ours hold more than theirs. Where the
 * game does not wait for the player, all of it goes together if it can. */
char *PascalPages_Set(char *const *page, int count, int room, bool waits, bool rows) {
  if (room < 1) room = 1;
  Text all = {0};
  int from = 0; /* where the last page begins */
  for (int i = 0; i < count; i++) {
    char text[kPascalMaxText];
    snprintf(text, sizeof(text), "%s", page[i]);
    PascalPages_Reflow(text, rows);
    if (!*text) continue;
    if (all.length) {
      Text joined = all;
      const char *before = strrchr(all.text + from, '|');
      before = before ? before + 1 : all.text + from;
      const bool list = Inserts(before, strlen(before)) > 1 && Inserts(text, strcspn(text, "|")) > 1;
      Add(&joined, PascalPages_HasSpeaker(text) || list ? "|" : " ");
      Add(&joined, text);
      if (Fits(Lines(joined.text + from), room) && (!waits || !PascalPages_HasSpeaker(text))) {
        all = joined;
        continue;
      }
      Add(&all, "\f");
      from = all.length;
    }
    const char *rest = text;
    while (*rest && !Fits(Lines(rest), room)) {
      const char *end = PageEnd(rest, room);
      if (end <= rest) end = LineEnd(rest);
      char part[kPascalMaxText];
      snprintf(part, sizeof(part), "%.*s", (int)(end - rest), rest);
      Add(&all, part);
      if (!*end) {
        rest = end;
        break;
      }
      Add(&all, "\f");
      from = all.length;
      rest = end + 1;
    }
    Add(&all, rest);
  }
  if (!all.length) return NULL;
  char *copy = malloc((size_t)all.length + 1);
  if (copy) memcpy(copy, all.text, (size_t)all.length + 1);
  return copy;
}
