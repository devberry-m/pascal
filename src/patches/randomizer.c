#include "patches/randomizer.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/demons.h"
#include "game/items.h"
#include "game/places.h"
#include "patches/run.h"
#include "script/patch_file.h"

/* ROM. */
enum {
  kChests = 0x07AAC0, kChestSize = 4, kMostChests = 132, kChestKind = 2, kChestItem = 3, /* ends with FF */
  kDemons = 0x07CBFA, kDemonSize = 24, kDemonCount = 256, kDemonLevel = 0, kDropChance = 19, kDrop = 20,
  kMeetings = 0x07BD49, kMeetingCount = 60 * 16, /* whom one meets by chance: groups of sixteen demons */
  kShops = 0x03A1EA, kShopCount = 35, kShopBank = 0x030000, /* pointers to a count, less one, and item numbers */
};
enum {
  kItems = 256, kFirstEquipmentEnd = 0xB0, kFirstUsed = 0xB0, kFirstIncense = 0xBD, kIncenses = 6, kLastUsed = 0xE3,
};

/* ---- Items ---- */

/* The story, the shops' trades or the fusion of swords ask for these, so they stay where they are and turn up nowhere
 * else. Jewels and key items are not even looked at: their numbers begin after kLastUsed. */
static bool IsNeeded(int item) {
  static const uint8_t kNeeded[] = {
    0x10, 0x11, 0x12, 0x19, 0x1D, 0x2A, 0x2B, 0x2F, 0x30, 0x31, 0x38, 0x39, 0x3A, 0x3B, 0x3D, 0x3F, /* swords */
    0x77, 0x8F, 0x9F, 0xAF, /* the gear of one who is dead */
    0xB5 /* Hiranya */, 0xB9 /* Soma */, 0xBB /* Hangon Incense */, 0xE1 /* Wakimi Jar */, 0xB2 /* Magic Stone */,
  };
  return item > kLastUsed || memchr(kNeeded, item, sizeof(kNeeded)) != NULL;
}

/* There is only one of each, in a chest late in the game. These trade places. */
static bool IsTreasure(int item) {
  static const uint8_t kTreasures[] = {0x3C, 0x3E, 0x4E, 0x4F, 0x5E, 0x5F, 0x75, 0x76, 0x8D, 0x8E, 0x9D, 0x9E, 0xAD,
                                       0xAE};
  return memchr(kTreasures, item, sizeof(kTreasures)) != NULL;
}

/* Things every shop that has them should keep: they cure. */
static bool IsStaple(int item) {
  static const uint8_t kStaples[] = {0xB0, 0xB6, 0xB7, 0xB8, 0xBA};
  return memchr(kStaples, item, sizeof(kStaples)) != NULL;
}

/* The value at `x` on a line through points (x, y) that rise. */
static int Along(const int points[][2], int count, int x) {
  if (x <= points[0][0]) return points[0][1];
  for (int i = 1; i < count; i++)
    if (x <= points[i][0])
      return points[i - 1][1] + (points[i][1] - points[i - 1][1]) * (x - points[i - 1][0]) /
                                    (points[i][0] - points[i - 1][0]);
  return points[count - 1][1];
}
#define ALONG(points, x) Along(points, (int)(sizeof(points) / sizeof(*(points))), x)

/* The level of a party that would usually carry it, or 0 if it is no gear. */
static int LevelOf(int item, const PascalItem *p) {
  static const int kSwords[][2] = {{6, 3}, {9, 8}, {17, 18}, {25, 28}, {35, 36}, {45, 43}, {60, 50}, {80, 58},
                                   {100, 68}, {130, 77}, {160, 86}, {200, 95}};
  static const int kPrices[][2] = {{0, 3}, {5, 7}, {12, 12}, {25, 20}, {50, 30}, {100, 38}, {200, 48}, {350, 57},
                                   {500, 64}, {1000, 76}, {2000, 90}}; /* in thousands */
  if (item >= kFirstEquipmentEnd) return 0;
  return p->type == kPascalItem_Sword ? ALONG(kSwords, p->power) : ALONG(kPrices, p->buy / 1000);
}

static struct {
  bool gear, used;
  int level, type, buy;
} s_items[kItems];

static void ReadItems(void) {
  for (int i = 0; i < kItems; i++) {
    PascalItem p;
    memset(&s_items[i], 0, sizeof(s_items[i]));
    if (!PascalItem_Read(i, &p)) continue;
    /* LevelOf's price curve uses yen. Rebuilding the same shuffle after the
     * currency changes must give the same gear as before. */
    if (PascalItem_MaccaNow()) p.buy *= 10;
    s_items[i].level = LevelOf(i, &p);
    s_items[i].type = p.type;
    s_items[i].buy = p.buy;
    if (IsNeeded(i) || IsTreasure(i)) continue;
    s_items[i].gear = i < kFirstEquipmentEnd && !p.cursed;
    s_items[i].used = i >= kFirstUsed && (i < kFirstIncense || i >= kFirstIncense + kIncenses);
  }
}

/* ---- Luck ---- */

static uint32_t s_luck;

/* The same place holds the same in one playthrough, whatever else is shuffled. */
static void Begin(int number, int kind, int place) {
  s_luck = (uint32_t)number * 0x9E3779B1u ^ (uint32_t)(kind * 1000 + place + 1) * 0x85EBCA6Bu;
}
static int Below(int count) {
  s_luck += 0x6D2B79F5u;
  uint32_t t = (s_luck ^ s_luck >> 15) * (1u | s_luck);
  t = (t + (t ^ t >> 7) * (61u | t)) ^ t;
  return (int)((t ^ t >> 14) % (uint32_t)count);
}

/* Gear for a level: a little below it to a little above. Something of nearly every sort is left for all of them. */
static int SomeGear(int level) {
  int found[kItems], count = 0;
  for (int below = 10, above = 6; count < 5 && below < 100; below += 5, above += 3) {
    count = 0;
    for (int i = 0; i < kItems; i++)
      if (s_items[i].gear && s_items[i].level >= level - below && s_items[i].level <= level + above)
        found[count++] = i;
  }
  if (!count) {
    for (int i = 0; i < kItems; i++)
      if (s_items[i].gear) found[count++] = i;
  }
  return count ? found[Below(count)] : 0;
}
static int SomethingUsed(void) {
  int found[kItems], count = 0;
  for (int i = 0; i < kItems; i++) if (s_items[i].used) found[count++] = i;
  return count ? found[Below(count)] : kFirstIncense;
}
static int SomeIncense(void) { return kFirstIncense + Below(kIncenses); }

/* ---- The tables ---- */

/* How strong the demons around a chest are, by the game's number of the building (area.XX in places.txt). */
static int LevelAround(int x, int y) {
  static const uint8_t kLevels[][2] = {
    {0x03, 5}, {0x05, 6}, {0x06, 5}, {0x07, 7}, {0x08, 13}, {0x09, 16}, {0x0D, 20}, {0x0E, 26}, {0x0F, 32}, {0x11, 35},
    {0x12, 38}, {0x13, 41}, {0x14, 43}, {0x15, 48}, {0x16, 52}, {0x17, 12}, {0x19, 62}, {0x1C, 40}, {0x1D, 40},
    {0x1E, 52}, {0x2D, 58}, {0x2E, 58}, {0x2F, 57}, {0x35, 52}, {0x36, 53},
  };
  const int place = PascalPlaces_Area(x, y) & 0xFF;
  for (size_t i = 0; i < sizeof(kLevels) / sizeof(*kLevels); i++) if (kLevels[i][0] == place) return kLevels[i][1];
  return 40;
}

static void Chests(int number) {
  uint8_t *treasures[kMostChests];
  int count = 0;
  for (int i = 0; i < kMostChests; i++) {
    uint8_t *chest = RomPtr(kChests + (uint32_t)i * kChestSize);
    if (chest[0] == 0xFF) break;
    const int item = chest[kChestItem];
    if (chest[kChestKind] & 15 || IsNeeded(item)) continue;
    if (IsTreasure(item)) {
      treasures[count++] = chest + kChestItem;
      continue;
    }
    Begin(number, 1, i);
    const int kind = Below(100);
    chest[kChestItem] = (uint8_t)(kind < 45 ? SomeIncense() : kind < 80 ? SomeGear(LevelAround(chest[0], chest[1] & 63))
                                                                       : SomethingUsed());
  }
  Begin(number, 2, 0);
  for (int i = count - 1; i > 0; i--) {
    const int other = Below(i + 1);
    const uint8_t item = *treasures[i];
    *treasures[i] = *treasures[other], *treasures[other] = item;
  }
}

static void Drops(int number) {
  for (int i = 0; i < kDemonCount; i++) {
    uint8_t *demon = RomPtr(kDemons + (uint32_t)i * kDemonSize);
    const int item = demon[kDrop];
    if (!(demon[kDropChance] & 15) || IsNeeded(item) || IsTreasure(item)) continue;
    Begin(number, 3, i);
    demon[kDrop] = (uint8_t)(item < kFirstEquipmentEnd ? SomeGear(demon[kDemonLevel])
                             : Below(10) ? SomethingUsed() : SomeIncense());
  }
}

static uint8_t *Shop(int shop, int *count) {
  const uint8_t *at = RomPtr(kShops + (uint32_t)shop * 2);
  uint8_t *list = RomPtr(kShopBank | at[0] | at[1] << 8);
  *count = list[0] + 1;
  return list + 1;
}

static bool SimilarPrice(int a, int b) {
  const int x = s_items[a].buy, y = s_items[b].buy;
  return x <= 2 * y && y <= 2 * x;
}

/* Everything that is sold trades places with something of its sort and about its price. So all of it is still sold, and
 * nothing twice in one shop. */
static void Shops(int number) {
  enum { kNear = 3 };
  bool sold[kItems] = {false};
  uint8_t instead[kItems];
  int count;
  for (int i = 0; i < kItems; i++) instead[i] = (uint8_t)i;
  for (int s = 0; s < kShopCount; s++)
    for (const uint8_t *list = Shop(s, &count), *end = list + count; list < end; list++) sold[*list] = true;
  for (int type = 0; type <= kPascalItem_Use; type++) {
    int row[kItems], length = 0;
    for (int i = 0; i < kItems; i++) {
      if (!sold[i] || IsNeeded(i) || IsStaple(i) || s_items[i].type != type) continue;
      int at = length++;
      for (; at > 0 && s_items[row[at - 1]].buy > s_items[i].buy; at--) row[at] = row[at - 1];
      row[at] = i;
    }
    Begin(number, 4, type);
    for (int i = 0; i < length; i++) {
      const int most = i + kNear < length ? i + kNear : length - 1, other = i + Below(most - i + 1);
      const uint8_t item = instead[row[i]];
      /* A previous swap may have moved either item. Check both against the
       * original price at their destination so repeated swaps cannot drift. */
      if (!SimilarPrice(row[i], instead[row[other]]) || !SimilarPrice(row[other], item)) continue;
      instead[row[i]] = instead[row[other]], instead[row[other]] = item;
    }
  }
  for (int s = 0; s < kShopCount; s++)
    for (uint8_t *list = Shop(s, &count), *end = list + count; list < end; list++) *list = instead[*list];
}

/* How many levels above a demon its stand-in may be. Two more are a lot at level 5 and little at level 50. */
static int Gap(int level) {
  enum { kLeast = 2, kMost = 6 };
  const int gap = kLeast + level / 10;
  return gap < kMost ? gap : kMost;
}

/* Everybody who is met by chance somewhere trades places with somebody of about the same level. So all of them can
 * still be met. */
static void Demons(int number) {
  enum { kNear = 8 };
  uint8_t instead[kDemonCount], *met = RomPtr(kMeetings);
  int row[kDemonCount], level[kDemonCount], length = 0;
  bool there[kDemonCount];
  PascalDemon_MarkMet(there);
  for (int i = 0; i < kDemonCount; i++) {
    instead[i] = (uint8_t)i;
    level[i] = RomPtr(kDemons + (uint32_t)i * kDemonSize)[kDemonLevel];
    if (!there[i]) continue;
    int at = length++;
    for (; at > 0 && level[row[at - 1]] > level[i]; at--) row[at] = row[at - 1];
    row[at] = i;
  }
  Begin(number, 5, 0);
  for (int i = 0; i < length; i++) {
    int most = i;
    while (most + 1 < length && most - i < kNear && level[row[most + 1]] <= level[row[i]] + Gap(level[row[i]])) most++;
    /* Who has come here from below may not move up again: the gap would add up. */
    int other = i + Below(most - i + 1);
    const uint8_t demon = instead[row[i]];
    if (level[demon] + Gap(level[demon]) < level[row[other]]) other = i;
    instead[row[i]] = instead[row[other]], instead[row[other]] = demon;
  }
  for (int i = 0; i < kMeetingCount; i++) met[i] = instead[met[i]];
}

/* From the copy that was taken before the first change. */
static void Restore(uint32_t address, int size) {
  const uint8_t *stock = PascalPatch_Stock() + ((address >> 16) << 15 | (address & 0x7FFF));
  memcpy(RomPtr(address), stock, (size_t)size);
}
static void RestoreAll(void) {
  Restore(kChests, kMostChests * kChestSize);
  Restore(kDemons, kDemonCount * kDemonSize);
  Restore(kMeetings, kMeetingCount);
  for (int s = 0; s < kShopCount; s++) {
    const uint8_t *at = RomPtr(kShops + (uint32_t)s * 2);
    const uint32_t list = (uint32_t)(kShopBank | at[0] | at[1] << 8);
    Restore(list, *RomPtr(list) + 2);
  }
}

void PascalRandomizer_Update(void) {
  static int s_things, s_demons, s_number;
  const bool on = PascalRun_IsOn();
  const int things = on ? g_pascal_config.randomizer : kPascalRandomizer_Off;
  const int demons = on && g_pascal_config.random_demons;
  const int number = things || demons ? PascalRun_Take() : 0;
  if (things == s_things && demons == s_demons && number == s_number) return;
  if (!PascalPatch_Stock()) return;
  RestoreAll();
  s_things = things, s_demons = demons, s_number = number;
  if (demons) Demons(number);
  if (!things) return;
  ReadItems();
  Chests(number);
  Drops(number);
  if (things == kPascalRandomizer_FindsAndShops) Shops(number);
}
