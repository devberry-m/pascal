#include "game/describe.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/items.h"

/* ---- Sentences ---- */

enum { kSentenceSize = 128 };
/* The last are for skills that do something else once the broken spells are fixed. */
static char s_items[PASCAL_ITEMS][kSentenceSize], s_skills[PASCAL_SKILLS][kSentenceSize],
    s_fixed[PASCAL_SKILLS][kSentenceSize];

static void AddLine(char *line) {
  char(*table)[kSentenceSize] = s_items;
  int count = PASCAL_ITEMS;
  char *at = line + 5, *end;
  if (!strncmp(line, "skill.", 6)) table = s_skills, count = PASCAL_SKILLS, at++;
  else if (!strncmp(line, "fixed.", 6)) table = s_fixed, count = PASCAL_SKILLS, at++;
  else if (strncmp(line, "item.", 5)) return;
  const long index = strtol(at, &end, 16);
  if (end == at || *end != ' ' || index < 0 || index >= count) return;
  while (*end == ' ') end++;
  size_t length = strcspn(end, "\r\n");
  while (length && end[length - 1] == ' ') length--;
  if (length >= kSentenceSize) length = kSentenceSize - 1;
  memcpy(table[index], end, length);
  table[index][length] = 0;
}

static const char *Sentence(char (*table)[kSentenceSize], int count, int index) {
  static bool loaded;
  if (!loaded) {
    loaded = true;
    FILE *f = fopen("translations/en/descriptions.txt", "r");
    if (f) {
      char line[512];
      while (fgets(line, sizeof(line), f)) AddLine(line);
      fclose(f);
    }
  }
  return index >= 0 && index < count && table[index][0] ? table[index] : NULL;
}

const char *PascalDescribe_Item(int item) { return Sentence(s_items, PASCAL_ITEMS, item); }
const char *PascalDescribe_Skill(int skill) {
  const char *fixed = g_pascal_config.spell_fixes ? Sentence(s_fixed, PASCAL_SKILLS, skill) : NULL;
  return fixed ? fixed : Sentence(s_skills, PASCAL_SKILLS, skill);
}

/* ---- Facts ---- */

static const char *const kKinds[kPascalKind_Count] = {
  "Sword", "Gun", "Fire", "Ice", "Electric", "Force", "Nerve", "Almighty",
  "Expel", "Death", "Mind", "Bind", "Charge", "Dex", "Needle", "Support"};
static const char *const kAilments[kPascalAilment_Count] = {
  "", "happy", "panic", "seal", "shock", "freeze", "bind", "sleep", "charm", "curse",
  "frog", "fly", "poison", "paralysis", "stone", "down", "death"};
static const char *const kStatNames[PASCAL_STATS] = {"Str", "Wis", "Mag", "Vit", "Spd", "Luk"};

const char *PascalDescribe_Kind(int kind) { return kind >= 0 && kind < kPascalKind_Count ? kKinds[kind] : ""; }
const char *PascalDescribe_Ailment(int ailment) {
  return ailment >= 0 && ailment < kPascalAilment_Count ? kAilments[ailment] : "";
}

typedef struct Line {
  char *out;
  size_t size, length;
  bool full;
} Line;

static Line Begin(char *out, size_t size) {
  if (size) *out = 0;
  return (Line){out, size, 0, !size};
}

/* One more fact, or none if it does not fit whole. */
static void Fact(Line *line, const char *format, ...) {
  char fact[96];
  va_list args;
  va_start(args, format);
  vsnprintf(fact, sizeof(fact), format, args);
  va_end(args);
  const char *dot = line->length ? " \xC2\xB7 " : "";
  const size_t more = strlen(dot) + strlen(fact);
  if (line->full || line->length + more >= line->size) {
    line->full = true;
    return;
  }
  snprintf(line->out + line->length, line->size - line->length, "%s%s", dot, fact);
  line->length += more;
}

static void Range(char *out, size_t size, int least, int most, const char *one, const char *many) {
  if (least == most) snprintf(out, size, "%d %s", least, least == 1 ? one : many);
  else snprintf(out, size, "%d-%d %s", least, most, many);
}

static void TargetFact(Line *line, PascalTarget target, int least, int most, int fails) {
  char text[48];
  switch (target) {
    case kPascalTarget_Enemy: Fact(line, "one enemy"); break;
    case kPascalTarget_Enemies:
      Range(text, sizeof(text), least, most, "enemy", "enemies");
      Fact(line, "%s", text);
      break;
    case kPascalTarget_Group: Fact(line, "enemy group"); break;
    case kPascalTarget_AllEnemies: Fact(line, "all enemies"); break;
    case kPascalTarget_Self: Fact(line, "user"); break;
    case kPascalTarget_Ally: case kPascalTarget_Ailing: Fact(line, "one ally"); break;
    case kPascalTarget_Person: Fact(line, "one human"); break;
    case kPascalTarget_Party: Fact(line, "party"); break;
    case kPascalTarget_None: break;
  }
  if (fails) Fact(line, "%d%% fail chance", fails);
}

static void AilmentFact(Line *line, PascalAilment ailment, int chance, bool by_wisdom) {
  if (!ailment) return;
  if (chance >= 100) Fact(line, "%s", kAilments[ailment]);
  else Fact(line, "%s %d%%%s", kAilments[ailment], chance, by_wisdom ? " at equal Wis" : "");
}

static void WhereFact(Line *line, bool battle, bool field) {
  if (battle && !field) Fact(line, "in battle");
  if (field && !battle) Fact(line, "outside battle");
}

/* All a spell says, whether cast or let out of a bottle, which may change how far it reaches. */
static void SpellFacts(Line *line, const PascalSkill *skill, PascalTarget target, int least, int most) {
  Fact(line, "%s", kKinds[skill->kind]);
  TargetFact(line, target, least, most, skill->fails);
  if (skill->effect == kPascalEffect_Strike) Fact(line, "%d%% of normal attack", skill->power);
  else if (skill->power) Fact(line, "power %d", skill->power);
  AilmentFact(line, skill->ailment, skill->chance, skill->by_wisdom);
}

void PascalDescribe_SkillFacts(int id, char *out, size_t size) {
  Line line = Begin(out, size);
  PascalSkill skill;
  if (!PascalSkill_Read(id, &skill)) return;
  SpellFacts(&line, &skill, skill.target, skill.hits_min, skill.hits_max);
  if (skill.cost) Fact(&line, "%d MP", skill.cost);
  /* that most spells are for battle goes without saying */
  if (skill.field) WhereFact(&line, skill.battle, skill.field);
}

static void WearerFacts(Line *line, const PascalItem *item) {
  static const char *const kSides[8] = {
    "nobody", "Law", "Neutral", "Law or Neutral", "Chaos", "Law or Chaos", "Neutral or Chaos", ""};
  const char *side = kSides[item->law | item->neutral << 1 | item->chaos << 2];
  if (*side) Fact(line, "%s only", side);
  if (item->men != item->heroine) Fact(line, item->men ? "men only" : "heroine only");
}

/* Kinds that armor treats alike share one fact. Every piece stops Expel and dulls Ice, Electric, Charge and Dex a
 * little, so that is not worth a word. */
static void GuardFacts(Line *line, const PascalItem *item) {
  static const struct { int value; const char *verb; } kVerbs[] = {
    {PASCAL_ABSORBS, "absorbs"}, {PASCAL_REFLECTS, "reflects"}, {PASCAL_REFLECTS_HALF, "reflects half of"},
    {0, "blocks"}, {25, "quarters"}, {50, "halves"},
    {150, "weak to"}, {200, "weak to"}, {250, "weak to"}, {300, "weak to"}};
  for (size_t v = 0; v < sizeof(kVerbs) / sizeof(kVerbs[0]); v++) {
    char list[80] = "";
    size_t length = 0;
    for (int kind = 0; kind < kPascalKind_Support; kind++) {
      if (item->taken[kind] != kVerbs[v].value || (kind == kPascalKind_Expel && !item->taken[kind])) continue;
      length += (size_t)snprintf(list + length, sizeof(list) - length, "%s%c%s", length ? ", " : "",
                                 tolower((unsigned char)kKinds[kind][0]), kKinds[kind] + 1);
      if (length >= sizeof(list)) break;
    }
    if (length) Fact(line, "%s %s", kVerbs[v].verb, list);
  }
}

static void GearFacts(Line *line, const PascalItem *item) {
  static const char *const kTypes[] = {"Sword", "Gun", "Bullets", "Head", "Body", "Arms", "Legs"};
  char text[48];
  Fact(line, "%s", kTypes[item->type]);
  if (item->type <= kPascalItem_Gun) {
    Fact(line, "attack %d", item->power);
    Fact(line, "accuracy %d", item->hit);
    const bool sword = item->type == kPascalItem_Sword;
    if (!item->hits_max) Fact(line, "enemy group");
    else if (item->hits_max > 1) {
      Range(text, sizeof(text), item->hits_min, item->hits_max, sword ? "hit" : "enemy", sword ? "hits" : "enemies");
      Fact(line, "%s", text);
    }
    if (item->fails) Fact(line, "%d%% fail chance", item->fails);
  } else if (item->type == kPascalItem_Bullets) {
    Fact(line, "attack +%d", item->power);
    /* Some bullets count as Support, which no demon resists. That word would only puzzle here. */
    if (item->kind != kPascalKind_Gun && item->kind != kPascalKind_Support)
      Fact(line, "%s type", kKinds[item->kind]);
    AilmentFact(line, item->ailment, item->chance, false);
  } else {
    Fact(line, "defense %d", item->defense);
    if (item->evasion) Fact(line, "evasion %d", item->evasion);
  }
  bool same = item->bonuses[0] > 0;
  for (int i = 1; i < PASCAL_STATS; i++) same = same && item->bonuses[i] == item->bonuses[0];
  if (same) Fact(line, "all stats +%d", item->bonuses[0]);
  else
    for (int i = 0; i < PASCAL_STATS; i++)
      if (item->bonuses[i]) Fact(line, "%s +%d", kStatNames[i], item->bonuses[i]);
  if (item->type >= kPascalItem_Head) GuardFacts(line, item);
  if (item->cursed) Fact(line, "cursed");
  WearerFacts(line, item);
}

void PascalDescribe_ItemFacts(int id, char *out, size_t size) {
  Line line = Begin(out, size);
  PascalItem item;
  PascalSkill skill;
  if (!PascalItem_Read(id, &item)) return;
  switch (item.type) {
    case kPascalItem_Use:
      if (PascalSkill_Read(item.skill, &skill)) SpellFacts(&line, &skill, item.target, item.hits_min, item.hits_max);
      else TargetFact(&line, item.target, item.hits_min, item.hits_max, 0);
      WhereFact(&line, item.battle, item.field);
      break;
    case kPascalItem_Gem: Fact(&line, "Gem"); break;
    case kPascalItem_Key: Fact(&line, "Key item"); break;
    default: GearFacts(&line, &item); break;
  }
}

void PascalDescribe_Prices(int id, int *buy, int *sell) {
  PascalItem item;
  PascalItem_Read(id, &item);
  if (buy) *buy = item.buy;
  if (sell) *sell = item.sell;
}
