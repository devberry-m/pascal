#include "game/demons.h"

#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/battle.h"
#include "game/fusion.h"
#include "game/places.h"
#include "patches/demon_memory.h"

/* ROM tables. */
enum {
  kDemonTable = 0x07CBFA, kDemonSize = 24,
  kFirstBoss = 0x100,           /* bosses follow the demons in the same table */
  kRaceEnds = 0x03E74C, kRaces = 36, /* the first demon after each race */
  kBossRaces = 0x03E770,
  kBlowTable = 0x07CB0F, kBlowSize = 9, kBlowRows = 15, /* the last number means everybody */
  kHabitTable = 0x07CB96, kHabitSize = 4, kHabitRows = 25,
  /* Meetings: the map is cut into blocks of 4 by 4 squares, the city into blocks of 8 by 8. */
  kBlockGroups = 0x07B909, kBlockPlaces = 0x04C000,
  kMeetings = 0x07BD49, kMeetingSize = 16, kMeetingGroups = 60,
  kRates = 0x07C10F, kRateMask = 63,
  kCityOld = 0x02917A, kCityRuins = 0x02923A, kCityFlood = 0x0293FA,
};
/* WRAM. */
enum { kFlags = 0x07C0, kWarFlag = 0x2F, kFloodFlag = 0x9E };
/* The bytes of a demon that are not plain figures. */
enum {
  kGroupByte = 12, kBlowByte = 14, kHabitByte = 15, kSkillBytes = 16, kDropByte = 19, kDropItem = 20,
  kMoneyByte = 21, kUpkeepByte = 22, kTalkByte = 23,
};
enum {
  kFirstTalker = 11,  /* races before this one never talk */
  kLastWinner = 4,    /* temperaments up to this one can be won */
  kFirstLiving = 0xB9, /* these leave magnetite, those before them magic stones */
};

static const uint8_t *Row(int id) { return RomPtr(kDemonTable + (uint32_t)(id * kDemonSize)); }
static bool Flag(int id) { return g_ram[kFlags + id / 8] >> id % 8 & 1; }

static int RaceOf(int demon) {
  int race = 0;
  while (race < kRaces && demon >= *RomPtr(kRaceEnds + (uint32_t)race)) race++;
  return race;
}

/* The game's short scale for rewards: up to 7 it multiplies, from 8 on it starts again with an eighth. */
static int Scaled(int amount, int scale) { return scale < 8 ? amount * scale : amount / 8 * (scale - 7); }

/* Rewards that come by luck: the square of the scale, against a random byte. */
static int Permille(int scale) { return scale ? (scale * scale / 2 + 1) * 1000 / 256 : 0; }

/* A row is a line of hurdles for a random byte: it goes on past every one that it clears, and 0 stops nobody.
 * Gives the odds, of 256, of ending at each hurdle. */
static void Hurdles(const uint8_t *row, int count, int *odds) {
  int lowest = 0; /* random bytes below this have stopped already */
  for (int i = 0; i < count; i++) {
    const int hurdle = row[i];
    odds[i] = 0;
    if (!hurdle || hurdle < lowest) continue;
    odds[i] = hurdle + 1 - lowest;
    lowest = hurdle + 1;
  }
}

static void ReadHabits(const uint8_t *d, PascalDemon *out) {
  int odds[kBlowSize];
  const int blows = d[kBlowByte] & 15, habit = d[kHabitByte] & 31;
  if (blows < kBlowRows) {
    Hurdles(RomPtr(kBlowTable + (uint32_t)(blows * kBlowSize)), kBlowSize, odds);
    out->blows_least = -1;
    for (int i = 0; i < kBlowSize; i++) {
      if (!odds[i]) continue;
      if (out->blows_least < 0) out->blows_least = i;
      out->blows_most = i;
    }
    if (out->blows_least < 0) out->blows_least = 0;
  } else {
    out->blows_all = true, out->blows_least = out->blows_most = 1;
  }
  for (int i = 0; i < 3; i++) out->skills[i] = (PascalDemonSkill){-1, 0};
  out->plain_chance = 100;
  if (habit >= kHabitRows) return;
  Hurdles(RomPtr(kHabitTable + (uint32_t)(habit * kHabitSize)), kHabitSize, odds);
  for (int i = 0; i < 3; i++) {
    const int id = d[kSkillBytes + i];
    if (id == 0xFF) continue;
    out->skills[i] = (PascalDemonSkill){id, (odds[i + 1] * 100 + 128) / 256};
    out->plain_chance -= out->skills[i].chance;
  }
}

static bool Read(int id, int race, PascalDemon *out) {
  const uint8_t *d = Row(id);
  PascalFusionFigures figures;
  PascalFusion_Figures(id, &figures); /* the same rules hold for enemies */
  out->race = race;
  out->level = figures.level, out->hp = figures.hp, out->mp = figures.mp;
  memcpy(out->stats, figures.stats, sizeof(out->stats));
  out->alignment = figures.alignment;
  out->attack = figures.power, out->hit = figures.accuracy, out->defence = figures.defense;
  out->evasion = figures.evasion, out->magic_power = figures.magic_power, out->magic_effect = figures.magic_effect;
  ReadHabits(d, out);

  const int group = d[kGroupByte] >> 4;
  if (group >= 8) out->group_least = out->group_most = group - 7;
  else out->group_least = group > 4 ? group - 3 : 1, out->group_most = group + 3 > 8 ? 8 : group + 3;

  out->money = Scaled(out->level * 8, d[kMoneyByte] >> 4);
  if (id >= kFirstLiving) out->magnetite = Scaled(out->level * 4, d[kMoneyByte] & 15);
  else out->stone_permille = Permille(d[kMoneyByte] & 15);
  out->drop_permille = Permille(d[kDropByte] & 15);
  out->drop = out->drop_permille ? d[kDropItem] : -1;
  return true;
}

bool PascalDemon_Read(int demon, PascalDemon *out) {
  memset(out, 0, sizeof(*out));
  if (demon < 0 || demon >= PASCAL_DEMON_COUNT) return false;
  out->id = demon;
  Read(demon, RaceOf(demon), out);
  out->summon_price = out->level * 32;
  out->upkeep = Row(demon)[kUpkeepByte];
  out->can_join = out->race >= kFirstTalker && Row(demon)[kTalkByte] >> 4 <= kLastWinner;
  return true;
}

bool PascalBoss_Read(int boss, PascalDemon *out) {
  memset(out, 0, sizeof(*out));
  if (boss < 0 || boss >= PASCAL_BOSS_COUNT) return false;
  out->id = boss, out->boss = true;
  Read(kFirstBoss + boss, *RomPtr(kBossRaces + (uint32_t)boss), out);
  out->group_least = out->group_most = 0;
  return true;
}

int PascalDemon_Experience(const PascalDemon *demon, int level) {
  const int id = demon->id + (demon->boss ? kFirstBoss : 0);
  if (id < 0 || id >= kFirstBoss + PASCAL_BOSS_COUNT || id == PASCAL_DEMON_COUNT) return 0;
  int points = Scaled(Row(id)[0] * 4, Row(id)[kDropByte] >> 4);
  const int ahead = level - Row(id)[0], steps = abs(ahead) / 4;
  if (ahead < 0) {
    const uint32_t shifted = (uint32_t)points << (steps > 5 ? 5 : steps);
    points = g_pascal_config.bug_fixes && shifted > 0xFFFFu ? 0xFFFF : (int)(shifted & 0xFFFFu);
  } else if (steps) {
    points /= steps;
  }
  return points ? points : 1;
}

bool PascalDemon_Fusable(int demon) {
  PascalFusionPair pair;
  return PascalFusion_Recipes(demon, &pair, 1) > 0;
}

/* ---- Where they live ---- */

/* The number of the group in a part of the map, or -1 where it is safe. */
static int DungeonGroup(int x, int y, bool after_war) {
  if (!PascalPlaces_Used(x, y)) return -1;
  const uint32_t block = (uint32_t)((y >> 2) * 64 + (x >> 2) * 2);
  const int place = *RomPtr(kBlockPlaces + block);
  if (!*RomPtr(kRates + (uint32_t)(place & kRateMask))) return -1;
  const bool others = after_war && (place == 0x0A || place == 0x1F);
  return RomPtr(kBlockGroups + block)[1] + (others ? 9 : 0);
}

/* The group of sixteen that waits on a square, or NULL. */
static const uint8_t *GroupAt(bool city, int x, int y) {
  int group;
  if (city) {
    if (x < 0 || y < 0 || x > 127 || y > 255) return NULL;
    const bool old = !Flag(kWarFlag), flood = !old && Flag(kFloodFlag);
    const int block = (y >> 3) * 16 + (x >> 3) - (old ? 256 : 0);
    if (block < 0 || block >= (old ? 96 : flood ? 256 : 224)) return NULL;
    const uint8_t *entry = RomPtr((old ? kCityOld : flood ? kCityFlood : kCityRuins) + (uint32_t)(block * 2));
    if (!entry[1]) return NULL;
    group = entry[0];
  } else {
    group = DungeonGroup(x, y, Flag(kWarFlag));
  }
  return group >= 0 && group < kMeetingGroups ? RomPtr(kMeetings + (uint32_t)(group * kMeetingSize)) : NULL;
}

static void MarkGroup(int group, bool met[256]) {
  for (int i = 0; group >= 0 && group < kMeetingGroups && i < kMeetingSize; i++)
    met[*RomPtr(kMeetings + (uint32_t)(group * kMeetingSize + i))] = true;
}

void PascalDemon_MarkMet(bool met[256]) {
  /* A group and how often it comes, for each block of the city in its three times. */
  static const struct { uint32_t blocks; int count; } kCities[] = {{kCityOld, 96}, {kCityRuins, 224}, {kCityFlood, 256}};
  memset(met, 0, 256 * sizeof(*met));
  for (int y = 0; y < kPascalMapHeight; y++)
    for (int x = 0; x < kPascalMapWidth; x++)
      MarkGroup(DungeonGroup(x, y, false), met), MarkGroup(DungeonGroup(x, y, true), met);
  for (size_t city = 0; city < sizeof(kCities) / sizeof(*kCities); city++)
    for (int i = 0; i < kCities[city].count; i++) {
      const uint8_t *block = RomPtr(kCities[city].blocks + (uint32_t)(2 * i));
      if (block[1]) MarkGroup(block[0], met);
    }
}

static int Share(const uint8_t *group, int demon) {
  int count = 0;
  for (int i = 0; group && i < kMeetingSize; i++) count += group[i] == demon;
  return count;
}

typedef struct Tally { PascalHome home; int met, blocks; } Tally;

static int ByChance(const void *a, const void *b) {
  const PascalHome *p = a, *q = b;
  return p->chance != q->chance ? q->chance - p->chance : p->city != q->city ? p->city - q->city : p->area - q->area;
}

int PascalDemon_Homes(int demon, PascalHome *out, int max) {
  enum { kMost = 128 };
  static Tally tally[kMost];
  const char *districts[kMost];
  int count = 0;
  if (demon < 0 || demon >= PASCAL_DEMON_COUNT) return 0;
  /* Every part of an area counts, so that the chance holds for a walk through all of it. */
  for (int y = 0; y < kPascalMapHeight; y += 2)
    for (int x = 0; x < kPascalMapWidth; x += 2) {
      const uint8_t *group = GroupAt(false, x, y);
      if (!group) continue;
      const int area = PascalPlaces_Area(x, y);
      if (area == kPascalNoArea) continue;
      int i = 0;
      while (i < count && tally[i].home.area != area) i++;
      if (i == kMost) continue;
      if (i == count) tally[count++] = (Tally){{false, area, x, y, 0}, 0, 0}, districts[i] = NULL;
      if (Share(group, demon) && !tally[i].met) tally[i].home.x = x, tally[i].home.y = y;
      tally[i].met += Share(group, demon), tally[i].blocks++;
    }
  int left, top, right, bottom;
  const int indoors = count;
  PascalCity_Bounds(&left, &top, &right, &bottom);
  for (int y = top; y <= bottom; y += 4)
    for (int x = left; x <= right; x += 4) {
      const uint8_t *group = GroupAt(true, x, y);
      if (!group || !PascalCity_Tile(x, y).walkable) continue;
      const char *district = PascalCity_District(x, y);
      if (!district || !*district) continue;
      int i = indoors;
      while (i < count && strcmp(districts[i], district)) i++;
      if (i == kMost) continue;
      if (i == count) tally[count++] = (Tally){{true, -1, x, y, 0}, 0, 0}, districts[i] = district;
      if (Share(group, demon) && !tally[i].met) tally[i].home.x = x, tally[i].home.y = y;
      tally[i].met += Share(group, demon), tally[i].blocks++;
    }
  PascalHome homes[kMost];
  int found = 0;
  for (int i = 0; i < count; i++) {
    if (!tally[i].met) continue;
    const int slots = tally[i].blocks * kMeetingSize, chance = (tally[i].met * 100 + slots / 2) / slots;
    homes[found] = tally[i].home, homes[found++].chance = chance ? chance : 1;
  }
  qsort(homes, (size_t)found, sizeof(*homes), ByChance);
  if (found > max) found = max;
  if (found > 0) memcpy(out, homes, (size_t)found * sizeof(*homes));
  return found > 0 ? found : 0;
}

int PascalDemon_MetAt(bool city, int x, int y, PascalMeeting *out, int max) {
  const uint8_t *group = GroupAt(city, x, y);
  int count = 0;
  for (int i = 0; group && i < kMeetingSize; i++) {
    int first = 0;
    while (group[first] != group[i]) first++;
    if (first < i || group[i] >= PASCAL_DEMON_COUNT) continue;
    const int chance = (Share(group, group[i]) * 100 + kMeetingSize / 2) / kMeetingSize;
    int at = count;
    while (at > 0 && out[at - 1].chance < chance) at--;
    if (at >= max) continue;
    if (count == max) count--;
    memmove(&out[at + 1], &out[at], (size_t)(count++ - at) * sizeof(*out));
    out[at] = (PascalMeeting){group[i], chance};
  }
  return count;
}

int PascalDemon_MetHere(PascalMeeting *out, int max) {
  int x, y;
  if (PascalPlaces_Here(&x, &y)) return PascalDemon_MetAt(false, x, y, out, max);
  PascalCity_Here(&x, &y);
  return PascalDemon_MetAt(true, x, y, out, max);
}

bool PascalDemon_Owned(int demon) {
  enum { kRecords = 0x1000, kSize = 0x60, kFirst = 4, kEnd = 16, kState = 1, kThere = 0x80, kNumber = 4 };
  for (int i = kFirst; i < kEnd; i++) {
    const uint8_t *r = &g_ram[kRecords + i * kSize];
    if (r[kState] & kThere && (r[kNumber] | r[kNumber + 1] << 8) == demon) return true;
  }
  return false;
}

bool PascalDemon_OnRecord(int demon) { return PascalDemon_Known(demon) || PascalMemory_Owned(demon); }
