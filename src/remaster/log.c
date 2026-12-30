#include "remaster/log.h"

#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "ui/cells.h"

enum { kLines = 240, kLength = 256 };

static char s_lines[kLines][kLength];
static int s_count, s_next, s_language = -1;

int PascalLog_Count(void) { return s_count; }

const char *PascalLog_Line(int index) {
  return index < 0 || index >= s_count ? "" : s_lines[(s_next - 1 - index + 2 * kLines) % kLines];
}

static size_t Utf8Cut(const char *text, size_t length, size_t max_bytes) {
  if (length <= max_bytes) return length;
  size_t cut = max_bytes;
  while (cut > 0 && ((unsigned char)text[cut] & 0xC0) == 0x80) cut--;
  return cut;
}

static void Add(const char *text, size_t length) {
  enum { kPointer = 0x97 }; /* the same sign as one of the game's characters */
  while (length && (*text == ' ' || *text == '>')) text++, length--;
  while (length && PascalCell_At(text) && (PascalCell_Tile(PascalCell_At(text)) == kPointer ||
                                           PascalCell_Tile(PascalCell_At(text)) == kPascalBlank))
    text += kPascalCell_Bytes, length -= kPascalCell_Bytes;
  length = Utf8Cut(text, length, kLength - 1);
  if (!length) return;
  snprintf(s_lines[s_next], kLength, "%.*s", (int)length, text);
  s_next = (s_next + 1) % kLines;
  if (s_count < kLines) s_count++;
}

/* Whether a line stands in a text as a line of its own. */
static bool Has(const char *text, const char *line, size_t length) {
  for (const char *at = text; *at; at += strcspn(at, "\n"), at += *at == '\n')
    if (strcspn(at, "\n") == length && !memcmp(at, line, length)) return true;
  return false;
}

/* Windows keep their upper lines while new ones come in below, and several can be open, so only what no window had the
 * last time counts. What was there last is kept while there is nothing. */
static int s_window_counts[2], s_window_now;

void PascalLog_Forget(bool clear_all) {
  s_window_counts[0] = s_window_counts[1] = 0;
  s_window_now = 0;
  s_language = -1;
  if (clear_all) s_count = s_next = 0;
}

void PascalLog_Note(const PascalPage *page) {
  enum { kWindows = 4 };
  static char texts[2][kWindows][kPascalMaxEnglish];
  const int language = (g_pascal_config.english != 0) | ((int)PascalScript_Version() << 1);
  const bool switched = s_language >= 0 && s_language != language;
  s_language = language;
  if (page->buttons) return; /* only asks for a command */
  const int before = s_window_now, after = !s_window_now;
  s_window_counts[after] = 0;
  for (int i = 0; i < page->lines; i++) {
    const PascalLabel *m = page->line[i].message;
    if (!m || m->shown < (int)strlen(m->english)) continue;
    if (page->cursor_line > i && page->cursor_line < i + m->rows) continue; /* a menu */
    for (const char *at = m->english; !switched && *at; at += strcspn(at, "\n"), at += *at == '\n') {
      const size_t length = strcspn(at, "\n");
      bool old = false;
      for (int k = 0; k < s_window_counts[before] && !old; k++) old = Has(texts[before][k], at, length);
      if (!old) Add(at, length);
    }
    if (s_window_counts[after] < kWindows)
      snprintf(texts[after][s_window_counts[after]++], kPascalMaxEnglish, "%s", m->english);
  }
  if (s_window_counts[after] || switched) s_window_now = after;
}
