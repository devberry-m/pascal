#include <stdio.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "ui/panels.h"

/* WRAM offsets; character fields are relative to the character's record. */
enum {
  kParty = 0x0700, kChosen = 0x0715, kPage = 0x0688, kList = 0x06A0,
  kRow = 0x09F3, kListKind = 0x09F4, kListEquipment = 0x8C,
  kSceneStack = 0x1916, /* saved stack pointer of the task that runs menus */
  kRecords = 0x1000, kLevel = 0x0A, kStats = 0x10, kBonuses = 0x36, kEquipped = 0x42,
  kSlots = 7, kHeroine = 0x60, kNothing = 0xFFFF, kStatCap = 40,
  kEquipmentTable = 0x07ACC5, kEquipmentSize = 12,
};
enum { kStr, kInt, kMag, kVit, kSpd, kLuk, kStatCount };

typedef struct Derived {
  int values[10];
} Derived;
static const char *const kNames[10] = {
  "Sword power", "Sword accuracy", "Gun power", "Gun accuracy", "Defense",
  "Evasion", "Magic power", "Magic effect", "Max HP", "Max MP"};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
/* The game divides by shifting and then adds the last bit shifted out. */
static int Halve(int value, int shift) { return (value >> shift) + (value >> (shift - 1) & 1); }
static int Least(int a, int b) { return a < b ? a : b; }

static const uint8_t *Equipment(int item) {
  return RomPtr(kEquipmentTable) + (item & 0xFF) * kEquipmentSize;
}

/* The figures the game would show for a character wearing these seven things. */
static Derived Derive(int record, const int *worn) {
  const int at = kRecords + record, level = Word(at + kLevel);
  int stats[kStatCount], rank = 0;
  for (int i = 0; i < 6; i++)
    if (Word(kParty + 2 * i) == record) { rank = i; break; }
  for (int i = 0; i < kStatCount; i++)
    stats[i] = Word(at + kStats + 2 * i) - Word(at + kBonuses + 2 * i);
  for (int i = 0; i < kSlots; i++)
    for (int pair = 0; worn[i] != kNothing && pair < 3; pair++) {
      const int bonus = Equipment(worn[i])[4 + pair];
      stats[2 * pair] += bonus >> 4;
      stats[2 * pair + 1] += bonus & 15;
    }
  for (int i = 0; i < kStatCount; i++) stats[i] = Least(stats[i], kStatCap);
  const int aim = Halve(stats[kStr], 2) + Halve(stats[kLuk], 2) + stats[kSpd];
  const bool back = rank >= 2; /* the back of the party hits less and is hit less */
  Derived d = {{0}};
  if (worn[0] != kNothing) {
    d.values[0] = Equipment(worn[0])[1] + stats[kStr];
    d.values[1] = Equipment(worn[0])[2] + aim;
    if (back) d.values[1] -= d.values[1] >> 3;
  }
  if (worn[1] != kNothing && worn[2] != kNothing) {
    d.values[2] = Equipment(worn[1])[1] + Equipment(worn[2])[1];
    d.values[3] = Equipment(worn[1])[2] + aim;
    if (back) d.values[3] -= d.values[3] >> 3;
  }
  d.values[4] = Halve(stats[kVit] + stats[kSpd], 1);
  d.values[5] = Halve(stats[kInt], 2) + Halve(stats[kLuk], 2) + stats[kSpd];
  for (int i = 3; i < kSlots; i++)
    if (worn[i] != kNothing) {
      d.values[4] += Equipment(worn[i])[1];
      d.values[5] += Equipment(worn[i])[2];
    }
  if (back) d.values[4] += d.values[4] >> 3, d.values[5] += d.values[5] >> 3;
  d.values[6] = Halve(stats[kInt], 3) + stats[kMag];
  d.values[7] = Halve(stats[kMag], 3) + stats[kInt];
  const int divisor = record == kHeroine ? 5 : 4;
  const int body = Halve(stats[kStr], 1) + stats[kVit];
  d.values[8] = Least((body + divisor / 2) / divisor * (level + 1) + (record == kHeroine ? 12 : 14), 999);
  if (record >= kHeroine)
    d.values[9] = Least(Halve(Halve(stats[kMag], 1) + stats[kInt], 3) * (level + 4) + 4, 999);
  return d;
}

/* The equipment list is open and waiting for a choice. */
static bool Choosing(void) {
  enum { kListReturn = 0x01A3AF };
  const int stack = Word(kSceneStack);
  return g_ram[kListKind] == kListEquipment && !(g_ram[kRow] & 0x80) && stack < 0x2000 - 4 &&
         (Word(stack + 2) | g_ram[stack + 4] << 16) == kListReturn;
}

static const uint8_t kSlotEnd[kSlots] = {0x40, 0x50, 0x60, 0x78, 0x90, 0xA0, 0xB0};

void PascalStatPreview_Try(int record, int item, PascalStatChange *out) {
  enum { kPeople = 4, kRecordSize = 0x60 };
  if (record < 0 || record >= kPeople * kRecordSize || record % kRecordSize) {
    for (int i = 0; i < kPascalStatChanges; i++) out[i] = (PascalStatChange){kNames[i], 0, 0};
    return;
  }
  int worn[kSlots], slot = 0;
  for (int i = 0; i < kSlots; i++) worn[i] = Word(kRecords + record + kEquipped + 2 * i);
  const Derived now = Derive(record, worn);
  while (slot < kSlots - 1 && (item & 0xFF) >= kSlotEnd[slot]) slot++;
  worn[slot] = item & 0xFF;
  const Derived then = Derive(record, worn);
  for (int i = 0; i < kPascalStatChanges; i++) out[i] = (PascalStatChange){kNames[i], now.values[i], then.values[i]};
}

bool PascalStatPreview_Read(PascalStatChange *out) {
  enum { kPeople = 4, kRecordSize = 0x60 };
  if (!Choosing()) return false;
  const int page = Word(kPage), index = page * 10 + g_ram[kRow], record = Word(kChosen);
  if (page >= 3 || index >= 30 || record >= kPeople * kRecordSize || record % kRecordSize) return false;
  const int item = Word(kList + 2 * index);
  if (item == kNothing || (item & 0xFF) >= kSlotEnd[kSlots - 1]) return false;
  PascalStatPreview_Try(record, item, out);
  return true;
}

bool PascalStatPreview_Draw(PascalCanvas *c) {
  PascalStatChange changes[kPascalStatChanges];
  if (!PascalStatPreview_Read(changes)) return false;

  enum { kSize = 26, kRowHeight = 32, kWidth = 400, kPad = 14 };
  int rows = 0;
  for (int i = 0; i < kPascalStatChanges; i++) rows += changes[i].now != changes[i].then;
  const int height = (rows ? rows : 1) * kRowHeight + 2 * kPad;
  const int left = c->width - kWidth - 24;
  int y = c->height - height - 44; /* over the stat bars, clear of the status strip */
  PascalCanvas_Fill(c, left, y, kWidth, height, PascalPanel_Back() | 0xF0000000u);
  y += kPad;
  if (!rows) PascalCanvas_Text(c, left + kPad, y, kSize, PascalPanel_Text(), "No change");
  for (int i = 0; i < kPascalStatChanges; i++) {
    const int change = changes[i].then - changes[i].now;
    if (!change) continue;
    char text[64];
    PascalCanvas_Text(c, left + kPad, y, kSize, PascalPanel_Text(), changes[i].name);
    snprintf(text, sizeof(text), "%d > %d (%+d)", changes[i].now, changes[i].then, change);
    PascalCanvas_Text(c, left + kWidth - kPad - PascalCanvas_TextWidth(kSize, text), y, kSize,
                      change > 0 ? 0xFF7FE08A : 0xFFFF9080, text);
    y += kRowHeight;
  }
  return true;
}
