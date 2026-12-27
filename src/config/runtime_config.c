#include "config/runtime_config.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "config/options.h"

#define PASCAL_CONFIG_FILE "pascal.ini"
#define PASCAL_CONFIG_TEMP "pascal.ini.tmp"

PascalRuntimeConfig g_pascal_config = {.encounter_rate = 100, .magnetite_use = 100, .difficulty = 1,
                                      .damage_taken = 100, .damage_dealt = 100, .experience = 100, .money = 100};
static bool s_new = true;
static struct { bool on; PascalRuntimeConfig before; } s_held;

static const struct {
  const char *key;
  int *value;
  int maximum;
} kSettings[] = {
  {"Hud", &g_pascal_config.hud, 1},
  {"HighContrast", &g_pascal_config.high_contrast, 1},
  {"HdSprites", &g_pascal_config.hd_sprites, 1},
  {"English", &g_pascal_config.english, 1},
  {"Script", &g_pascal_config.script, 4},
  {"EncounterRate", &g_pascal_config.encounter_rate, 200},
  {"MagnetiteUse", &g_pascal_config.magnetite_use, 200},
  {"Difficulty", &g_pascal_config.difficulty, 3},
  {"DamageTaken", &g_pascal_config.damage_taken, 200},
  {"DamageDealt", &g_pascal_config.damage_dealt, 200},
  {"Experience", &g_pascal_config.experience, 200},
  {"Money", &g_pascal_config.money, 200},
  {"LevelCap", &g_pascal_config.level_cap, 1},
  {"BattleItems", &g_pascal_config.battle_items, 4},
  {"PartyDemons", &g_pascal_config.party_demons, 3},
  {"Nuzlocke", &g_pascal_config.nuzlocke, 1},
  {"RandomItems", &g_pascal_config.randomizer, 2},
  {"RandomDemons", &g_pascal_config.random_demons, 1},
  {"Seed", &g_pascal_config.seed, 65535},
  {"SpellFixes", &g_pascal_config.spell_fixes, 1},
  {"BugFixes", &g_pascal_config.bug_fixes, 1},
  {"FastSteps", &g_pascal_config.fast_steps, 1},
  {"MessageSpeed", &g_pascal_config.message_speed, 2},
  {"SortItems", &g_pascal_config.sort_items, 1},
  {"StatPreview", &g_pascal_config.stat_preview, 1},
  {"PadLayout", &g_pascal_config.pad_layout, 1},
  {"TitleAfterSave", &g_pascal_config.title_after_save, 1},
  {"LessFlashing", &g_pascal_config.less_flashing, 1},
  {"ReadableFont", &g_pascal_config.readable_font, 1},
  {"Speech", &g_pascal_config.speech, 1},
  {"Ruleset", &g_pascal_config.preset, kPascalPreset_Custom - 1},
  {"OwnRules", &g_pascal_config.own_rules, 1},
  {"Remaster", &g_pascal_config.remaster, kPascalScreenMode_Count - 1},
  {"SecondScreen", &g_pascal_config.second_screen, 1},
  {"Descriptions", &g_pascal_config.descriptions, 1},
  {"AlignmentHints", &g_pascal_config.alignment_hints, 3},
  {"AreaMap", &g_pascal_config.area_map, 2},
  {"KeyHints", &g_pascal_config.key_hints, 1},
  {"QuickHeal", &g_pascal_config.quick_heal, 1},
  {"Compendium", &g_pascal_config.compendium, 1},
  {"DemonOrder", &g_pascal_config.demon_order, kPascalOrderCount - 1},
  {"EnemyInfo", &g_pascal_config.enemy_info, 2},
  {"DamageForecast", &g_pascal_config.damage_forecast, 2},
  {"FusionResults", &g_pascal_config.fusion_results, 2},
  {"TalkHints", &g_pascal_config.talk_hints, 3},
  {"AutoWalk", &g_pascal_config.auto_walk, 1},
  {"Journal", &g_pascal_config.journal, 1},
};
#define SETTING_COUNT (sizeof(kSettings) / sizeof(kSettings[0]))

int *PascalConfig_Find(const char *key) {
  for (size_t i = 0; i < SETTING_COUNT; i++)
    if (!strcmp(key, kSettings[i].key)) return kSettings[i].value;
  return NULL;
}

int PascalConfig_Set(const char *key, int value) {
  for (size_t i = 0; i < SETTING_COUNT; i++) {
    if (strcmp(key, kSettings[i].key)) continue;
    const int maximum = kSettings[i].maximum;
    *kSettings[i].value = value < 0 ? 0 : value > maximum ? maximum : value;
    return 1;
  }
  return 0;
}

int PascalConfig_Most(const char *key) {
  for (size_t i = 0; i < SETTING_COUNT; i++)
    if (!strcmp(key, kSettings[i].key)) return kSettings[i].maximum;
  return 0;
}

bool PascalConfig_IsNew(void) { return s_new; }

/* Files from before there were presets: some options were one, and what a file leaves out had other defaults. */
typedef struct OldFile { int minimap, full_map; } OldFile;

static const struct { int *value, usual; } kOldDefaults[] = { /* all of the wide layout, and no use in the other */
  {&g_pascal_config.descriptions, 1}, {&g_pascal_config.key_hints, 1}, {&g_pascal_config.quick_heal, 1},
  {&g_pascal_config.journal, 1}, {&g_pascal_config.compendium, 1}, {&g_pascal_config.auto_walk, 1},
  {&g_pascal_config.alignment_hints, 3}, {&g_pascal_config.enemy_info, 1}, {&g_pascal_config.damage_forecast, 1},
  {&g_pascal_config.fusion_results, 2}};
enum { kOldDefaultCount = sizeof(kOldDefaults) / sizeof(*kOldDefaults) };

static void BeginOld(void) {
  for (int i = 0; i < kOldDefaultCount; i++) *kOldDefaults[i].value = kOldDefaults[i].usual;
  g_pascal_config.area_map = kPascalAreaMap_Corner;
}

static void SetOld(OldFile *old, const char *key, int value) {
  if (!strcmp(key, "BattleHelp")) PascalConfig_Set("EnemyInfo", value), PascalConfig_Set("DamageForecast", value);
  else if (!strcmp(key, "FusionHelp")) g_pascal_config.fusion_results = value ? 2 : 0;
  else if (!strcmp(key, "TalkHelp")) g_pascal_config.talk_hints = value ? 3 : 0;
  else if (!strcmp(key, "Minimap")) old->minimap = value;
  else if (!strcmp(key, "FullMap")) old->full_map = value;
}

static void EndOld(const OldFile *old) {
  PascalRuntimeConfig *c = &g_pascal_config;
  c->preset = c->remaster ? kPascalPreset_Experimental : kPascalPreset_Original;
  if (c->remaster) return;
  /* The original picture had maps of its own. What nobody touched stays off, as in the preset. */
  c->area_map = old->minimap ? kPascalAreaMap_Corner : old->full_map ? kPascalAreaMap_Page : kPascalAreaMap_Off;
  for (int i = 0; i < kOldDefaultCount; i++)
    if (*kOldDefaults[i].value == kOldDefaults[i].usual) *kOldDefaults[i].value = 0;
}

/* The next line with a setting. */
static bool NextSetting(FILE *f, char key[64], int *value) {
  char line[128];
  while (fgets(line, sizeof(line), f)) {
    if (!strchr(line, '\n')) {
      int c;
      while ((c = fgetc(f)) != EOF && c != '\n') {}
    }
    if (sscanf(line, " %63[A-Za-z] = %d", key, value) == 2) return true;
  }
  return false;
}

void PascalConfig_Load(void) {
  FILE *f = fopen(PASCAL_CONFIG_FILE, "r");
  s_new = !f;
  if (!f) return;
  char key[64];
  int value, preset = 0;
  bool has_ruleset = false, has_own = false;
  while (NextSetting(f, key, &value)) {
    if (!strcmp(key, "Ruleset")) {
      has_ruleset = true;
      preset = value;
    } else if (!strcmp(key, "OwnRules")) {
      has_own = true;
    }
  }
  const bool old = !has_ruleset && !has_own;
  OldFile before = {0};
  if (old) {
    BeginOld();
  } else {
    const int clamped = preset < 0 ? 0 : preset >= kPascalPreset_Custom ? kPascalPreset_Custom - 1 : preset;
    PascalPreset_Use((PascalPreset)clamped); /* for what the file leaves out */
  }
  rewind(f);
  while (NextSetting(f, key, &value))
    if (!PascalConfig_Set(key, value) && old) SetOld(&before, key, value);
  if (old) EndOld(&before);
  fclose(f);
}

static bool ReplaceConfigFile(const char *temp, const char *path) {
#ifdef _WIN32
  return MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  return rename(temp, path) == 0;
#endif
}

static void ReportSaveFailure(void) {
  if (errno) fprintf(stderr, "[pascal] cannot write %s: %s\n", PASCAL_CONFIG_FILE, strerror(errno));
  else fprintf(stderr, "[pascal] cannot write %s\n", PASCAL_CONFIG_FILE);
}

void PascalConfig_Hold(bool on) {
  if (on == s_held.on) return;
  if (on) s_held.before = g_pascal_config;
  else g_pascal_config = s_held.before;
  s_held.on = on;
}

void PascalConfig_Save(void) {
  if (s_held.on) return;
  errno = 0;
  FILE *f = fopen(PASCAL_CONFIG_TEMP, "w");
  if (!f) {
    ReportSaveFailure();
    return;
  }
  bool ok = fprintf(f, "# Pascal settings (0 = off, 1 = on; rates are percentages). "
                       "docs/FEATURES.md lists them all.\n") >= 0;
  for (size_t i = 0; ok && i < SETTING_COUNT; i++)
    ok = fprintf(f, "%s = %d\n", kSettings[i].key, *kSettings[i].value) >= 0;
  ok = ok && fflush(f) == 0 && !ferror(f);
  if (fclose(f) != 0) ok = false;
  if (!ok || !ReplaceConfigFile(PASCAL_CONFIG_TEMP, PASCAL_CONFIG_FILE)) {
    const int saved_errno = errno;
    remove(PASCAL_CONFIG_TEMP);
    errno = saved_errno;
    ReportSaveFailure();
  }
}
