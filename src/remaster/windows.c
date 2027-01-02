#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/alignment.h"
#include "game/describe.h"
#include "game/items.h"
#include "patches/battle_names.h"
#include "patches/demon_memory.h"
#include "patches/roster.h"
#include "remaster/lower.h"
#include "remaster/ui.h"
#include "snes/ppu.h"
#include "ui/cells.h"
#include "ui/name_hint.h"
#include "ui/panels.h"

/* The game's windows: what somebody says, and lists to choose from. */

enum { kPad = 28, kTextSize = 36, kRowSize = 32, kRowHeight = 46, kColumnWidth = 28, kHeadingSize = 28,
       kPagesHeight = 52 };

/* A row of a list: pieces of the game's line, or a line out of a longer text. */
typedef struct Row {
  const PascalLine *line;
  char text[96];
  bool chosen;
  int at; /* in the page's lines, as the cursor is */
} Row;

typedef struct Content {
  char message[kPascalMaxEnglish];
  int shown;       /* of the message, while it is being typed */
  int action_end;  /* > 0 when the top line is the battle action being resolved */
  int rows;
  Row row[kPascalLines + 12];
  int chosen;      /* the row the cursor is on, or -1 */
  bool list; /* a menu that is one text */
} Content;

typedef struct BattleAction {
  bool active, has_outcome, has_stale, english;
  unsigned version;
  int turn, actor, group, msg;
  char text[kPascalMaxEnglish];
  char last_shown[kPascalMaxEnglish];
  char stale[kPascalMaxEnglish];
  int tint_count;
  struct { size_t from, to; uint32_t color; } tints[4];
} BattleAction;

static BattleAction s_action;
static struct { char text[kPascalMaxEnglish]; int cursor, frame; bool list; } s_asked;
static int TintNames(const char *text, bool header, PascalTint *tints, int most);

static int Utf8Aligned(const char *text, int shown) {
  if (shown <= 0) return 0;
  const int full = (int)strlen(text);
  if (shown >= full) return full;
  while (shown > 0 && ((unsigned char)text[shown] & 0xC0) == 0x80) shown--;
  return shown;
}

static bool IsBattleAction(int group, int msg) {
  if (group == 0) return msg == 0x29 || msg == 0x2A || msg == 0x3E || msg == 0x3F || (msg >= 0x99 && msg <= 0xC7);
  return msg == 0x11 || msg == 0x16 || msg == 0x2A || (msg >= 0x2E && msg <= 0x32) || msg == 0x38 || msg == 0x39;
}

static bool IsBattleClear(int group, int msg) {
  if (group == 0) return msg < 0x29 || (msg >= 0x2E && msg <= 0x3D);
  return msg <= 0x10 || (msg >= 0x1D && msg <= 0x29) || (msg >= 0x2B && msg <= 0x2D) || msg == 0x33 || msg == 0x36;
}

/* Extracts the lower battle-event line below the top enemy-count line. False if only the header or a list is up. */
static bool ExtractBattleEvent(const PascalPage *page, char *out, size_t size, int *shown) {
  if (!page->lines || !page->line[0].message) return false;
  for (int i = 0; i < page->lines; i++)
    if (!page->line[i].message && !page->line[i].covered) return false;
  for (int i = page->lines - 1; i > 0; i--) {
    const PascalLabel *m = page->line[i].message;
    if (!m) continue;
    snprintf(out, size, "%s", m->english);
    *shown = m->shown;
    return true;
  }
  const PascalLabel *m = page->line[0].message;
  const char *nl = strchr(m->english, '\n');
  if (!nl) return false;
  const int prefix = (int)(nl + 1 - m->english);
  snprintf(out, size, "%s", nl + 1);
  *shown = m->shown > prefix ? m->shown - prefix : 0;
  return true;
}

static void SaveActionTints(const char *text) {
  PascalTint found[4];
  s_action.tint_count = TintNames(text, false, found, 4);
  for (int i = 0; i < s_action.tint_count; i++) {
    s_action.tints[i].from = (size_t)(found[i].from - text);
    s_action.tints[i].to = (size_t)(found[i].to - text);
    s_action.tints[i].color = found[i].color;
  }
}

/* Keeps the attack or skill being resolved on the top line while its outcomes step through the second line. */
static bool ReadBattleAction(const PascalPage *page, Content *c) {
  enum { kMode = 0x0400, kInBattle = 0x0040, kActing = 0x0518, kTurn = 0x0548,
         kMessage = 0x0A22, kGroup = 0x0A24, kSet = 0x0A26, kTalking = 0x0A3C };
  const unsigned version = PascalScript_Version();
  const bool english = g_pascal_config.english != 0;
  if (s_action.version != version || s_action.english != english) {
    memset(&s_action, 0, sizeof(s_action));
    s_action.version = version;
    s_action.english = english;
  }
  char line[kPascalMaxEnglish];
  int line_shown = 0;
  if (!(g_ram[kMode] & kInBattle) || page->cursor_line >= 0 ||
      page->coming != kPascalComing_Nothing || g_ram[kTalking]) {
    s_action.active = false;
    s_action.has_stale = ExtractBattleEvent(page, s_action.stale, sizeof(s_action.stale), &line_shown);
    return false;
  }
  for (int i = 0; i < page->lines; i++)
    if (!page->line[i].message && !page->line[i].covered) {
      s_action.active = false;
      return false;
    }
  const bool has_event = ExtractBattleEvent(page, line, sizeof(line), &line_shown);
  const int set = g_ram[kSet], group = g_ram[kGroup], msg = g_ram[kMessage] | g_ram[kMessage + 1] << 8;
  const bool clear = page->buttons || set != 3 || group > 1 || IsBattleClear(group, msg);
  const bool action = !clear && IsBattleAction(group, msg);
  if (!has_event) {
    if (clear) s_action.active = false;
    if (!s_action.active) return false;
    snprintf(c->message, sizeof(c->message), "%s", s_action.text);
    c->shown = c->action_end = (int)strlen(c->message);
    return true;
  }
  if (clear) {
    if (!s_action.active || strcmp(line, s_action.last_shown)) {
      s_action.active = false;
      s_action.has_stale = true;
      snprintf(s_action.stale, sizeof(s_action.stale), "%s", line);
      return false;
    }
  } else if (action) {
    if (!s_action.active && s_action.has_stale && !strcmp(line, s_action.stale)) return false;
    if (!s_action.active || !s_action.has_outcome || strcmp(line, s_action.last_shown)) {
      const bool changed = !s_action.active || s_action.has_outcome || strcmp(line, s_action.text);
      s_action.active = true;
      s_action.has_outcome = false;
      s_action.has_stale = false;
      s_action.turn = g_ram[kTurn] | g_ram[kTurn + 1] << 8;
      s_action.actor = g_ram[kActing] | g_ram[kActing + 1] << 8;
      s_action.group = group;
      s_action.msg = msg;
      snprintf(s_action.text, sizeof(s_action.text), "%s", line);
      snprintf(s_action.last_shown, sizeof(s_action.last_shown), "%s", line);
      if (changed) SaveActionTints(s_action.text);
      snprintf(c->message, sizeof(c->message), "%s", s_action.text);
      c->action_end = (int)strlen(c->message);
      c->shown = line_shown;
      return true;
    }
  } else if (!s_action.active) {
    return false;
  }
  if (!s_action.has_outcome && !strcmp(line, s_action.text)) {
    snprintf(c->message, sizeof(c->message), "%s", s_action.text);
    c->shown = c->action_end = (int)strlen(c->message);
    return true;
  }
  s_action.has_outcome = true;
  snprintf(s_action.last_shown, sizeof(s_action.last_shown), "%s", line);
  const int len = snprintf(c->message, sizeof(c->message), "%s", s_action.text);
  c->action_end = len;
  snprintf(c->message + len, sizeof(c->message) - (size_t)len, "\n%s", line);
  c->shown = len + 1 + line_shown;
  return true;
}

static void AddRow(Content *c, const PascalLine *line, const char *text, int length, bool chosen, int at) {
  if (c->rows >= (int)(sizeof(c->row) / sizeof(*c->row))) return;
  Row *r = &c->row[c->rows];
  r->line = line;
  snprintf(r->text, sizeof(r->text), "%.*s", length, text ? text : "");
  r->chosen = chosen;
  r->at = at;
  if (chosen) c->chosen = c->rows;
  c->rows++;
}

/* The line of a question's cursor. The game takes it away once an answer is chosen, but leaves the question for a
 * moment: then it is where it was. */
static int QuestionCursor(const PascalPage *page, const PascalLabel *m, int index, bool *list) {
  enum { kSkipped = 8 };
  int cursor = page->cursor_line - index;
  if (cursor > 0 && cursor < m->rows) {
    snprintf(s_asked.text, sizeof(s_asked.text), "%s", m->english);
    s_asked.cursor = cursor;
    s_asked.list = page->menu;
  } else if (page->cursor_line >= 0 || strcmp(s_asked.text, m->english) || snes_frame_counter < s_asked.frame ||
             snes_frame_counter > s_asked.frame + kSkipped) {
    return cursor;
  }
  s_asked.frame = snes_frame_counter;
  *list = s_asked.list;
  return s_asked.cursor;
}

/* Some menus are one text: a question and its choices on the lines after it. */
static void AddMessage(Content *c, const PascalPage *page, int index) {
  const PascalLabel *m = page->line[index].message;
  const int cursor = QuestionCursor(page, m, index, &c->list);
  const char *text = m->english;
  const int shown = Utf8Aligned(text, m->shown);
  size_t used = strlen(c->message);
  /* A slow one that is not finished yet: the heading, and what is there of the lines below it. */
  if (page->coming == kPascalComing_List || page->coming == kPascalComing_Question) {
    const int first = index ? 0 : (int)strcspn(text, "\n");
    if (!index) {
      snprintf(c->message, sizeof(c->message), "%.*s", first, text);
      c->shown = Utf8Aligned(c->message, shown < first ? shown : first);
    }
    for (int at = index ? 0 : first + 1; at < shown && page->coming == kPascalComing_List;) {
      const int start = at + (int)strspn(text + at, " "), length = (int)strcspn(text + start, "\n");
      if (start < shown) {
        const int slice = length < shown - start ? Utf8Aligned(text + start, shown - start) : length;
        AddRow(c, NULL, text + start, slice, false, -1);
      }
      at = start + length + 1;
    }
    return;
  }
  if (used && used + 1 < sizeof(c->message)) c->message[used++] = '\n', c->message[used] = 0;
  if (cursor <= 0 || cursor >= m->rows) {
    snprintf(c->message + used, sizeof(c->message) - used, "%s", text);
    c->shown = Utf8Aligned(c->message, (int)used + shown);
    for (int i = 0; i < page->line[index].count && m->shown >= (int)strlen(text); i++) {
      const PascalPiece *piece = &page->line[index].piece[i];
      if (!piece->figures || !piece->text) continue;
      used = strlen(c->message);
      snprintf(c->message + used, sizeof(c->message) - used, " %s", piece->text);
      c->shown = (int)strlen(c->message);
    }
    return;
  }
  for (int i = 0; *text; i++) {
    const int length = (int)strcspn(text, "\n");
    if (!i) snprintf(c->message + used, sizeof(c->message) - used, "%.*s", length, text);
    else AddRow(c, NULL, text + strspn(text, " "), length - (int)strspn(text, " "), i == cursor, index + i);
    text += length + (text[length] != 0);
  }
  c->shown = (int)strlen(c->message);
}

static void ReadContent(const PascalPage *page, Content *c) {
  memset(c, 0, sizeof(*c));
  c->chosen = -1;
  if (ReadBattleAction(page, c)) return;
  for (int i = 0; i < page->lines; i++) {
    if (page->line[i].message) AddMessage(c, page, i);
    else if (!page->line[i].covered) AddRow(c, &page->line[i], NULL, 0, i == page->cursor_line, i);
  }
}

/* The game sets it in a column of its own, well before the price. */
static bool IsMoneySign(const PascalPiece *piece) {
  return !piece->figures && piece->first == piece->last && piece->text &&
      (!strcmp(piece->text, "¥") || !strcmp(piece->text, "Macca"));
}

/* The next run of characters in a piece, from `first` on. What stands for a word is one run. */
static bool NextLetter(const PascalPiece *piece, int *first, int *last) {
  const bool word = !piece->cells || (piece->text && piece->text != piece->latin);
  while (!word && *first <= piece->last && piece->cells[*first] == kPascalBlank) ++*first;
  if (*first > piece->last) return false;
  *last = word ? piece->last : *first;
  while (*last < piece->last && piece->cells[*last + 1] != kPascalBlank) ++*last;
  return true;
}

/* Single characters with a blank between them, as in a name that is being entered. */
static bool IsSpelled(const PascalPiece *piece) {
  int first = piece->first, last;
  if (!piece->cells || first == piece->last || (piece->text && piece->text != piece->latin)) return false;
  for (; NextLetter(piece, &first, &last); first = last + 1) if (first != last) return false;
  return true;
}

static void DrawLetter(PascalPaint *p, const PascalPiece *piece, int first, int last, float size, float x, float y,
                       PascalAlign align) {
  PascalPiece letter = *piece;
  if (letter.text == piece->latin) /* a character for each column */
    snprintf(letter.latin, sizeof(letter.latin), "%.*s", last - first + 1, piece->latin + first - piece->first),
        letter.text = letter.latin;
  letter.first = first, letter.last = last;
  PascalUi_Piece(p, &letter, kPascalFace_Strong, size, x, y, 200, align, PascalTheme_Text());
}

/* The row keeps the columns of the game's line, stretched to the width of the window. */
static void DrawRow(PascalFrame *f, const Row *r, float x, float y, float w, int left, int columns) {
  PascalPaint *p = &f->paint;
  const float column = w / (float)columns;
  if (r->chosen) {
    float from = x - 12, width = w + 24;
    const int first = f->page->cursor_first, last = f->page->cursor_last;
    if (r->line && last - first < columns - 4)
      from = x + (float)(first - left) * column - (first > left ? 0 : 6),
          width = (float)(last - first + 1) * column + 6;
    if (from < x - 14) width -= x - 14 - from, from = x - 14; /* not over the frame */
    PascalUi_Cursor(p, from, y, width, kRowHeight - 4);
  }
  if (!r->line) {
    PascalPaint_Text(p, kPascalFace_Text, kRowSize, x + 10, y + 3, kPascalAlign_Left, PascalTheme_Text(), r->text);
    return;
  }
  for (int i = 0; i < r->line->count; i++) {
    const PascalPiece *piece = &r->line->piece[i];
    if (IsMoneySign(piece) && i + 1 < r->line->count && piece[1].figures) continue;
    const float start = x + (float)(piece->first - left) * column, end = x + (float)(piece->last + 1 - left) * column;
    const float next = i + 1 < r->line->count ? x + (float)(piece[1].first - left) * column : x + w;
    const bool plain = (piece->color >> 16 & 255) > 200 && (piece->color >> 8 & 255) > 200;
    const uint32_t ink = plain ? PascalTheme_Text() : piece->color;
    if (piece->figures) {
      const float width = PascalUi_Piece(p, piece, kPascalFace_Strong, kRowSize, end, y + 3, end - start + column,
                                         kPascalAlign_Right, ink);
      if (i && IsMoneySign(piece - 1)) { /* as wide as it likes, up to the name */
        const float from = i > 1 ? x + (float)(piece[-2].last + 1 - left) * column : x;
        const float sign = end - width - (piece[-1].text[0] == 'M' ? 10 : 3); /* a word needs a gap, a sign none */
        PascalUi_Piece(p, piece - 1, kPascalFace_Text, kRowSize, sign, y + 3, fmaxf(sign - from - 10, column),
                       kPascalAlign_Right, ink);
      }
    } else if (IsSpelled(piece)) {
      for (int first = piece->first, last; NextLetter(piece, &first, &last); first = last + 1)
        DrawLetter(p, piece, first, last, kRowSize, x + (float)(first - left) * column + 10, y + 3, kPascalAlign_Left);
    } else
      PascalUi_Piece(p, piece, kPascalFace_Text, kRowSize, start + 10, y + 3, fmaxf(next - start - 20, 30),
                     kPascalAlign_Left,
                     ink);
  }
}

/* Shops write a price behind the name; when the party sells, also a number. */
static bool Buying(const Row *r) {
  bool money = false;
  for (int i = 0; i < r->line->count; i++) money |= IsMoneySign(&r->line->piece[i]);
  return money && r->line->count <= 3;
}

/* The name under the cursor, for which there may be more to tell. */
static const PascalPiece *Chosen(const PascalFrame *f, const Content *c) {
  if (c->chosen < 0 || !c->row[c->chosen].line) return NULL;
  const PascalLine *line = c->row[c->chosen].line;
  for (int i = 0; i < line->count; i++)
    if (line->piece[i].thing && line->piece[i].last >= f->page->cursor_first &&
        line->piece[i].first <= f->page->cursor_last)
      return &line->piece[i];
  return NULL;
}

float PascalUi_Details(PascalPaint *p, PascalThing thing, int number, float x, float y, float w, bool paint) {
  char facts[192] = "";
  const char *words = NULL;
  if (thing == kPascalThing_Item) words = PascalDescribe_Item(number),
      PascalDescribe_ItemFacts(number, facts, sizeof(facts));
  if (thing == kPascalThing_Skill) words = PascalDescribe_Skill(number),
      PascalDescribe_SkillFacts(number, facts, sizeof(facts));
  if (!words && !*facts) return 0;
  words = PascalUi_WithSides(words);
  const char *name = PascalUi_NameOf(thing, number);
  const float top = y;
  if (paint) PascalPaint_TextFit(p, kPascalFace_Strong, 32, x, y, w, kPascalAlign_Left, PascalTheme_Gold(), name ? name
                                 : "");
  y += 44;
  if (words) y += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x, y, w, PascalTheme_Text(), words, -1, paint) + 8;
  if (*facts) y += PascalPaint_Paragraph(p, kPascalFace_Text, 24, x, y, w, PascalTheme_Dim(), PascalUi_WithSides(facts), -1,
                                           paint);
  return y - top;
}

/* What a piece of equipment would do for each of the people in the party. Returns its height. */
static float Wearers(PascalFrame *f, int number, float x, float y, float w, bool paint) {
  PascalPaint *p = &f->paint;
  enum { kParty = 0x0700, kNames = 0x0410, kNameLength = 8, kRecords = 0x1000, kWorn = 0x42, kRecordSize = 0x60,
        kPeople = 4, kPlaces = 6, kRow = 36 };
  enum { kSword = 0, kGun = 2, kDefense = 4, kEvasion = 5 }; /* of the figures */
  PascalItem item;
  if (!PascalItem_Read(number, &item) || item.type > kPascalItem_Legs) return 0;
  const float top = y;
  for (int i = 0; i < kPlaces; i++) {
    const int record = g_ram[kParty + 2 * i] | g_ram[kParty + 2 * i + 1] << 8, at = kRecords + record;
    if (record >= kPeople * kRecordSize || !(g_ram[at + 1] & 0x80) ||
        (f->page->party && !f->page->member[i].shown)) continue;
    y += kRow;
    if (!paint) continue;
    char name[48] = "";
    PascalUi_PersonName(&g_ram[kNames + kNameLength * (record / kRecordSize)], name, sizeof(name));
    const float line = y - kRow;
    float right = x + w;
    if (!PascalItem_CanWear(number, record / kRecordSize)) {
      right -= PascalPaint_Text(p, kPascalFace_Text, 24, right, line + 1, kPascalAlign_Right, PascalTheme_Dim(),
                                "cannot use");
    } else if (g_ram[at + kWorn + 2 * item.type] == number && !g_ram[at + kWorn + 2 * item.type + 1]) {
      right -= PascalPaint_Text(p, kPascalFace_Text, 24, right, line + 1, kPascalAlign_Right, PascalTheme_Law(),
                                "equipped");
    } else {
      PascalStatChange change[kPascalStatChanges];
      PascalStatPreview_Try(record, number, change);
      const int main = item.type == kPascalItem_Sword ? kSword : item.type <= kPascalItem_Bullets ? kGun : kDefense;
      for (int k = main + 1; k >= main; k--) { /* the second figure is the accuracy or the evasion */
        char text[48];
        const int by = change[k].then - change[k].now;
        static const char *const kShort[] = {"Attack", "Accuracy", "Attack", "Accuracy", "Defense", "Evasion"};
        snprintf(text, sizeof(text), "%d%s", change[k].then, by ? "" : " =");
        if (by) snprintf(text, sizeof(text), "%d (%+d)", change[k].then, by);
        const float width = PascalPaint_Text(p, kPascalFace_Strong, 25, right, line, kPascalAlign_Right,
                                             by > 0 ? PascalTheme_Good() : by < 0 ? PascalTheme_Bad()
                                                 : PascalTheme_Dim(), text);
        right -= width + 8;
        right -= PascalPaint_Text(p, kPascalFace_Text, 21, right, line + 4, kPascalAlign_Right, PascalTheme_Dim(),
                                  kShort[k]) + (k == main ? 0 : 22);
      }
    }
    const float room = fminf(w * 0.36f, right - x - 16);
    if (room > 0) PascalPaint_TextFit(p, kPascalFace_Text, 26, x, line, room, kPascalAlign_Left, PascalTheme_Text(),
                                      name);
  }
  return y - top;
}

/* How many of an item the party carries; there may be several stacks. */
static int Owned(int item) {
  enum { kBag = 0x0780, kSlots = 30 }; /* pairs of item and number */
  int count = 0;
  for (int i = 0; i < kSlots; i++)
    if (g_ram[kBag + 2 * i] == item) count += g_ram[kBag + 2 * i + 1];
  return count;
}

static float DemonHeight(PascalFrame *f, int demon, float w) {
  PascalPaint *p = &f->paint;
  const float fade = p->fade;
  p->fade = 0; /* only to measure */
  const float need = PascalUi_DemonSheet(p, demon, false, false, 0, 0, w - 2 * kPad);
  p->fade = fade;
  return need > 0 ? need + 2 * kPad : 0;
}

/* The sheet of a demon that can be called, sent away or fused, as tall as it needs to be. */
static void DrawDemon(PascalFrame *f, int demon, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  const float need = DemonHeight(f, demon, w);
  if (need <= 0) return;
  y = fmaxf(y + h - need, 12);
  PascalUi_Box(p, kPascalBox_Window, x, y, w, need, PascalTheme_Edge());
  PascalUi_DemonSheet(p, demon, false, false, x + kPad, y + kPad - 6, w - 2 * kPad);
}

typedef struct DetailsSize { float words, forecast, wearers, all; } DetailsSize;

static DetailsSize MeasureDetails(PascalFrame *f, const PascalPiece *piece, float w) {
  DetailsSize s = {0};
  s.words = PascalUi_Details(&f->paint, piece->thing, piece->number, 0, 0, w - 2 * kPad, false);
  if (s.words <= 0) return s;
  s.wearers = piece->thing == kPascalThing_Item ? Wearers(f, piece->number, 0, 0, w - 2 * kPad, false) : 0;
  s.forecast = PascalUi_Forecast(&f->paint, 0, 0, w - 2 * kPad, false);
  s.all = fmaxf(s.words + kPad + 14 + (s.forecast > 0 ? s.forecast + 14 : 0) + (s.wearers > 0 ? s.wearers + 20 : 0),
                150);
  return s;
}

/* `h` is the height of the window beside it. */
static void DrawDetails(PascalFrame *f, const PascalPiece *piece, bool buying, float x, float y, float w, float h) {
  const bool item = piece->thing == kPascalThing_Item;
  const DetailsSize size = MeasureDetails(f, piece, w);
  const float words = size.words, forecast = size.forecast, wearers = size.wearers, need = size.all;
  if (words <= 0) return;
  y = fmaxf(y + h - need, 12);
  PascalUi_Box(&f->paint, kPascalBox_Window, x, y, w, need, PascalTheme_Edge());
  PascalUi_Details(&f->paint, piece->thing, piece->number, x + kPad, y + 14, w - 2 * kPad, true);
  if (forecast > 0) PascalUi_Forecast(&f->paint, x + kPad, y + 14 + words + 10, w - 2 * kPad, true);
  if (wearers > 0) {
    const float line = y + need - wearers - 14;
    PascalPaint_Fill(&f->paint, x + kPad, line - 9, w - 2 * kPad, 1.5f, PascalTheme_Edge());
    Wearers(f, piece->number, x + kPad, line, w - 2 * kPad, true);
  }
  if (item && buying) {
    char text[32];
    snprintf(text, sizeof(text), "You have %d", Owned(piece->number));
    PascalPaint_Text(&f->paint, kPascalFace_Text, 24, x + w - kPad, y + 20, kPascalAlign_Right, PascalTheme_Dim(),
                     text);
  }
}

static void DrawArrow(PascalPaint *p, float x, float y) {
  const float dip = 3 * sinf((float)(snes_frame_counter % 60) * 0.10472f);
  PascalIcon_Draw(p, kPascalIcon_Down, x, y + 6 + dip, 24, PascalTheme_Gold());
}

static void DrawArrowUp(PascalPaint *p, float x, float y) {
  const float dip = 3 * sinf((float)(snes_frame_counter % 60) * 0.10472f);
  PascalIcon_Draw(p, kPascalIcon_Up, x, y - dip, 24, PascalTheme_Gold());
}

static float MessageWidth(const PascalFrame *f) { return fminf(1180, f->paint.width - 2 * f->margin); }

/* The name that is being put together from the letters below belongs to what was asked. */
static bool IsNaming(const PascalFrame *f, const Content *c) {
  enum { kPlaces = 8 }; /* for letters, each with an empty column behind it */
  if (!*c->message || c->rows != 1 || c->chosen >= 0 || !c->row[0].line || !c->row[0].line->count) return false;
  if (f->page->sheet_lines && !f->page->party_covered) return true;
  /* The letters to choose from go before the name does. */
  const PascalPiece *name = &c->row[0].line->piece[0];
  const int last = name[c->row[0].line->count - 1].last;
  if (!name->cells || last - name->first != 2 * (kPlaces - 1)) return false;
  for (int i = name->first; i <= last; i++)
    if ((name->cells[i] == kPascalBlank) != ((i - name->first) % 2 == 1)) return false;
  return true;
}

static bool IsLetter(char c) { return (c & 0x80) || (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'); }

/* Of the game's own characters: letters and digits come first, then both kana. */
enum { kLastDigit = 0x0A, kFirstHiragana = 0x25, kLongVowel = 0x5A, kFirstKatakana = 0x5D, kLastKana = 0x92,
       kColonTile = 0x9A };
static int TileAt(const char *text) { return PascalCell_Tile(PascalCell_At(text)); }
static bool IsKatakana(int tile) { return tile == kLongVowel || (tile >= kFirstKatakana && tile <= kLastKana); }

/* Whether a name at this place is a word of its own. In Japanese what follows is written close to it, but mostly in
 * the other kana. */
static bool StandsAlone(const char *text, const char *at, const char *end) {
  if (!PascalCell_At(at)) return !(at > text && IsLetter(at[-1])) && !IsLetter(*end);
  const int before = at >= text + kPascalCell_Bytes ? TileAt(at - kPascalCell_Bytes) : 0;
  if (before >= kFirstHiragana && before <= kLastKana) return false;
  return !IsKatakana(TileAt(end - kPascalCell_Bytes)) || !IsKatakana(TileAt(end));
}

/* Whether a line has a number in it. */
static bool HasFigure(const char *text, size_t length) {
  for (const char *end = text + length; text < end; text += PascalCell_At(text) ? kPascalCell_Bytes : 1) {
    const int tile = PascalCell_At(text) ? TileAt(text) : 0;
    if ((*text >= '0' && *text <= '9') || (tile && tile <= kLastDigit)) return true;
  }
  return false;
}

/* The last place of a name in the text that has no color yet, or NULL. */
static const char *LastUntinted(const char *text, const char *name, const PascalTint *tints, int count) {
  const size_t length = strlen(name);
  const char *found = NULL;
  for (const char *at = length ? strstr(text, name) : NULL; at; at = strstr(at + 1, name)) {
    bool free = StandsAlone(text, at, at + length);
    for (int i = 0; i < count; i++) free &= at >= tints[i].to || at + length <= tints[i].from;
    if (free) found = at;
  }
  return found;
}

/* The name as the text has it: in letters or in the game's own characters. NULL if there is none. */
static const char *NameIn(bool original, int who, char *buffer, size_t size) {
  enum { kPersonNames = 0x0410, kHuman = 0x8000 };
  const PascalThing thing = who & 0x100 ? kPascalThing_Boss : kPascalThing_Demon;
  const uint8_t *person = who & kHuman ? &g_ram[kPersonNames + 8 * (who & 3)] : NULL;
  if (!person) return original ? PascalScript_OriginalNameOf(thing, who & 0xFF) : PascalScript_NameOf(thing, who & 0xFF);
  if (original) return PascalScript_OriginalName(person, buffer, size) ? buffer : NULL;
  PascalScript_Name(person, buffer, size);
  return buffer;
}

/* In what a fight reports, the party's names are blue and those of the enemies red. */
static int TintNames(const char *text, bool header, PascalTint *tints, int most) {
  enum { kMode = 0x0400, kInBattle = 0x0040, kGroup = 0x0A24, kSet = 0x0A26, kHuman = 0x8000, kEnemyKind = 0x050A };
  static const uint32_t kAlly = 0xFF7CC4FF, kEnemy = 0xFFFF8A7A;
  PascalBattleName named[8];
  int count = 0;
  if (!(g_ram[kMode] & kInBattle) || g_ram[kSet] != 3 || g_ram[kGroup] > 1) return 0;
  const PascalBattleName foe = {g_ram[kEnemyKind] | g_ram[kEnemyKind + 1] << 8, true};
  const bool original = PascalCell_In(text);
  char buffer[96];
  /* The first of two lines counts the enemies, such as "Hobgoblin x6!" or "There are 6 Hobgoblin!". */
  const char *kind = header ? NameIn(original, foe.who, buffer, sizeof(buffer)) : NULL;
  const size_t length = kind ? strlen(kind) : 0, line = strcspn(text, "\n");
  const char *at = length && text[line] && HasFigure(text, line) ? strstr(text, kind) : NULL;
  if (at && at + length <= text + line) tints[count++] = (PascalTint){at, at + length, kEnemy};
  int names = PascalBattleNames_Read(named, 3);
  for (int i = 0; i < 4; i++) named[names++] = (PascalBattleName){kHuman | i, false}; /* named in other ways */
  named[names++] = foe;
  for (int i = 0; i < names && count < most; i++) {
    const char *name = NameIn(original, named[i].who, buffer, sizeof(buffer));
    const char *found = name ? LastUntinted(text, name, tints, count) : NULL;
    if (found) tints[count++] = (PascalTint){found, found + strlen(name), named[i].enemy ? kEnemy : kAlly};
  }
  return count;
}

static int FreshTints(const Content *c, const char *text, PascalTint *tints, int most) {
  if (c->action_end <= 0 || text != c->message) return TintNames(text, true, tints, most);
  int count = 0;
  for (int i = 0; i < s_action.tint_count && count < most; i++)
    tints[count++] = (PascalTint){text + s_action.tints[i].from, text + s_action.tints[i].to, s_action.tints[i].color};
  if (text[c->action_end] == '\n' && count < most)
    count += TintNames(text + c->action_end + 1, false, tints + count, most - count);
  return count;
}

/* A fight is over for the game some frames before its last message goes: the names keep their colors until then. */
static int MessageTints(const Content *c, const char *text, PascalTint *tints, int most) {
  static char kept[kPascalMaxEnglish];
  static struct { size_t from, to; uint32_t color; } tint[8];
  static int kept_count;
  int count = FreshTints(c, text, tints, most);
  if (count) {
    snprintf(kept, sizeof(kept), "%s", text);
    kept_count = count < (int)(sizeof(tint) / sizeof(*tint)) ? count : (int)(sizeof(tint) / sizeof(*tint));
    for (int i = 0; i < kept_count; i++) {
      tint[i].from = (size_t)(tints[i].from - text), tint[i].to = (size_t)(tints[i].to - text);
      tint[i].color = tints[i].color;
    }
  } else if (kept_count && !strcmp(kept, text)) {
    for (; count < kept_count && count < most; count++)
      tints[count] = (PascalTint){text + tint[count].from, text + tint[count].to, tint[count].color};
  } else kept_count = 0;
  return count;
}

/* Who speaks, from a first line that is only a name and a colon. Returns how long that line is, or 0. The
 * game may be ahead with it: then nothing is said yet. Before a list, such a line is a heading. */
static size_t Speaker(const char *text, char *name, size_t size) {
  enum { kLongest = 20 }; /* characters */
  const char *end = text + strcspn(text, "\n");
  if (end == text) return 0;
  const bool own = end >= text + kPascalCell_Bytes && PascalCell_At(end - kPascalCell_Bytes);
  const char *colon = end - (own ? kPascalCell_Bytes : 1);
  const size_t length = (size_t)(colon - text);
  if (own ? TileAt(colon) != kColonTile || length > kLongest * kPascalCell_Bytes : *colon != ':' || length >= 40)
    return 0;
  if (*end && end[1 + strspn(end + 1, " ")] == '-') return 0;
  snprintf(name, size, "%.*s", (int)length, text);
  return (size_t)(end + (*end == '\n') - text);
}

/* What somebody says: a wide window over the foot of the view. Returns its upper edge. */
static float DrawMessage(PascalFrame *f, const Content *c) {
  PascalPaint *p = &f->paint;
  const float w = MessageWidth(f), inner = w - 2 * kPad - 30;
  char speaker[64] = "";
  const size_t said_by = Speaker(c->message, speaker, sizeof(speaker));
  const char *text = c->message + said_by;
  const int shown = c->shown > (int)said_by ? c->shown - (int)said_by : 0;
  const float two = 2 * kTextSize * 1.22f;
  const float words = PascalPaint_Paragraph(p, kPascalFace_Text, kTextSize, 0, 0, inner, 0, text, -1, false);
  const bool naming = IsNaming(f, c);
  const float h = fmaxf(words + (naming ? kRowHeight : 0), two) + 2 * kPad - 14;
  const float x = (p->width - w) / 2, y = f->view_y + f->view_h - 18 - h;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, h, PascalTheme_Edge());
  if (*speaker) {
    const float tag = PascalPaint_TextWidth(p, kPascalFace_Strong, 28, speaker) + 44;
    PascalUi_Box(p, kPascalBox_Tag, x + 22, y - 32, tag, 42, PascalTheme_Gold());
    PascalPaint_Text(p, kPascalFace_Strong, 28, x + 44, y - 28, kPascalAlign_Left, PascalTheme_Gold(), speaker);
  }
  PascalTint tints[8];
  PascalPaint_Tint(tints, MessageTints(c, text, tints, sizeof(tints) / sizeof(*tints)));
  PascalPaint_Paragraph(p, kPascalFace_Text, kTextSize, x + kPad, y + kPad - 8, inner, PascalTheme_Text(), text, shown,
                        true);
  PascalPaint_Tint(NULL, 0);
  if (naming) {
    const int left = f->page->left, columns = f->page->right - left + 1;
    DrawRow(f, &c->row[0], x + kPad, y + kPad - 8 + words, (float)columns * kColumnWidth, left, columns);
  }
  if (f->page->waiting) DrawArrow(p, x + w - 34, y + h - 32);
  return y;
}

/* What each answer would lead to, at the end of its row. What a deed done from a list would, in the list's corner:
 * the rows are full of figures. Returns the most room taken in a row. */
static float DrawEffects(PascalFrame *f, const Content *c, float right, float y, float top, float row) {
  enum { kMost = 8 };
  PascalChoiceEffect effects[kMost];
  float used[sizeof(c->row) / sizeof(*c->row)] = {0}, most = 0;
  if (!c->rows) return 0;
  const float inset = (row - kRowHeight) / 2 + 4;
  PascalUi_Replies(&f->paint, right, y + inset, row, c->rows, used);
  for (int i = 0; i < c->rows; i++) most = fmaxf(most, used[i]);
  if (g_pascal_config.alignment_hints < 2) return most;
  int deed = 0;
  if (c->chosen >= 0 && PascalAlignment_DeedPreview(&deed) != kPascalDeed_None && deed) {
    char text[48];
    PascalUi_ChangeText(deed, true, text, sizeof(text));
    PascalUi_Chip(&f->paint, right, top + 10, PascalUi_ChangeColor(deed), text);
    return most;
  }
  const int count = PascalAlignment_Preview(effects, kMost);
  int later = 0; /* a menu that one comes back to, such as the fusion house's, says the same of every row */
  for (int i = 0; i < count; i++) later += !effects[i].cancel && !effects[i].tenths && effects[i].certain &&
      (effects[i].least < 0 || effects[i].most > 0);
  /* In Japanese the question is on rows of its own above the answers. */
  const int above = !*c->message && c->rows > count ? c->rows - count : 0;
  for (int i = above; i < above + count && i < c->rows; i++) {
    const PascalChoiceEffect *e = &effects[i - above];
    char text[64];
    uint32_t color = PascalUi_ChangeColor(e->tenths);
    if (e->cancel) continue;
    if (e->tenths || !e->certain) {
      PascalUi_ChangeText(e->tenths, e->certain, text, sizeof(text) - 16);
    } else if (e->least < 0 || e->most > 0) { /* by way of a fight or of later answers */
      if (later > 2) continue;
      const bool either = e->least < 0 && e->most > 0;
      color = either ? PascalTheme_Dim() : PascalUi_ChangeColor(e->least < 0 ? e->least : e->most);
      snprintf(text, sizeof(text), "Later: %s", PascalUi_WithSides(either ? "Law or Chaos"
                                                                      : e->least < 0 ? "Law" : "Chaos"));
    } else if (e->locks) {
      snprintf(text, sizeof(text), "Your side");
    } else {
      continue;
    }
    if (e->locks) strcat(text, ", for good");
    float end = right - used[i];
    if (above && c->row[i].line && c->row[i].line->count) { /* its answers stand at the far right: before them */
      const int first = c->row[i].line->piece[0].first;
      if (2 * first > f->page->left + f->page->right)
        end = right + 14 - kPad - (float)(f->page->right + 1 - first) * kColumnWidth - 16;
    }
    used[i] += PascalUi_Chip(&f->paint, end, y + (float)i * row + inset, color, text);
    most = fmaxf(most, used[i]);
  }
  return most;
}

/* A question with a few answers in words, as against a list of things with their figures. */
static bool IsQuestion(const PascalFrame *f, const Content *c) {
  enum { kMost = 5 };
  if (!*c->message || !c->rows || c->rows > kMost || c->list || IsNaming(f, c)) return false;
  for (int i = 0; i < c->rows; i++) {
    const PascalLine *line = c->row[i].line;
    if (line && (line->count != 1 || line->piece[0].figures || line->piece[0].thing)) return false;
  }
  return true;
}

static float DrawAnswer(PascalPaint *p, const Row *r, float x, float y, float w) {
  if (r->line) return PascalUi_Piece(p, &r->line->piece[0], kPascalFace_Text, kTextSize, x, y, w, kPascalAlign_Left,
                                     PascalTheme_Text());
  return PascalPaint_Text(p, kPascalFace_Text, kTextSize, x, y, kPascalAlign_Left, PascalTheme_Text(), r->text);
}

/* The width of the answers' window. It stays when the choice is made and what it leads to is no longer shown. */
static float s_answers_width;
static bool s_answers_ready;
static int s_answer_rows, s_answer_frame, s_answer_waited;

/* The game writes the answers one after the other and then sets the cursor. They are shown once all are there. */
static bool AllWritten(const Content *c) {
  enum { kPause = 12 }; /* pictures; a line takes fewer */
  static int english;
  const bool same = c->rows == s_answer_rows && snes_frame_counter >= s_answer_frame &&
      snes_frame_counter - s_answer_frame <= 1;
  if (english != g_pascal_config.english) english = g_pascal_config.english, s_answers_width = 0;
  s_answer_waited = same ? s_answer_waited + (snes_frame_counter != s_answer_frame) : 0;
  s_answer_rows = c->rows, s_answer_frame = snes_frame_counter;
  if (!same) s_answers_width = 0;
  if (c->chosen >= 0) s_answer_waited = kPause;
  return s_answer_waited >= kPause;
}

/* The question stays where everything is said. The answers have a small window above its right end. */
static void DrawQuestion(PascalFrame *f, const Content *c) {
  enum { kEdge = 14, kIndent = 20, kGap = 8, kLeast = 300 };
  PascalPaint *p = &f->paint;
  const float bottom = DrawMessage(f, c) - kGap, most = MessageWidth(f);
  s_answers_ready = AllWritten(c);
  if (!s_answers_ready || PascalLower_IsOn()) return;
  const float fade = p->fade;
  p->fade = 0; /* only to measure */
  float words = 0;
  for (int i = 0; i < c->rows; i++) words = fmaxf(words, DrawAnswer(p, &c->row[i], 0, 0, most));
  const float effects = DrawEffects(f, c, 0, 0, 0, kRowHeight);
  p->fade = fade;
  s_answers_width = fmaxf(s_answers_width, words + 2 * kIndent + (effects > 0 ? effects + 24 : 0) + 2 * kEdge);
  const float w = fminf(fmaxf(s_answers_width, kLeast), most);
  const float h = (float)c->rows * kRowHeight + 2 * kEdge - 4, y = fmaxf(bottom - h, 12);
  float right = (p->width + most) / 2;
  const float buttons = PascalUi_ButtonsLeft(f, y);
  if (right > buttons - 24) right = buttons - 24;
  const float x = right - w;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, h, PascalTheme_Edge());
  float at = y + kEdge;
  for (int i = 0; i < c->rows; i++, at += kRowHeight) {
    if (c->row[i].chosen) PascalUi_Cursor(p, x + kEdge, at, w - 2 * kEdge, kRowHeight - 4);
    DrawAnswer(p, &c->row[i], x + kEdge + kIndent, at, w - 2 * kEdge - 2 * kIndent);
  }
  DrawEffects(f, c, right - kEdge - 6, y + kEdge, y, kRowHeight);
}

/* The game sets short answers far to the right; here they start where all lists do. */
static int FirstColumn(const Content *c, int left) {
  enum { kIndent = 2 };
  int first = kPascalColumns;
  for (int i = 0; i < c->rows; i++) {
    if (!c->row[i].line || c->row[i].line->count != 1) return left;
    if (c->row[i].line->piece[0].first < first) first = c->row[i].line->piece[0].first;
  }
  return first - kIndent > left && first < kPascalColumns ? first - kIndent : left;
}

typedef struct ListSize { int columns; float inner, heading, w, h; } ListSize;

static ListSize MeasureList(PascalFrame *f, const Content *c) {
  ListSize s = {.columns = f->page->right - f->page->left + 1};
  s.inner = (float)s.columns * kColumnWidth, s.w = s.inner + 2 * kPad;
  s.heading = *c->message ? PascalPaint_Paragraph(&f->paint, kPascalFace_Text, kHeadingSize, 0, 0, s.inner, 0,
                                                  c->message, -1, false) + 10 : 0;
  s.h = s.heading + (float)c->rows * kRowHeight + 2 * kPad - 16;
  return s;
}

static void DrawRows(PascalFrame *f, const Content *c, const ListSize *s, float x, float y) {
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const float inner = s->inner, heading = s->heading, w = s->w, h = s->h;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, h, PascalTheme_Edge());
  float at = y + kPad - 10;
  if (heading > 0) {
    PascalPaint_Paragraph(p, kPascalFace_Text, kHeadingSize, x + kPad, at, inner,
                          PascalTheme_Text(), c->message, c->shown, true);
    at += heading;
    PascalPaint_Fill(p, x + kPad, at - 7, inner, 1.5f, PascalTheme_Edge());
  }
  const int left = FirstColumn(c, page->left);
  for (int i = 0; i < c->rows; i++, at += kRowHeight) DrawRow(f, &c->row[i], x + kPad, at, inner, left, s->columns);
  DrawEffects(f, c, x + w - 14, at - (float)c->rows * kRowHeight, y, kRowHeight);
  if (page->waiting || page->more_below) DrawArrow(p, x + w - 34, y + h - 26);
  if (page->more_above) DrawArrowUp(p, x + w - 34, y + 8);
  PascalUi_ListPages(p, x, y - kPagesHeight);
}

static void DrawList(PascalFrame *f, const Content *c) {
  enum { kLeastDetails = 380 };
  PascalPaint *p = &f->paint;
  const ListSize size = MeasureList(f, c);
  const float x = f->view_x + f->margin * 1.5f, w = size.w, h = size.h;
  const float y = fmaxf(f->view_y + f->view_h - 18 - h, 12);
  DrawRows(f, c, &size, x, y);
  const PascalPiece *piece = Chosen(f, c);
  /* To the right of who stands in the middle, where there is room for it. */
  const float end = f->view_x + f->view_w - f->margin * 1.5f;
  float from = fmaxf(x + w + 16, p->width / 2 + 200);
  if (end - from < kLeastDetails) from = x + w + 16;
  if (!g_pascal_config.descriptions || !piece || end - from < kLeastDetails) return;
  if (piece->thing == kPascalThing_Demon) DrawDemon(f, piece->number, from, y, end - from, h);
  else DrawDetails(f, piece, Buying(&c->row[c->chosen]), from, y, end - from, h);
}

/* Where the game's ring around a letter is, while it asks for a name. */
static bool LetterRing(int *column, int *y) {
  enum { kRing = 0x09F6, kSprites = 128 };
  for (int i = 0; i < kSprites; i++) {
    if (g_ppu->oam[2 * i] != (g_ram[kRing] | g_ram[kRing + 1] << 8)) continue;
    *column = (g_ram[kRing] + 4) / 8, *y = g_ram[kRing + 1];
    return *y > kPascalFieldHeight / 2;
  }
  return false;
}

/* The letters for a name, in place of the party. */
void PascalUi_Sheet(PascalFrame *f) {
  enum { kFirst = 2, kLast = 30, kNameRows = 6 };
  int ring = -1, ring_y = 0;
  const bool ringed = LetterRing(&ring, &ring_y);
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const float x = f->margin, w = p->width - 2 * f->margin, y = f->bar_y + 14, h = p->height - y - 14;
  const float column = (w - 2 * kPad) / (kLast - kFirst + 1), row = (h - 20) / (float)page->sheet_lines;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  for (int i = 0; i < page->sheet_lines; i++) {
    const float top = y + 10 + (float)i * row;
    if (i == page->cursor_sheet) {
      const float from = x + kPad + (float)(page->cursor_first - kFirst) * column;
      const float wide = (float)(page->cursor_last - page->cursor_first + 1) * column + 12;
      PascalUi_Cursor(p, from - 6, top, wide, row - 3);
    }
    const PascalLine *line = &page->sheet[i];
    if (ringed && abs(line->y - ring_y) < 6) { /* on an empty place too: that is a blank in the name */
      const float half = 46;
      float middle = (float)ring + 0.5f;
      for (int k = 0; k < line->count; k++) {
        int first = line->piece[k].first, last;
        for (; NextLetter(&line->piece[k], &first, &last); first = last + 1)
          if (ring >= first && ring <= last) middle = (float)(first + last + 1) / 2;
      }
      PascalUi_Box(p, kPascalBox_Chosen, x + kPad + (middle - kFirst) * column - half, top, 2 * half, row - 3,
                   PascalTheme_Edge());
    }
    for (int k = 0; k < line->count; k++) {
      int first = line->piece[k].first, last;
      for (; NextLetter(&line->piece[k], &first, &last); first = last + 1)
        DrawLetter(p, &line->piece[k], first, last, 30, x + kPad + ((float)(first + last + 1) / 2 - kFirst) * column,
                   top + (row - 40) / 2, kPascalAlign_Center);
    }
  }
  /* Beside the letters, where no page has any. */
  PascalNameHint hint;
  if (!g_pascal_config.key_hints || page->sheet_lines < kNameRows || !PascalNameHint_Read(&hint)) return;
  enum { kHintColumn = 26, kHintRow = 2 };
  const float middle = x + kPad + (kHintColumn + 0.5f - kFirst) * column, line = y + 10 + kHintRow * row + (row - 40) / 2;
  char press[32];
  snprintf(press, sizeof(press), "Press %s", hint.button);
  PascalPaint_Text(p, kPascalFace_Text, 28, middle, line, kPascalAlign_Center, PascalTheme_Gold(), press);
  PascalPaint_Text(p, kPascalFace_Text, 28, middle, line + 36, kPascalAlign_Center, PascalTheme_Gold(),
                   hint.to_letters ? "for A to Z" : g_pascal_config.english ? "for KA, KI, KU" : "for kana");
}

static bool IsList(const PascalFrame *f, const Content *c) {
  const PascalComing coming = f->page->coming;
  if (coming == kPascalComing_List) return true;
  const bool written = coming == kPascalComing_Nothing || coming == kPascalComing_Rest;
  return c->rows && !IsNaming(f, c) && !(written && IsQuestion(f, c));
}

/* The sheet of a demon is too much for a second screen that has the list: it goes over the view. */
static void DrawChosenDemon(PascalFrame *f, const Content *c) {
  enum { kWidth = 700 };
  const PascalPiece *piece = g_pascal_config.descriptions ? Chosen(f, c) : NULL;
  if (!piece || piece->thing != kPascalThing_Demon) return;
  DrawDemon(f, piece->number, f->view_x + f->view_w - f->margin - kWidth, f->view_y + f->view_h - 18, kWidth, 0);
}

/* ---- The same on a screen of its own ---- */

enum { kAnswerHeight = 62, kAnswerEdge = 14 };
static Content s_open;
static bool s_open_answers; /* to a question, which stays with the view */

/* As wide as there is room, and each high enough for a thumb. */
static int DrawAnswers(PascalFrame *f, float x, float bottom, PascalTapArea *areas, int most) {
  PascalPaint *p = &f->paint;
  const float w = p->width - 28, h = (float)s_open.rows * kAnswerHeight + 2 * kAnswerEdge;
  float y = bottom - h + kAnswerEdge;
  int count = 0;
  PascalUi_Box(p, kPascalBox_Window, x, bottom - h, w, h, PascalTheme_Edge());
  for (int i = 0; i < s_open.rows; i++, y += kAnswerHeight) {
    const Row *r = &s_open.row[i];
    if (r->chosen) PascalUi_Cursor(p, x + kAnswerEdge, y, w - 2 * kAnswerEdge, kAnswerHeight - 4);
    DrawAnswer(p, r, x + kAnswerEdge + 20, y + (kAnswerHeight - kRowHeight) / 2, w - 2 * kAnswerEdge - 40);
    if (count < most) areas[count++] = (PascalTapArea){x, y, w, kAnswerHeight, {kPascalTap_Row, r->at, -1, -1}, true};
  }
  DrawEffects(f, &s_open, x + w - kAnswerEdge - 6, bottom - h + kAnswerEdge, bottom - h, kAnswerHeight);
  return count;
}

bool PascalUi_OpenList(PascalFrame *f, float *w, float *h) {
  if (!f->page->windows) return false;
  ReadContent(f->page, &s_open);
  s_open_answers = !IsList(f, &s_open);
  if (s_open_answers) {
    if (!s_answers_ready || f->page->coming == kPascalComing_Question || !IsQuestion(f, &s_open)) return false;
    *w = f->paint.width - 28, *h = (float)s_open.rows * kAnswerHeight + 2 * kAnswerEdge;
    return true;
  }
  const ListSize size = MeasureList(f, &s_open);
  int page, pages;
  *w = size.w, *h = size.h + (PascalRoster_List(&page, &pages) && pages > 1 ? kPagesHeight : 0);
  return true;
}

int PascalUi_DrawOpenList(PascalFrame *f, float x, float bottom, PascalTapArea *areas, int most) {
  if (s_open_answers) return DrawAnswers(f, x, bottom, areas, most);
  const ListSize size = MeasureList(f, &s_open);
  const float y = bottom - size.h, column = size.inner / (float)size.columns;
  const int left = FirstColumn(&s_open, f->page->left);
  int count = 0;
  DrawRows(f, &s_open, &size, x, y);
  if (f->page->cursor_line < 0) return 0;
  for (int i = 0; i < s_open.rows; i++) {
    const Row *r = &s_open.row[i];
    const float top = y + kPad - 10 + size.heading + (float)i * kRowHeight;
    PascalTapArea t = {x, top, size.w, kRowHeight, {kPascalTap_Row, r->at, -1, -1}, false};
    /* What stands beside each other can each be chosen, with the figures behind it. */
    for (int k = 0; r->line && k < r->line->count; k++) {
      const PascalPiece *piece = &r->line->piece[k];
      if (piece->figures || IsMoneySign(piece)) continue;
      const float from = x + kPad + (float)(piece->first - left) * column;
      if (t.tap.first >= 0 && count < most) areas[count++] = (PascalTapArea){t.x, top, from - t.x, kRowHeight, t.tap, false};
      if (t.tap.first >= 0) t.x = from, t.w = x + size.w - from;
      t.tap.first = piece->first, t.tap.last = piece->last;
    }
    if (count < most) areas[count++] = t;
  }
  return count;
}

float PascalUi_OpenListDetails(PascalFrame *f, float x, float y, float w, bool paint) {
  const PascalPiece *piece = g_pascal_config.descriptions && !s_open_answers ? Chosen(f, &s_open) : NULL;
  if (!piece || piece->thing == kPascalThing_Demon) return 0;
  const float h = MeasureDetails(f, piece, w).all;
  if (paint && h > 0) DrawDetails(f, piece, Buying(&s_open.row[s_open.chosen]), x, y, w, h);
  return h;
}

bool PascalUi_Asking(const PascalFrame *f) {
  static Content c;
  if (!f->page->windows) return false;
  if (f->page->coming == kPascalComing_Question) return true;
  if (f->page->coming == kPascalComing_List) return false;
  ReadContent(f->page, &c);
  return IsQuestion(f, &c);
}

static Content s_last_window;
static int s_written_at;
static bool s_speech; /* the open window is one for speech: it stays there while it is empty between two messages */

void PascalUi_ForgetWindows(void) {
  memset(&s_action, 0, sizeof(s_action));
  memset(&s_asked, 0, sizeof(s_asked));
  s_answers_width = 0;
  s_answers_ready = false;
  s_answer_rows = s_answer_frame = s_answer_waited = 0;
  memset(&s_open, 0, sizeof(s_open));
  s_open_answers = false;
  memset(&s_last_window, 0, sizeof(s_last_window));
  s_written_at = 0;
  s_speech = false;
}

void PascalUi_Windows(PascalFrame *f) {
  enum { kLongest = 24 };
  static Content c;
  if (!f->page->windows) {
    s_speech = false;
    return;
  }
  ReadContent(f->page, &c);
  const bool written = f->page->coming == kPascalComing_Nothing || f->page->coming == kPascalComing_Rest;
  const bool question = written && IsQuestion(f, &c);
  if (c.rows || *c.message) s_speech = question || !c.rows || IsNaming(f, &c), s_last_window = c,
      s_written_at = snes_frame_counter;
  /* It is also empty for a moment before it goes: what was said stays until then. */
  const int since = snes_frame_counter - s_written_at;
  if (!c.rows && !*c.message && !s_last_window.rows && since >= 0 && since < kLongest) c = s_last_window;
  if (IsList(f, &c)) {
    if (!PascalLower_IsOn()) DrawList(f, &c);
    else DrawChosenDemon(f, &c);
  } else if (question) {
    DrawQuestion(f, &c);
  } else if (s_speech && !PascalPress_Asking()) { /* the turn menu has the window, over what was last said */
    DrawMessage(f, &c);
  }
}
