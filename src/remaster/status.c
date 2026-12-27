#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "game/battle.h"
#include "game/demons.h"
#include "game/describe.h"
#include "game/pictures.h"
#include "patches/roster.h"
#include "remaster/book.h"
#include "remaster/ui.h"
#include "ui/panels.h"
#include "ui/script.h"

/* Somebody's page: everything the game spreads over several, on one. */

/* WRAM offsets; the fields are relative to a record. */
enum {
  kRecords = 0x1000, kRecordSize = 0x60, kPeople = 0x180, kNames = 0x0410, kPointsGiven = 0x0578, kPointsLeft = 0x0760,
  kPointRow = 0x0E9A,
  kDemon = 0x04, kClass = 0x06, kLevel = 0x0A, kExperience = 0x0C, kStats = 0x10, kAlignment = 0x1C, kFigures = 0x1E,
  kHp = 0x2E, kMostHp = 0x30, kMp = 0x32, kMostMp = 0x34, kBonuses = 0x36, kSkills = 0x3E, kWorn = 0x42, kUpkeep = 0x4A,
  kNothing = 0xFFFF, kFirstBoss = 0x100,
};
enum { kExperienceTable = 0x078C00, kLastLevel = 99 };
static const char *const kSlot[] = {"Sword", "Gun", "Bullets", "Head", "Body", "Arms", "Legs"};
enum { kSlots = sizeof(kSlot) / sizeof(*kSlot) };
enum { kPad = 26, kGap = 18 };

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

/* All the experience it takes to leave a level. */
static int Leaves(int level) {
  const uint8_t *entry = RomPtr(kExperienceTable + 3 * (uint32_t)level);
  return level < 1 ? 0 : entry[0] | entry[1] << 8 | entry[2] << 16;
}

static void Heading(PascalPaint *p, float x, float y, float w, const char *text) {
  PascalPaint_Text(p, kPascalFace_Strong, 22, x, y, kPascalAlign_Left, PascalTheme_Gold(), text);
  const float used = PascalPaint_TextWidth(p, kPascalFace_Strong, 22, text) + 14;
  PascalPaint_Fill(p, x + used, y + 15, w - used, 1.5f, PascalTheme_Edge());
}

static void Panel(PascalPaint *p, float x, float y, float w, float h) {
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
}

static void Points(PascalPaint *p, float x, float y, float w, const char *label, int value, int most, uint32_t from,
                   uint32_t to) {
  char text[24];
  PascalPaint_Text(p, kPascalFace_Strong, 26, x, y + 12, kPascalAlign_Left, PascalTheme_Dim(), label);
  snprintf(text, sizeof(text), " / %d", most);
  const float used = PascalPaint_Text(p, kPascalFace_Text, 28, x + w, y + 10, kPascalAlign_Right, PascalTheme_Dim(),
                                      text);
  snprintf(text, sizeof(text), "%d", value);
  PascalPaint_Text(p, kPascalFace_Strong, 42, x + w - used, y, kPascalAlign_Right, PascalTheme_Text(), text);
  PascalUi_Gauge(p, x, y + 50, w, 11, most ? (float)value / (float)most : 0, from, to);
}

/* From the start of this level to the next. */
static void Experience(PascalPaint *p, float x, float y, float w, int have, int level) {
  enum { kEnds = 46 };
  const int first = Leaves(level - 1), next = Leaves(level), from = have < first ? 0 : first;
  char text[64];
  snprintf(text, sizeof(text), "%d / %d", have, next);
  const float used = PascalPaint_Text(p, kPascalFace_Text, 25, x, y, kPascalAlign_Left, PascalTheme_Text(), text) + 12;
  snprintf(text, sizeof(text), "(%d more to level %d)", next - have, level + 1);
  if (PascalPaint_TextWidth(p, kPascalFace_Text, 25, text) > w - used)
    snprintf(text, sizeof(text), "(%d more)", next - have);
  PascalPaint_TextFit(p, kPascalFace_Text, 25, x + used, y, w - used, kPascalAlign_Left, PascalTheme_Dim(), text);
  snprintf(text, sizeof(text), "%d", level);
  PascalPaint_Text(p, kPascalFace_Strong, 24, x, y + 34, kPascalAlign_Left, PascalTheme_Text(), text);
  snprintf(text, sizeof(text), "%d", level + 1);
  PascalPaint_Text(p, kPascalFace_Strong, 24, x + w, y + 34, kPascalAlign_Right, PascalTheme_Dim(), text);
  PascalUi_Gauge(p, x + kEnds, y + 45, w - 2 * kEnds, 11, next > from ? (float)(have - from) / (float)(next - from) : 0,
                 0xFFB07A1E, PascalTheme_Gold());
}

/* A person or a demon, standing on the lower edge, every dot the same number of pixels. */
static void Portrait(PascalPaint *p, const uint32_t *picture, bool person, float x, float y, float w, float h) {
  const int above = person ? 12 : 0, tall = kPascalPictureHeight - above; /* none of the people reaches higher */
  const int dot = (int)(h * p->scale / (float)tall);
  if (!picture || dot < 1) return;
  const float wide = (float)(dot * kPascalPictureWidth) / p->scale, high = (float)(dot * tall) / p->scale;
  PascalPaint_Sprite(p, picture + above * kPascalPictureWidth, kPascalPictureWidth, kPascalPictureWidth, tall,
                     x + (w - wide) / 2, y + h - high, wide, high, 1);
}

/* Their name, in `buffer` if it is a person's. */
static const char *NameOf(int record, char *buffer, size_t size) {
  const int id = Word(kRecords + record + kDemon);
  if (record >= kPeople) return PascalUi_NameOf(id >= kFirstBoss ? kPascalThing_Boss : kPascalThing_Demon, id & 0xFF);
  PascalUi_PersonName(&g_ram[kNames + record / kRecordSize * 8], buffer, size);
  return buffer;
}

/* A button at the left end of `x`, or the right one. Returns its width. */
static float Key(PascalPaint *p, bool next, float x, float y) {
  const char *name = PascalBook_TurnName(next);
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 24, name) + 26;
  PascalUi_Box(p, kPascalBox_Tag, next ? x - w : x, y, w, 38, PascalTheme_Gold());
  PascalPaint_Text(p, kPascalFace_Strong, 24, next ? x - w / 2 : x + w / 2, y + 4, kPascalAlign_Center,
                   PascalTheme_Gold(), name);
  return w;
}

void PascalUi_ListPages(PascalPaint *p, float x, float y) {
  static const char *const kNames3[] = {"Party", "Reserve", "Reserve 2"};
  enum { kSize = 28, kAround = 18, kHigh = 42 };
  int page, pages;
  if (!PascalRoster_List(&page, &pages) || pages < 2) return;
  x += Key(p, false, x, y + 2) + 10;
  for (int i = 0; i < pages && i < 3; i++) {
    const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, kSize, kNames3[i]) + 2 * kAround;
    PascalUi_Box(p, kPascalBox_Tag, x, y, w, kHigh, i == page ? PascalTheme_Gold() : PascalTheme_Dim());
    PascalPaint_Text(p, kPascalFace_Strong, kSize, x + w / 2, y + 3, kPascalAlign_Center,
                     i == page ? PascalTheme_Text() : PascalTheme_Dim(), kNames3[i]);
    x += w + 8;
  }
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 24, PascalBook_TurnName(true)) + 28;
  Key(p, true, x + w, y + 2);
}

/* At the right of the heading: who comes before and after, and where one is. */
static void Turning(PascalPaint *p, float right, float from) {
  enum { kNameSize = 27, kNameMost = 210, kMiddle = 190 };
  PascalViewing v;
  char text[32], name[48];
  if (!PascalRoster_Viewing(&v) || v.count < 2) return;
  if (right - from < 2 * kNameMost + kMiddle + 160) from = -1; /* no room for the names */
  float x = right - Key(p, true, right, 34) - 14;
  if (from >= 0) {
    PascalPaint_TextFit(p, kPascalFace_Text, kNameSize, x - kNameMost, 35, kNameMost, kPascalAlign_Left,
                        PascalTheme_Dim(), NameOf(v.next, name, sizeof(name)));
    x -= kNameMost + 10;
  }
  snprintf(text, sizeof(text), "%d / %d", v.place + 1, v.count);
  PascalPaint_Text(p, kPascalFace_Strong, 30, x - kMiddle / 2, v.party || v.reserve ? 16 : 32, kPascalAlign_Center,
                   PascalTheme_Text(), text);
  if (v.party || v.reserve) PascalPaint_Text(p, kPascalFace_Strong, 24, x - kMiddle / 2, 54, kPascalAlign_Center,
                                             PascalTheme_Gold(), v.reserve ? "Reserve" : "Party");
  x -= kMiddle + 10;
  if (from >= 0) {
    PascalPaint_TextFit(p, kPascalFace_Text, kNameSize, x, 35, kNameMost, kPascalAlign_Right, PascalTheme_Dim(),
                        NameOf(v.previous, name, sizeof(name)));
    x -= kNameMost + 14;
  }
  const float w = PascalPaint_TextWidth(p, kPascalFace_Strong, 24, PascalBook_TurnName(false)) + 26;
  Key(p, false, x - w, 34);
}

/* The six figures, with what equipment adds to them in gold. */
static void Stats(PascalFrame *f, int at, float x, float y, float w, bool sharing) {
  enum { kMost = 40, kRow = 45 };
  static const char *const kNames6[] = {"Strength", "Wisdom", "Magic", "Vitality", "Speed", "Luck"};
  PascalPaint *p = &f->paint;
  char text[24];
  const float name = 150, bar = w - name - 66;
  for (int i = 0; i < 6; i++, y += kRow) {
    const int value = Word(at + kStats + 2 * i), extra = f->page->record < kPeople
        ? (int16_t)Word(at + kBonuses + 2 * i) : 0;
    if (sharing && Word(kPointRow) % 6 == i) PascalUi_Cursor(p, x - 14, y - 1, w + 28, kRow - 5);
    PascalPaint_Text(p, kPascalFace_Text, 28, x, y + 2, kPascalAlign_Left, PascalTheme_Text(), kNames6[i]);
    PascalUi_Gauge(p, x + name, y + 14, bar, 12, (float)value / kMost, 0xFFB88A2C, PascalTheme_Gold());
    if (extra > 0 && extra <= value)
      PascalUi_Gauge(p, x + name, y + 14, bar, 12, (float)(value - extra) / kMost, 0xFF2E9E62, PascalTheme_Good());
    else if (!extra)
      PascalUi_Gauge(p, x + name, y + 14, bar, 12, (float)value / kMost, 0xFF2E9E62, PascalTheme_Good());
    snprintf(text, sizeof(text), "%d", value);
    PascalPaint_Text(p, kPascalFace_Strong, 31, x + w, y, kPascalAlign_Right, extra > 0 ? PascalTheme_Gold()
                     : PascalTheme_Text(), text);
  }
}

/* What fighting comes down to. In the equipment list also what the thing under the cursor changes. */
static void Fighting(PascalFrame *f, int at, float x, float y, float w) {
  enum { kRow = 38, kFigureCount = 8 };
  static const char *const kPerson[] = {"Sword attack", "Sword accuracy", "Gun attack", "Gun accuracy", "Defense",
                                        "Evasion",
                                        "Magic power", "Magic effect"};
  static const char *const kDemonFigures[] = {"Attack", "Accuracy", NULL, NULL, "Defense", "Evasion", "Magic power",
                                              "Magic effect"};
  PascalPaint *p = &f->paint;
  PascalStatChange changes[kPascalStatChanges];
  const bool person = f->page->record < kPeople, choosing = person && PascalStatPreview_Read(changes);
  char text[24];
  for (int i = 0; i < kFigureCount; i++) {
    const char *name = person ? kPerson[i] : kDemonFigures[i];
    /* A demon's one attack is kept where people have the gun's. */
    const int value = Word(at + kFigures + 2 * (!person && i < 2 ? i + 2 : i));
    if (!name) continue;
    PascalPaint_Text(p, kPascalFace_Text, 28, x, y, kPascalAlign_Left, PascalTheme_Text(), name);
    snprintf(text, sizeof(text), "%d", value);
    PascalPaint_Text(p, kPascalFace_Strong, 30, x + w * (choosing ? 0.68f : 1), y - 1, kPascalAlign_Right,
                     PascalTheme_Text(), text);
    if (choosing && changes[i].now != changes[i].then) {
      const int change = changes[i].then - changes[i].now;
      const uint32_t ink = change > 0 ? PascalTheme_Good() : PascalTheme_Bad();
      PascalIcon_Draw(p, change > 0 ? kPascalIcon_Up : kPascalIcon_Down, x + w * 0.76f, y + 18, 22, ink);
      snprintf(text, sizeof(text), "%d", changes[i].then);
      PascalPaint_Text(p, kPascalFace_Strong, 30, x + w, y - 1, kPascalAlign_Right, ink, text);
    }
    y += kRow;
  }
  if (!choosing) return;
  for (int i = kFigureCount; i < kPascalStatChanges; i++) {
    if (changes[i].now == changes[i].then) continue;
    snprintf(text, sizeof(text), "%+d", changes[i].then - changes[i].now);
    PascalPaint_Text(p, kPascalFace_Text, 28, x, y, kPascalAlign_Left, PascalTheme_Text(), changes[i].name);
    PascalPaint_Text(p, kPascalFace_Strong, 30, x + w, y - 1, kPascalAlign_Right,
                     changes[i].then > changes[i].now ? PascalTheme_Good() : PascalTheme_Bad(), text);
    y += kRow;
  }
}

static void Worn(PascalFrame *f, int at, float x, float y, float w, float h) {
  PascalPaint *p = &f->paint;
  const float row = h / kSlots;
  for (int i = 0; i < kSlots; i++, y += row) {
    const int item = Word(at + kWorn + 2 * i);
    PascalPaint_Text(p, kPascalFace_Text, 22, x, y + 6, kPascalAlign_Left, PascalTheme_Dim(), kSlot[i]);
    if (item == kNothing) {
      PascalPaint_Fill(p, x + 104, y + 20, 22, 2, PascalTheme_Dim());
      continue;
    }
    char facts[192];
    const char *name = PascalUi_NameOf(kPascalThing_Item, item & 0xFF);
    PascalDescribe_ItemFacts(item & 0xFF, facts, sizeof(facts));
    const char *rest = strstr(facts, "\xC2\xB7 "); /* the slot itself comes first */
    PascalPaint_TextFit(p, kPascalFace_Strong, 30, x + 104, y, w - 104, kPascalAlign_Left, PascalTheme_Text(), name
                        ? name : "?");
    if (rest) rest += 3;
    else rest = facts;
    if (row > 100)
      PascalPaint_Paragraph(p, kPascalFace_Text, 22, x + 104, y + 36, w - 104, PascalTheme_Dim(),
                            PascalUi_WithSides(rest), -1, true);
    else
      PascalPaint_TextFit(p, kPascalFace_Text, 22, x + 104, y + 36, w - 104, kPascalAlign_Left, PascalTheme_Dim(),
                          rest);
  }
}

/* A demon's skills, each with its description. Returns where it ended. */
static float Skills(PascalPaint *p, int at, float x, float y, float w) {
  enum { kSkillCount = 3, kSkillsEnd = 0x6A }; /* what demons only do as enemies comes after */
  int shown = 0;
  for (int i = 0; i < kSkillCount; i++) {
    PascalSkill skill;
    const int number = Word(at + kSkills + 2 * i);
    if (number >= kSkillsEnd || !PascalSkill_Read(number, &skill)) continue;
    y += PascalUi_Details(p, kPascalThing_Skill, number, x, y, w, true) + 20;
    shown++;
  }
  if (!shown) PascalPaint_Text(p, kPascalFace_Text, 28, x, y, kPascalAlign_Left, PascalTheme_Dim(),
                               "Normal attacks only"), y += 50;
  return y;
}

/* How it takes each kind of attack, the plain ones left out. */
static float Takes(PascalPaint *p, bool person, int record, int demon, bool boss, float x, float y, float w) {
  static const char *const kWord[] = {"", "weak", "", "resists", "immune", "reflects", "absorbs"};
  const int columns = w < 480 ? 2 : 3;
  const float column = w / (float)columns;
  int shown = 0;
  for (int kind = 0; kind < kPascalKind_Support; kind++) {
    const PascalAffinity a = person ? PascalBattle_OwnAffinity(record, (PascalKind)kind)
                                    : PascalBattle_KindAffinity(demon, boss, (PascalKind)kind);
    if (!kWord[a.kind][0]) continue;
    const float cx = x + (float)(shown % columns) * column, cy = y + (float)(shown / columns) * 31;
    const uint32_t ink = a.kind == kPascalAffinity_Weak ? PascalTheme_Bad() : a.kind == kPascalAffinity_Resist
        ? PascalTheme_Law()
        : PascalTheme_Good();
    const float used = PascalPaint_Text(p, kPascalFace_Text, 23, cx, cy, kPascalAlign_Left, PascalTheme_Text(),
                                        PascalDescribe_Kind(kind));
    PascalPaint_TextFit(p, kPascalFace_Strong, 23, cx + used + 7, cy, column - used - 14, kPascalAlign_Left, ink,
                        kWord[a.kind]);
    shown++;
  }
  if (!shown) PascalPaint_Text(p, kPascalFace_Text, 23, x, y, kPascalAlign_Left, PascalTheme_Dim(), "None");
  return (float)((shown + columns - 1) / columns + !shown) * 31;
}

/* Where an item is worn, or -1. */
static int SlotOf(int item) {
  char facts[192];
  PascalDescribe_ItemFacts(item, facts, sizeof(facts));
  for (int i = 0; i < kSlots; i++) {
    const size_t length = strlen(kSlot[i]);
    if (!strncmp(facts, kSlot[i], length) && (!facts[length] || facts[length] == ' ')) return i;
  }
  return -1;
}

/* What the thing under the list's cursor would replace. */
static void WornNow(PascalPaint *p, int at, int slot, float x, float y, float w) {
  const int item = Word(at + kWorn + 2 * slot);
  Heading(p, x, y, w, "Currently equipped");
  if (item == kNothing) {
    PascalPaint_Text(p, kPascalFace_Text, 28, x, y + 38, kPascalAlign_Left, PascalTheme_Dim(), "Nothing");
    return;
  }
  char facts[192];
  const char *name = PascalUi_NameOf(kPascalThing_Item, item & 0xFF);
  PascalDescribe_ItemFacts(item & 0xFF, facts, sizeof(facts));
  PascalPaint_TextFit(p, kPascalFace_Strong, 30, x, y + 38, w, kPascalAlign_Left, PascalTheme_Text(), name ? name
                      : "?");
  PascalPaint_Paragraph(p, kPascalFace_Text, 22, x, y + 76, w, PascalTheme_Dim(), PascalUi_WithSides(facts), -1,
                        true);
}

/* The game's own list, in the place of the equipment. */
static void List(PascalFrame *f, int at, float x, float y, float w, float bottom) {
  enum { kRow = 47, kKind = 170 };
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const PascalPiece *chosen = NULL;
  bool items = page->sheet_lines > 0, worn = true;
  for (int i = 0; i < page->sheet_lines; i++) {
    const PascalPiece *first = &page->sheet[i].piece[0];
    items &= page->sheet[i].count && first->thing == kPascalThing_Item;
    worn &= items && SlotOf(first->number) >= 0;
  }
  if (items) Heading(p, x, y - 4, w, worn ? "Equipment" : "Items"), y += 38;
  for (int i = 0; i < page->sheet_lines; i++, y += kRow) {
    const PascalLine *line = &page->sheet[i];
    if (i == page->cursor_sheet) {
      PascalUi_Cursor(p, x - 14, y - 2, w + 28, kRow - 4);
      chosen = &line->piece[0];
    }
    const PascalPiece *first = &line->piece[0];
    const int slot = line->count && first->thing == kPascalThing_Item ? SlotOf(first->number) : -1;
    for (int k = 0; k < line->count; k++) {
      const PascalPiece *piece = &line->piece[k];
      if (piece->figures) PascalUi_Piece(p, piece, kPascalFace_Strong, 30, x + w, y + 2, 100, kPascalAlign_Right,
                                         PascalTheme_Text());
      else PascalUi_Piece(p, piece, kPascalFace_Text, 30, x, y + 2, slot < 0 ? w - 70 : w - kKind, kPascalAlign_Left,
                          PascalTheme_Text());
    }
    if (slot >= 0) PascalPaint_Text(p, kPascalFace_Text, 25, x + w - kKind + 14, y + 6, kPascalAlign_Left,
                                    PascalTheme_RowInk(i == page->cursor_sheet, PascalTheme_Dim()), kSlot[slot]);
  }
  if (chosen && chosen->thing) {
    PascalPaint_Fill(p, x, y + 4, w, 1.5f, PascalTheme_Edge());
    y += 16;
    if (y + 184 < bottom) y += PascalUi_Details(p, chosen->thing, chosen->number, x, y, w, true) + 22;
    const int slot = chosen->thing == kPascalThing_Item ? SlotOf(chosen->number) : -1;
    if (slot >= 0 && f->page->record < kPeople && y + 130 < bottom) WornNow(p, at, slot, x, y, w);
  }
}

/* Questions and points to share out, below the figures. */
static void Asked(PascalFrame *f, float x, float y, float w, bool sharing) {
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  char text[48];
  if (sharing) {
    snprintf(text, sizeof(text), "Points left: %d", Word(kPointsLeft));
    PascalPaint_Text(p, kPascalFace_Strong, 34, x, y, kPascalAlign_Left, PascalTheme_Gold(), text);
    y += 54;
  }
  /* The game's own line about the points is the only one until it asks. */
  for (int i = 0; i < page->lines && (!sharing || page->lines > 1); i++) {
    const PascalLine *line = &page->line[i];
    if (line->message) {
      y += PascalPaint_Paragraph(p, kPascalFace_Text, 30, x, y, w, PascalTheme_Text(), line->message->english,
                                 line->message->shown, true) + 6;
      continue;
    }
    for (int k = 0; k < line->count; k++) {
      const PascalPiece *piece = &line->piece[k];
      const float at = x + (float)(piece->first - 3) * 22;
      if (piece->chosen) PascalUi_Cursor(p, x - 14, y - 2, w + 28, 42);
      PascalUi_Piece(p, piece, kPascalFace_Strong, 30, at, y, w, kPascalAlign_Left, PascalTheme_Text());
    }
    if (line->count) y += 44;
  }
}

void PascalUi_Status(PascalFrame *f) {
  PascalPaint *p = &f->paint;
  const PascalPage *page = f->page;
  const int at = kRecords + page->record, id = Word(at + kDemon);
  const bool person = page->record < kPeople, boss = !person && id >= kFirstBoss, sharing = person &&
      Word(kPointsGiven) != 0;
  const bool asking = sharing && page->lines > 1;
  const int side = PascalGameState_AlignmentOf(Word(at + kAlignment));
  const float m = 40, top = 128, bottom = p->height - 36, all = p->width - 2 * m - 2 * kGap;
  const float wa = all * 0.31f, wb = all * 0.33f, wc = all - wa - wb, xa = m, xb = xa + wa + kGap, xc = xb + wb + kGap;
  char text[96], name[48] = "";

  PascalUi_Ground(p, 0, 0, p->width, p->height);
  PascalUi_Header(p, 104);
  PascalPaint_Fill(p, 0, 0, 10, 104 - PascalPaint_Dot(p, 2), PascalTheme_Alignment((PascalAlignment)side));
  const char *known = NameOf(page->record, name, sizeof(name));
  const float used = PascalPaint_Text(p, kPascalFace_Strong, 60, m, 18, kPascalAlign_Left, PascalTheme_Text(), known
                                      ? known : "");
  const char *race = person ? PascalUi_HumanName() : PascalUi_NameOf(kPascalThing_Class, Word(at + kClass));
  snprintf(text, sizeof(text), "%s   Lv %d", race ? race : "", Word(at + kLevel));
  const float ends = m + used + 28 + PascalPaint_Text(p, kPascalFace_Text, 34, m + used + 28, 41, kPascalAlign_Left,
                                                      PascalTheme_Dim(), text);
  Turning(p, p->width - m, ends);

  /* How they are. */
  float y = top;
  {
    /* Lower where the space below is for a question. */
    const float h = person && (sharing || page->lines) ? 320 : 400;
    PascalUi_Box(p, kPascalBox_Inset, xa, y, wa, h, PascalTheme_Edge());
    /* The box is black, and so are the outlines of the figures. */
    PascalPaint_Fill(p, xa + 10, y + 10, wa - 20, h - 20, 0xFF1C2A3A);
    Portrait(p, person ? PascalPicture_Person(page->record / kRecordSize)
                 : PascalPicture_Demon(id, (uint32_t)snes_frame_counter), person, xa + 20, y + 20, wa - 40, h - 36);
    if (person && !page->record) /* the game has no picture of the hero */
      PascalPaint_Text(p, kPascalFace_Strong, 24, xa + 24, y + 18, kPascalAlign_Left, PascalTheme_Gold(),
                       "PLACEHOLDER");
    y += h + kGap;
  }
  const int level = Word(at + kLevel);
  const bool learns = person && level < kLastLevel;
  float h = 226 + (learns ? 76 : 0) + (Word(at + kMostMp) ? 0 : -74);
  Panel(p, xa, y, wa, h);
  float line = y + 20;
  Points(p, xa + kPad, line, wa - 2 * kPad, "HP", Word(at + kHp), Word(at + kMostHp), 0xFF2E9E62, PascalTheme_Good());
  line += 74;
  if (Word(at + kMostMp)) {
    Points(p, xa + kPad, line, wa - 2 * kPad, "MP", Word(at + kMp), Word(at + kMostMp), 0xFF3A62C8, 0xFF8FB4FF);
    line += 74;
  }
  if (learns) {
    Experience(p, xa + kPad, line, wa - 2 * kPad, Word(at + kExperience) | Word(at + kExperience + 2) << 16, level);
    line += 78;
  }
  PascalUi_AlignmentGauge(p, xa + kPad, line + 14, wa - 2 * kPad, 9, Word(at + kAlignment) & 0xFF);
  for (int i = 0; i < 3; i++) /* its own side stands out */
    PascalPaint_Text(p, i == side ? kPascalFace_Strong : kPascalFace_Text, i == side ? 24 : 20,
                     xa + kPad + (wa - 2 * kPad) * 0.5f * (float)i, line + (i == side ? 26 : 28),
                     (PascalAlign[]){kPascalAlign_Left, kPascalAlign_Center, kPascalAlign_Right}[i],
                     i == side ? PascalTheme_Alignment((PascalAlignment)side) : PascalTheme_Dim(),
                     PascalUi_SideName((PascalLeaning)i));
  y += h + kGap;
  if (y < bottom - 60) {
    Panel(p, xa, y, wa, bottom - y);
    if (person) {
      if (sharing || page->lines) {
        Asked(f, xa + kPad, y + 20, wa - 2 * kPad, sharing);
      } else {
        Heading(p, xa + kPad, y + 16, wa - 2 * kPad, "Resistances");
        Takes(p, true, page->record, 0, false, xa + kPad, y + 54, wa - 2 * kPad);
      }
    } else {
      PascalDemon demon;
      if (!boss && PascalDemon_Read(id & 0xFF, &demon)) {
        snprintf(text, sizeof(text), "Summon cost %d, upkeep %d.%d MAG per step", demon.summon_price,
                 demon.upkeep / 10,
                 demon.upkeep % 10);
        PascalPaint_TextFit(p, kPascalFace_Text, 24, xa + kPad, y + 14, wa - 2 * kPad, kPascalAlign_Left,
                            PascalTheme_Dim(), text);
      }
    }
  }

  /* What they can do. */
  Panel(p, xb, top, wb, 352);
  Heading(p, xb + kPad, top + 18, wb - 2 * kPad, "Abilities");
  Stats(f, at, xb + kPad, top + 60, wb - 2 * kPad, sharing && !asking);
  const float second = top + 352 + kGap;
  Panel(p, xb, second, wb, bottom - second);
  Heading(p, xb + kPad, second + 18, wb - 2 * kPad, "In battle");
  Fighting(f, at, xb + kPad, second + 58, wb - 2 * kPad);

  Panel(p, xc, top, wc, bottom - top);
  if (page->sheet_lines) {
    List(f, at, xc + kPad, top + 22, wc - 2 * kPad, bottom - 16);
  } else if (person) {
    Heading(p, xc + kPad, top + 18, wc - 2 * kPad, "Equipment");
    Worn(f, at, xc + kPad, top + 62, wc - 2 * kPad, bottom - top - 80);
  } else {
    Heading(p, xc + kPad, top + 18, wc - 2 * kPad, "Skills");
    const float end = Skills(p, at, xc + kPad, top + 58, wc - 2 * kPad);
    Heading(p, xc + kPad, end + 6, wc - 2 * kPad, "Resistances");
    Takes(p, false, 0, id & 0xFF, boss, xc + kPad, end + 46, wc - 2 * kPad);
  }
}
