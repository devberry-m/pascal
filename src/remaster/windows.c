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
#include "remaster/ui.h"
#include "snes/ppu.h"
#include "ui/panels.h"

/* The game's windows: what somebody says, and lists to choose from. */

enum { kPad = 28, kTextSize = 36, kRowSize = 32, kRowHeight = 46, kColumnWidth = 28, kHeadingSize = 28 };

/* A row of a list: pieces of the game's line, or a line out of a longer text. */
typedef struct Row {
  const PascalLine *line;
  char text[96];
  bool chosen;
} Row;

typedef struct Content {
  char message[kPascalMaxEnglish];
  int shown;       /* of the message, while it is being typed */
  int action_end;  /* > 0 when the top line is the battle action being resolved */
  int rows;
  Row row[kPascalLines + 12];
  int chosen;      /* the row the cursor is on, or -1 */
} Content;

typedef struct BattleAction {
  bool active, has_outcome, has_stale;
  unsigned version;
  int turn, actor, group, msg;
  char text[kPascalMaxEnglish];
  char last_shown[kPascalMaxEnglish];
  char stale[kPascalMaxEnglish];
  int tint_count;
  struct { size_t from, to; uint32_t color; } tints[4];
} BattleAction;

static BattleAction s_action;
static int TintNames(const char *text, bool header, PascalTint *tints, int most);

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
  if (s_action.version != version) memset(&s_action, 0, sizeof(s_action)), s_action.version = version;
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

static void AddRow(Content *c, const PascalLine *line, const char *text, int length, bool chosen) {
  if (c->rows >= (int)(sizeof(c->row) / sizeof(*c->row))) return;
  Row *r = &c->row[c->rows];
  r->line = line;
  snprintf(r->text, sizeof(r->text), "%.*s", length, text ? text : "");
  r->chosen = chosen;
  if (chosen) c->chosen = c->rows;
  c->rows++;
}

/* Some menus are one text: a question and its choices on the lines after it. */
static void AddMessage(Content *c, const PascalPage *page, int index) {
  const PascalLabel *m = page->line[index].message;
  const int cursor = page->cursor_line - index;
  const char *text = m->english;
  size_t used = strlen(c->message);
  /* A slow one that is not finished yet: the heading, and what is there of the lines below it. */
  if (page->coming == kPascalComing_List || page->coming == kPascalComing_Question) {
    const int first = index ? 0 : (int)strcspn(text, "\n");
    if (!index) {
      snprintf(c->message, sizeof(c->message), "%.*s", first, text);
      c->shown = m->shown < first ? m->shown : first;
    }
    for (int at = index ? 0 : first + 1; at < m->shown && page->coming == kPascalComing_List;) {
      const int start = at + (int)strspn(text + at, " "), length = (int)strcspn(text + start, "\n");
      if (start < m->shown) AddRow(c, NULL, text + start, length < m->shown - start ? length : m->shown - start, false);
      at = start + length + 1;
    }
    return;
  }
  if (used && used + 1 < sizeof(c->message)) c->message[used++] = '\n', c->message[used] = 0;
  if (cursor <= 0 || cursor >= m->rows) {
    snprintf(c->message + used, sizeof(c->message) - used, "%s", text);
    c->shown = (int)used + m->shown;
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
    else AddRow(c, NULL, text + strspn(text, " "), length - (int)strspn(text, " "), i == cursor);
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
    else if (!page->line[i].covered) AddRow(c, &page->line[i], NULL, 0, i == page->cursor_line);
  }
}

/* The game sets it in a column of its own, well before the price. */
static bool IsMoneySign(const PascalPiece *piece) {
  return !piece->figures && piece->first == piece->last && piece->text &&
      (!strcmp(piece->text, "¥") || !strcmp(piece->text, "Macca"));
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
      if (i && IsMoneySign(piece - 1))
        PascalUi_Piece(p, piece - 1, kPascalFace_Text, kRowSize, end - width - 3, y + 3, column, kPascalAlign_Right,
                       ink);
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
  const char *name = PascalScript_NameOf(thing, number);
  const float top = y;
  if (paint) PascalPaint_TextFit(p, kPascalFace_Strong, 32, x, y, w, kPascalAlign_Left, PascalTheme_Gold(), name ? name
                                 : "");
  y += 44;
  if (words) y += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x, y, w, PascalTheme_Text(), words, -1, paint) + 8;
  if (*facts) y += PascalPaint_Paragraph(p, kPascalFace_Text, 24, x, y, w, PascalTheme_Dim(), facts, -1, paint);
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
    PascalScript_Name(&g_ram[kNames + kNameLength * (record / kRecordSize)], name, sizeof(name));
    const float line = y - kRow;
    float right = x + w;
    if (!PascalItem_CanWear(number, record / kRecordSize)) {
      right -= PascalPaint_Text(p, kPascalFace_Text, 24, right, line + 1, kPascalAlign_Right, PascalTheme_Dim(),
                                "cannot use it");
    } else if (g_ram[at + kWorn + 2 * item.type] == number && !g_ram[at + kWorn + 2 * item.type + 1]) {
      right -= PascalPaint_Text(p, kPascalFace_Text, 24, right, line + 1, kPascalAlign_Right, PascalTheme_Law(),
                                "in use");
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

/* The sheet of a demon that can be called, sent away or fused, as tall as it needs to be. */
static void DrawDemon(PascalFrame *f, int demon, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  const float fade = p->fade;
  p->fade = 0; /* only to measure */
  const float need = PascalUi_DemonSheet(p, demon, false, false, 0, 0, w - 2 * kPad) + 2 * kPad;
  p->fade = fade;
  if (need <= 2 * kPad) return;
  y = fmaxf(y + h - need, 12);
  PascalUi_Box(p, kPascalBox_Window, x, y, w, need, PascalTheme_Edge());
  PascalUi_DemonSheet(p, demon, false, false, x + kPad, y + kPad - 6, w - 2 * kPad);
}

/* `h` is the height of the window beside it. */
static void DrawDetails(PascalFrame *f, const PascalPiece *piece, bool buying, float x, float y, float w, float h) {
  const bool item = piece->thing == kPascalThing_Item;
  const float wearers = item ? Wearers(f, piece->number, 0, 0, w - 2 * kPad, false) : 0;
  const float words = PascalUi_Details(&f->paint, piece->thing, piece->number, 0, 0, w - 2 * kPad, false);
  if (words <= 0) return;
  const float forecast = PascalUi_Forecast(&f->paint, 0, 0, w - 2 * kPad, false);
  const float need = fmaxf(words + kPad + 14 + (forecast > 0 ? forecast + 14 : 0) + (wearers > 0 ? wearers + 20 : 0),
                           150);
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

static float MessageWidth(const PascalFrame *f) { return fminf(1180, f->paint.width - 2 * f->margin); }

/* The name that is being put together from the letters below belongs to what was asked. */
static bool IsNaming(const PascalFrame *f, const Content *c) {
  return *c->message && c->rows == 1 && c->chosen < 0 && c->row[0].line && f->page->sheet_lines &&
      !f->page->party_covered;
}

static bool IsLetter(char c) { return (c & 0x80) || (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'); }

/* The last place of a name in the text that has no color yet, or NULL. */
static const char *LastUntinted(const char *text, const char *name, const PascalTint *tints, int count) {
  const size_t length = strlen(name);
  const char *found = NULL;
  for (const char *at = length ? strstr(text, name) : NULL; at; at = strstr(at + 1, name)) {
    bool free = !(at > text && IsLetter(at[-1])) && !IsLetter(at[length]);
    for (int i = 0; i < count; i++) free &= at >= tints[i].to || at + length <= tints[i].from;
    if (free) found = at;
  }
  return found;
}

/* In what a fight reports, the party's names are blue and those of the enemies red. */
static int TintNames(const char *text, bool header, PascalTint *tints, int most) {
  enum { kMode = 0x0400, kInBattle = 0x0040, kGroup = 0x0A24, kSet = 0x0A26, kPersonNames = 0x0410, kHuman = 0x8000,
         kEnemyKind = 0x050A };
  static const uint32_t kAlly = 0xFF7CC4FF, kEnemy = 0xFFFF8A7A;
  PascalBattleName named[8];
  int count = 0;
  if (!(g_ram[kMode] & kInBattle) || g_ram[kSet] != 3 || g_ram[kGroup] > 1) return 0;
  const PascalBattleName foe = {g_ram[kEnemyKind] | g_ram[kEnemyKind + 1] << 8, true};
  /* The first of two lines counts the enemies, such as "Hobgoblin x6!" or "There are 6 Hobgoblin!". */
  const char *kind = header ? PascalScript_NameOf(foe.who & 0x100 ? kPascalThing_Boss : kPascalThing_Demon,
                                                  foe.who & 0xFF) : NULL;
  const size_t length = kind ? strlen(kind) : 0, line = strcspn(text, "\n");
  const char *at = length && text[line] && strcspn(text, "0123456789") < line ? strstr(text, kind) : NULL;
  if (at && at + length <= text + line) tints[count++] = (PascalTint){at, at + length, kEnemy};
  int names = PascalBattleNames_Read(named, 3);
  for (int i = 0; i < 4; i++) named[names++] = (PascalBattleName){kHuman | i, false}; /* named in other ways */
  named[names++] = foe;
  for (int i = 0; i < names && count < most; i++) {
    char person[48];
    const char *name = person;
    if (named[i].who & kHuman) PascalScript_Name(&g_ram[kPersonNames + 8 * (named[i].who & 3)], person, sizeof(person));
    else name = PascalScript_NameOf(named[i].who & 0x100 ? kPascalThing_Boss : kPascalThing_Demon, named[i].who & 0xFF);
    const char *found = name ? LastUntinted(text, name, tints, count) : NULL;
    if (found) tints[count++] = (PascalTint){found, found + strlen(name), named[i].enemy ? kEnemy : kAlly};
  }
  return count;
}

static int MessageTints(const Content *c, const char *text, PascalTint *tints, int most) {
  if (c->action_end <= 0 || text != c->message) return TintNames(text, true, tints, most);
  int count = 0;
  for (int i = 0; i < s_action.tint_count && count < most; i++)
    tints[count++] = (PascalTint){text + s_action.tints[i].from, text + s_action.tints[i].to, s_action.tints[i].color};
  if (text[c->action_end] == '\n' && count < most)
    count += TintNames(text + c->action_end + 1, false, tints + count, most - count);
  return count;
}

/* What somebody says: a wide window over the foot of the view. Returns its upper edge. */
static float DrawMessage(PascalFrame *f, const Content *c) {
  PascalPaint *p = &f->paint;
  const float w = MessageWidth(f), inner = w - 2 * kPad - 30;
  const char *text = c->message, *end = strstr(text, ":\n");
  char speaker[64] = "";
  int shown = c->shown;
  if (end && end - text < 40 && !memchr(text, '\n', (size_t)(end - text))) {
    snprintf(speaker, sizeof(speaker), "%.*s", (int)(end - text), text);
    shown -= (int)(end + 2 - text);
    text = end + 2;
    if (shown < 0) shown = 0;
  }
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
static float DrawEffects(PascalFrame *f, const Content *c, float right, float y, float top) {
  enum { kMost = 8 };
  PascalChoiceEffect effects[kMost];
  float used[sizeof(c->row) / sizeof(*c->row)] = {0}, most = 0;
  if (!c->rows) return 0;
  PascalUi_Replies(&f->paint, right, y + 4, kRowHeight, c->rows, used);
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
      snprintf(text, sizeof(text), "Later: %s", either ? "Law or Chaos" : e->least < 0 ? "Law" : "Chaos");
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
    used[i] += PascalUi_Chip(&f->paint, end, y + (float)i * kRowHeight + 4, color, text);
    most = fmaxf(most, used[i]);
  }
  return most;
}

/* A question with a few answers in words, as against a list of things with their figures. */
static bool IsQuestion(const PascalFrame *f, const Content *c) {
  enum { kMost = 5 };
  if (!*c->message || !c->rows || c->rows > kMost || IsNaming(f, c)) return false;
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
static int s_answer_rows, s_answer_frame, s_answer_waited;

/* The game writes the answers one after the other and then sets the cursor. They are shown once all are there. */
static bool AllWritten(const Content *c) {
  enum { kPause = 12 }; /* pictures; a line takes fewer */
  const bool same = c->rows == s_answer_rows && snes_frame_counter >= s_answer_frame &&
      snes_frame_counter - s_answer_frame <= 1;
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
  if (!AllWritten(c)) return;
  const float fade = p->fade;
  p->fade = 0; /* only to measure */
  float words = 0;
  for (int i = 0; i < c->rows; i++) words = fmaxf(words, DrawAnswer(p, &c->row[i], 0, 0, most));
  const float effects = DrawEffects(f, c, 0, 0, 0);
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
  DrawEffects(f, c, right - kEdge - 6, y + kEdge, y);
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

static void DrawList(PascalFrame *f, const Content *c) {
  enum { kLeastDetails = 380 };
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const int columns = page->right - page->left + 1;
  const float inner = (float)columns * kColumnWidth, w = inner + 2 * kPad;
  const float heading = *c->message ? PascalPaint_Paragraph(p, kPascalFace_Text, kHeadingSize, 0, 0, inner, 0,
                                                            c->message, -1, false) + 10 : 0;
  const float h = heading + (float)c->rows * kRowHeight + 2 * kPad - 16;
  const float x = f->view_x + f->margin * 1.5f;
  const float bottom = f->view_y + f->view_h - 18;
  float y = bottom - h;
  if (y < 12) y = 12;
  PascalUi_Box(p, kPascalBox_Window, x, y, w, h, PascalTheme_Edge());
  float at = y + kPad - 10;
  if (heading > 0) {
    PascalPaint_Paragraph(p, kPascalFace_Text, kHeadingSize, x + kPad, at, inner,
                          PascalTheme_Text(), c->message, c->shown, true);
    at += heading;
    PascalPaint_Fill(p, x + kPad, at - 7, inner, 1.5f, PascalTheme_Edge());
  }
  const int left = FirstColumn(c, page->left);
  for (int i = 0; i < c->rows; i++, at += kRowHeight) DrawRow(f, &c->row[i], x + kPad, at, inner, left, columns);
  DrawEffects(f, c, x + w - 14, at - (float)c->rows * kRowHeight, y);
  if (page->waiting) DrawArrow(p, x + w - 34, y + h - 26);
  PascalUi_ListPages(p, x, y - 52);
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
  enum { kFirst = 2, kLast = 30 };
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
    for (int k = 0; k < page->sheet[i].count; k++) {
      const PascalPiece *piece = &page->sheet[i].piece[k];
      const float middle = x + kPad + ((float)(piece->first + piece->last + 1) / 2 - kFirst) * column;
      if (ringed && abs(page->sheet[i].y - ring_y) < 6 && ring >= piece->first && ring <= piece->last) {
        const float half = 46;
        PascalUi_Box(p, kPascalBox_Chosen, middle - half, top, 2 * half, row - 3, PascalTheme_Edge());
      }
      PascalUi_Piece(p, piece, kPascalFace_Strong, 30, middle, top + (row - 40) / 2, 200, kPascalAlign_Center,
                     PascalTheme_Text());
    }
  }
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
  s_answers_width = 0;
  s_answer_rows = s_answer_frame = s_answer_waited = 0;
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
  if (f->page->coming == kPascalComing_List) DrawList(f, &c);
  else if (question) DrawQuestion(f, &c);
  else if (c.rows && !IsNaming(f, &c)) DrawList(f, &c);
  else if (s_speech) DrawMessage(f, &c);
}
