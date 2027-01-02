#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/battle.h"
#include "remaster/ui.h"
#include "ui/script.h"

/* WRAM offsets; the fields are relative to a record. */
enum {
  kBattleOn = 0x0400, kBattleFlags = 0x052A, kBattleOver = 0x0200, kTalking = 0x0A3C,
  kOrder = 0x0700, kRecords = 0x1000, kRecordSize = 0x60, kRecordCount = 16, kPeople = 4, kNames = 0x0410,
  kStatus = 0x02, kDemon = 0x04, kClass = 0x06, kLevel = 0x0A, kAlignment = 0x1C, kHp = 0x2E, kMostHp = 0x30,
      kMp = 0x32, kMostMp = 0x34,
};

typedef struct Card {
  char name[48], ailment[12];
  const PascalPiece *piece; /* the name as the game has it on the screen, without the English text */
  const PascalPiece *command;
  const char *race;
  int level, hp, most_hp, mp, most_mp;
  PascalAlignment alignment;
  bool marked, choosing;
} Card;

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

/* Reads one of the 16 6-letter ailment labels from the game's table at $03:D6E6 (row 0 = bit 15 down to row 15 = bit 0). */
static void AilmentRow(int row, char *out) {
  enum { kTable = 0x03D6E6, kLength = 6, kCapital = 0x0B };
  const uint8_t *tiles = RomPtr(kTable + (uint32_t)(row * kLength));
  int n = 0;
  for (int i = 0; i < kLength; i++)
    if (tiles[i] >= kCapital && tiles[i] < kCapital + 26) out[n++] = (char)('A' + tiles[i] - kCapital);
  out[n] = 0;
}

static void LiveAilment(int bits, char *out) {
  out[0] = 0;
  if (!bits) return;
  for (int row = 0; row < 16; row++)
    if (bits & (0x8000 >> row)) {
      AilmentRow(row, out);
      return;
    }
}

static bool IsAilmentLabel(const char *text) {
  if (!text || !*text) return false;
  char label[12];
  for (int row = 0; row < 16; row++) {
    AilmentRow(row, label);
    if (!strcmp(text, label)) return true;
  }
  return false;
}

/* What the game's list showed for each place when the party healed itself. The game does not know of that, and leaves
 * the old figures there until it writes the list again. */
enum { kPlaces = 6 };
static struct { bool on; int hp, mp; } s_old[kPlaces];

void PascalUi_PartyHealed(const PascalPage *page) {
  for (int i = 0; i < kPlaces; i++) {
    s_old[i].on = page->party && page->member[i].shown;
    s_old[i].hp = page->member[i].hp, s_old[i].mp = page->member[i].mp;
  }
}

/* Who stands where changed without the game knowing: its list is of the party as it was, until it writes it again. */
static bool s_moved;
void PascalUi_PartyMoved(void) { s_moved = true; }
static bool Rewritten(const PascalPage *page) {
  for (int i = 0; i < kPlaces; i++) {
    const int offset = Word(kOrder + 2 * i);
    const PascalMember *m = &page->member[i];
    if (offset >= kRecordSize * kRecordCount) {
      if (m->shown) return false;
    } else if (!m->shown || m->hp != Word(kRecords + offset + kHp) || m->mp != Word(kRecords + offset + kMp)) {
      return false;
    }
  }
  return true;
}

void PascalUi_ForgetParty(void) { memset(s_old, 0, sizeof(s_old)), s_moved = false; }

/* Who stands in a place of the party. */
static bool ReadCard(const PascalPage *page, int place, int active_actor, bool in_battle, bool choosing, Card *c) {
  const int offset = Word(kOrder + 2 * place), record = offset / kRecordSize, at = kRecords + offset;
  memset(c, 0, sizeof(*c));
  if (offset % kRecordSize || record >= kRecordCount) return false;
  const PascalMember *m = &page->member[place];
  if (s_moved && page->party && Rewritten(page)) s_moved = false;
  if (page->party && !s_moved ? !m->shown : !(g_ram[at + 1] & 0x80)) return false;
  c->level = Word(at + kLevel);
  c->hp = Word(at + kHp), c->most_hp = Word(at + kMostHp);
  c->mp = Word(at + kMp), c->most_mp = Word(at + kMostMp);
  c->choosing = choosing;
  LiveAilment(Word(at + kStatus), c->ailment);
  if (s_old[place].on && (m->hp != s_old[place].hp || m->mp != s_old[place].mp)) s_old[place].on = false;
  if (page->party && !s_moved) {
    c->piece = &m->name;
    /* In battle the game subtracts damage in memory before its messages and animations catch up. */
    if (in_battle && !s_old[place].on) {
      if (m->hp >= 0) c->hp = m->hp;
      if (m->most_hp > 0) c->most_hp = m->most_hp;
      if (m->mp >= 0) c->mp = m->mp;
    }
    if (in_battle && m->status.last && !IsAilmentLabel(m->status.text)) c->command = &m->status;
  }
  if (page->party) c->marked = page->cursor_member >= 0 ? page->cursor_member == place : offset == active_actor;
  if (record < kPeople) {
    PascalUi_PersonName(&g_ram[kNames + 8 * record], c->name, sizeof(c->name));
    c->race = PascalUi_HumanName();
  } else {
    const char *name = PascalUi_NameOf(kPascalThing_Demon, Word(at + kDemon));
    snprintf(c->name, sizeof(c->name), "%s", name ? name : "");
    c->race = PascalUi_NameOf(kPascalThing_Class, Word(at + kClass));
  }
  if (c->piece && c->piece->text) c->piece = NULL;
  c->alignment = PascalGameState_AlignmentOf(Word(at + kAlignment));
  return true;
}

static uint32_t HealthColor(int hp, int most) {
  return hp * 4 <= most ? PascalTheme_Bad() : hp * 2 <= most ? 0xFFFFD166 : PascalTheme_Good();
}

static void Figure(PascalPaint *p, float x, float y, float w, const char *label, int value, int most, uint32_t color) {
  char text[16], limit[16];
  PascalPaint_Text(p, kPascalFace_Strong, 20, x, y + 9, kPascalAlign_Left, PascalTheme_Dim(), label);
  snprintf(limit, sizeof(limit), "/%d", most);
  const float small = PascalPaint_Text(p, kPascalFace_Text, 21, x + w, y + 8, kPascalAlign_Right, PascalTheme_Dim(),
                                       limit);
  snprintf(text, sizeof(text), "%d", value);
  PascalPaint_Text(p, kPascalFace_Strong, 31, x + w - small - 2, y, kPascalAlign_Right,
                   value * 4 <= most && most ? color : PascalTheme_Text(), text);
}

static void DrawCard(PascalFrame *f, const Card *c, int place, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  const float pad = 16, inner = w - 2 * pad;
  const bool down = c->hp <= 0;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, c->marked ? PascalTheme_Gold() : PascalTheme_Edge());
  PascalPaint_Fill(p, x, y + 24, 4, h - 24, PascalTheme_Alignment(c->alignment));
  char text[64];
  snprintf(text, sizeof(text), "%d", place + 1);
  PascalPaint_Text(p, kPascalFace_Strong, 20, x + w - 12, y + 6, kPascalAlign_Right, PascalTheme_Dim(), text);
  const uint32_t ink = down ? PascalTheme_Bad() : PascalTheme_Text();
  if (c->piece) PascalUi_Piece(p, c->piece, kPascalFace_Strong, 32, x + pad, y + 8, inner - 26, kPascalAlign_Left, ink);
  else PascalPaint_TextFit(p, kPascalFace_Strong, 32, x + pad, y + 8, inner - 26, kPascalAlign_Left, ink, c->name);
  snprintf(text, sizeof(text), "Lv %d   %s", c->level, c->race ? c->race : "");
  PascalPaint_TextFit(p, kPascalFace_Text, 21, x + pad, y + 44, inner, kPascalAlign_Left, PascalTheme_Dim(), text);
  /* Below each other, or side by side in a card that is low and wide. */
  const bool beside = (h - 78) / 3 < 46 && inner > 300;
  const float step = beside ? 0 : (h - 78) / 3, half = beside ? (inner - 24) / 2 : inner, mp = x + pad + inner - half;
  Figure(p, x + pad, y + 70, half, "HP", c->hp, c->most_hp, PascalTheme_Bad());
  PascalUi_Gauge(p, x + pad, y + 104, half, 8, c->most_hp ? (float)c->hp / (float)c->most_hp : 0, 0xFF2E9E62,
                    HealthColor(c->hp, c->most_hp));
  if (c->most_mp) {
    Figure(p, mp, y + 70 + step, half, "MP", c->mp, c->most_mp, PascalTheme_Law());
    PascalUi_Gauge(p, mp, y + 104 + step, half, 8, (float)c->mp / (float)c->most_mp, 0xFF3A62C8, 0xFF8FB4FF);
  }
  if (*c->ailment && c->choosing && c->command) {
    PascalUi_Piece(p, c->command, kPascalFace_Strong, 22, x + pad, y + h - 32, inner / 2 - 6, kPascalAlign_Left,
                   PascalTheme_Dim());
    PascalPaint_TextFit(p, kPascalFace_Strong, 22, x + pad + inner, y + h - 32, inner / 2 - 6, kPascalAlign_Right,
                        PascalTheme_Gold(), c->ailment);
  } else if (*c->ailment) {
    PascalPaint_TextFit(p, kPascalFace_Strong, 22, x + pad, y + h - 32, inner, kPascalAlign_Left, PascalTheme_Gold(),
                        c->ailment);
  } else if (c->command) {
    PascalUi_Piece(p, c->command, kPascalFace_Strong, 22, x + pad, y + h - 32, inner, kPascalAlign_Left,
                   PascalTheme_Dim());
  }
}

void PascalUi_Party(PascalFrame *f) {
  enum { kGap = 12, kLeastWidth = 236 };
  PascalPaint *p = &f->paint;
  PascalBattle b;
  const bool battle = (g_ram[kBattleOn] & 0x40) && !(Word(kBattleFlags) & kBattleOver) && PascalBattle_Read(&b);
  const bool choosing = battle && !b.fighting && b.menu != kPascalMenu_None;
  const int active_actor = choosing && !g_ram[kTalking] && b.menu != kPascalMenu_Main && b.menu != kPascalMenu_Confirm
      ? b.actor : -1;
  const float room = p->width - 2 * f->margin;
  int columns = kPlaces;
  if ((room - (kPlaces - 1) * kGap) / kPlaces < kLeastWidth) columns = 3;
  const int rows = kPlaces / columns;
  const float w = (room - (float)(columns - 1) * kGap) / (float)columns;
  const float top = f->bar_y + 14, h = (f->strip_y - top - 8 - (float)(rows - 1) * kGap) / (float)rows;
  for (int i = 0; i < kPlaces; i++) {
    Card c;
    const float x = f->margin + (float)(i % columns) * (w + kGap), y = top + (float)(i / columns) * (h + kGap);
    if (ReadCard(f->page, i, active_actor, battle, choosing, &c)) DrawCard(f, &c, i, x, y, w, h);
    else PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  }
}

/* The same in a column beside a map: a row for each member. */
void PascalUi_PartyColumn(PascalFrame *f, float x, float y, float w, float h) {
  enum { kGap = 10, kMostRow = 104 };
  PascalPaint *p = &f->paint;
  const float row = fminf((h - (kPlaces - 1) * kGap) / kPlaces, kMostRow);
  char text[24];
  for (int i = 0; i < kPlaces; i++) {
    Card c;
    if (!ReadCard(f->page, i, -1, false, false, &c)) continue;
    PascalUi_Box(p, kPascalBox_Inset, x, y, w, row, PascalTheme_Edge());
    PascalPaint_Fill(p, x, y + 24, 4, row - 24, PascalTheme_Alignment(c.alignment));
    PascalPaint_TextFit(p, kPascalFace_Strong, 28, x + 18, y + 7, w * 0.55f, kPascalAlign_Left,
                        c.hp > 0 ? PascalTheme_Text() : PascalTheme_Bad(), c.name);
    snprintf(text, sizeof(text), "Lv %d", c.level);
    PascalPaint_Text(p, kPascalFace_Text, 21, x + w - 18, y + 12, kPascalAlign_Right, PascalTheme_Dim(), text);
    const float half = (w - 36 - 20) / 2, line = y + row - 18;
    snprintf(text, sizeof(text), "HP %d", c.hp);
    PascalPaint_Text(p, kPascalFace_Strong, 23, x + 18, line - 33, kPascalAlign_Left, PascalTheme_Text(), text);
    PascalUi_Gauge(p, x + 18, line, half, 7, c.most_hp ? (float)c.hp / (float)c.most_hp
                      : 0, 0xFF2E9E62, HealthColor(c.hp, c.most_hp));
    if (c.most_mp) {
      snprintf(text, sizeof(text), "MP %d", c.mp);
      PascalPaint_Text(p, kPascalFace_Strong, 23, x + 38 + half, line - 33, kPascalAlign_Left, PascalTheme_Text(),
                       text);
      PascalUi_Gauge(p, x + 38 + half, line, half, 7, (float)c.mp / (float)c.most_mp, 0xFF3A62C8, 0xFF8FB4FF);
    }
    y += row + kGap;
  }
}
