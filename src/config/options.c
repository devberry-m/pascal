#include "config/options.h"

#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "script/file.h"
#include "ui/script_choice.h"

/* What has to be so for an option to matter. */
typedef enum Need { kNeed_Nothing, kNeed_Wide, kNeed_Original, kNeed_WideAndEnglish, kNeed_WideAndMap } Need;

enum { kMostValues = 5, kFree = -1 /* presets leave it alone */, kPercentStep = 25 };

struct PascalOption {
  PascalGroup group;
  const char *key;                 /* in pascal.ini */
  const char *label;
  int8_t rule[kPascalPreset_Custom];
  Need need;
  const char *values[kMostValues]; /* none for percentages */
  const char *help[kMostValues];   /* one for all, or one for each value */
};

#define ALONE {kFree, kFree, kFree}
#define SWITCH {"Off", "On"}

static const char kScriptKey[] = "Script";

static const PascalOption kOptions[] = {
  {kPascalGroup_Display, "Remaster", "Screen", {0, 1, 1}, kNeed_Nothing, {"Original", "Wide"},
   {"The 4:3 picture and menus of 1992.",
    "A wide layout. The party's HP and MP stay on screen and menus open beside the scene."}},
  {kPascalGroup_Display, "HdSprites", "HD sprites", ALONE, kNeed_Original, SWITCH,
   {"Uses the 4x sprites in your hd/sprites folder. None are included."}},

  {kPascalGroup_Comfort, "MessageSpeed", "Message speed", {0, 1, 1}, kNeed_Nothing, {"Original", "Fast", "Fastest"},
   {"Text types out at its original speed.",
    "Text appears instantly, menus open faster and battle messages move on sooner. Story scenes keep their timing.",
    "As Fast, but battle messages move on as soon as they can. Story scenes keep their timing."}},
  {kPascalGroup_Comfort, "FastSteps", "Faster steps", {0, 0, 1}, kNeed_Nothing, SWITCH,
   {"Walk and turn twice as fast in dungeons."}},
  {kPascalGroup_Comfort, "QuickHeal", "Quick healing", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Press D or click the left stick to heal the party with its own spells. They cost MP as usual."}},
  {kPascalGroup_Comfort, "SortItems", "Sort items", {0, 1, 1}, kNeed_Nothing, SWITCH,
   {"Keeps your items sorted by type."}},
  {kPascalGroup_Comfort, "AreaMap", "Area map", {0, 2, 2}, kNeed_Nothing, {"Off", "Own page", "Page and corner"},
   {"No map.", "Press N for a map of the walls, doors and shops you have seen.",
    "Press N for the map. A small one also stays in the corner while you walk. M hides it."}},
  {kPascalGroup_Comfort, "Hud", "Status strip", {0, 0, 0}, kNeed_Original, SWITCH,
   {"Shows your location, the moon and your money below the picture. The wide screen always shows them."}},
  {kPascalGroup_Comfort, "Compendium", "Demonic Compendium", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"A record of every demon you know: its picture, stats and skills, where it appears and how to fuse it. You cannot "
    "summon from it."}},
  {kPascalGroup_Comfort, "Descriptions", "Descriptions", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Explains the selected item, spell or attack."}},
  {kPascalGroup_Comfort, "StatPreview", "Equipment preview", {0, 0, 0}, kNeed_Original, SWITCH,
   {"Shows how an item would change your stats. The wide screen always shows this."}},
  {kPascalGroup_Comfort, "TitleAfterSave", "After saving", {0, 1, 1}, kNeed_Nothing, {"Original", "Title screen"},
   {"If you save and choose not to continue, the game asks you to turn off the power and stops there.",
    "If you save and choose not to continue, the game returns to the title screen."}},
  {kPascalGroup_Comfort, "KeyHints", "Key hints", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Lists the extra keys at the bottom of the screen."}},
  {kPascalGroup_Comfort, "PadLayout", "Controller", ALONE, kNeed_Nothing, {"A confirms", "Super Famicom"},
   {"A or Cross confirms. B or Circle cancels.",
    "Buttons sit where they do on a Super Famicom controller: B or Circle confirms, A or Cross cancels."}},

  {kPascalGroup_Intel, "EnemyInfo", "Enemy info", {0, 1, 1}, kNeed_Wide, {"Off", "Known", "All"},
   {"Shows only the enemy's name.",
    "Shows how an enemy takes each attack you have used on it and a ? for the rest. Demons that have been in your "
    "party are fully known. For others, level and HP need the Devil Analyzer.",
    "Shows the level, HP, weaknesses and resistances of every enemy, bosses included."}},
  {kPascalGroup_Intel, "DamageForecast", "Damage forecast", {0, 0, 0}, kNeed_Wide, {"Off", "Known", "All"},
   {"No forecast before you attack.",
    "Shows the expected damage, hit chance and number of kills for attacks you have already used on that demon.",
    "Shows the expected damage, hit chance and number of kills against every enemy."}},
  {kPascalGroup_Intel, "FusionResults", "Fusion results", {0, 1, 1}, kNeed_WideAndEnglish,
   {"Off", "On", "Full details"},
   {"The original list. You see the result after you choose.",
    "Shows the result beside each choice. Its resistances stay hidden until you know that demon.",
    "Shows the result beside each choice, resistances included."}},
  {kPascalGroup_Intel, "TalkHints", "Talk", {0, 0, 0}, kNeed_Wide, {"Off", "Can it join", "Known", "All"},
   {"No hints.",
    "Shows whether the demon can join you and what stands in the way.",
    "Shows whether the demon can join you. If you know that demon, also how it will take each answer and the chance "
    "that it joins.",
    "Shows whether the demon can join you, how it will take each answer and the chance that it joins."}},
  {kPascalGroup_Intel, "AlignmentHints", "Alignment", {0, 0, 2}, kNeed_Wide,
   {"Off", "Gauge", "Which answers", "By how much"},
   {"No hints about Law and Chaos.", "Shows a gauge from Law to Chaos and tells you when it moves.",
    "Shows the gauge and marks the answers that lead to Law or to Chaos.",
    "Shows the gauge and how far each answer will move it."}},
  {kPascalGroup_Intel, "Journal", "Quests", {0, 0, 1}, kNeed_Wide, SWITCH,
   {"Shows what to do next and where to go, on a page of its own and on the maps."}},
  {kPascalGroup_Intel, "AutoWalk", "Auto-walk", {0, 0, 1}, kNeed_WideAndMap, SWITCH,
   {"Select a place you have seen on the map and the party walks there."}},

  {kPascalGroup_Challenge, "EncounterRate", "Encounter rate", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How often random battles start. 100% is the original rate, 0% turns them off. Story battles always happen."}},
  {kPascalGroup_Challenge, "MagnetiteUse", "Magnetite use", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much Magnetite your demons use as you walk. 100% is the original amount."}},
  {kPascalGroup_Challenge, "SpellFixes", "Broken spells", {0, 1, 1}, kNeed_Nothing, {"Original", "Fixed"},
   {"Keeps the bugs of 1992. Sukukaja, Sukunda and Fog Breath do nothing. Sabbatmaon cannot be cast. Tarunda and "
    "Rakunda do not cancel Tarukaja and Rakukaja.",
    "Sukukaja, Sukunda and Fog Breath change accuracy and evasion. Tarunda and Rakunda cancel Tarukaja and Rakukaja. "
    "Sabbatmaon summons demons from your COMP until no more can come out."}},

  {kPascalGroup_Accessibility, "LessFlashing", "Less flashing", ALONE, kNeed_Nothing, SWITCH,
   {"Softens flashes that fill the screen."}},
  {kPascalGroup_Accessibility, "ReadableFont", "Readable font", ALONE, kNeed_Nothing, SWITCH,
   {"Larger letters that are easy to tell apart."}},
  {kPascalGroup_Accessibility, "Speech", "Speech", ALONE, kNeed_Nothing, SWITCH, {"Reads menus and messages aloud."}},
  {kPascalGroup_Accessibility, "HighContrast", "High contrast", ALONE, kNeed_Nothing, SWITCH,
   {"White text on solid black panels."}},

  {kPascalGroup_Language, kScriptKey, "Language", ALONE, kNeed_Nothing, {NULL}, {NULL}},
};
enum { kOptionCount = sizeof(kOptions) / sizeof(*kOptions) };

const char *PascalOptions_GroupName(PascalGroup group) {
  static const char *const kNames[kPascalGroupCount] = {"Display", "Comfort", "Intel", "Challenge", "Accessibility",
                                                        "Language"};
  return kNames[group];
}

const PascalOption *PascalOptions_At(PascalGroup group, int row) {
  for (int i = 0; i < kOptionCount; i++)
    if (kOptions[i].group == group && row-- == 0) return &kOptions[i];
  return NULL;
}

int PascalOptions_Count(PascalGroup group) {
  int count = 0;
  while (PascalOptions_At(group, count)) count++;
  return count;
}

/* ---- One option ---- */

static bool IsScript(const PascalOption *o) { return o->key == kScriptKey; }
static bool IsPercent(const PascalOption *o) { return !o->values[0] && !IsScript(o); }

static int Stored(const PascalOption *o) {
  const int *value = PascalConfig_Find(o->key);
  return value ? *value : 0;
}

static int Now(const PascalOption *o) { return IsScript(o) ? PascalScriptChoice_Get() : Stored(o); }

/* The value after one step, held to what there is. */
static int After(const PascalOption *o, int by, bool around) {
  const char *names[kPascalMaxChoices];
  const int now = Now(o);
  if (IsPercent(o)) {
    const int limit = PascalConfig_Most(o->key);
    const int next = by > 0 ? (now / kPercentStep + 1) * kPercentStep
        : (now + kPercentStep - 1) / kPercentStep * kPercentStep - kPercentStep;
    return next > limit ? around ? 0 : limit : next < 0 ? around ? limit : 0 : next;
  }
  int count = 0;
  if (IsScript(o)) count = PascalScriptChoice_List(names);
  else while (count < kMostValues && o->values[count]) count++;
  if (around) return (now + by + count) % count;
  return now + by < 0 || now + by >= count ? now : now + by;
}

const char *PascalOption_Label(const PascalOption *o) { return o->label; }

const char *PascalOption_Value(const PascalOption *o) {
  static char percent[16];
  if (IsScript(o)) {
    const char *names[kPascalMaxChoices];
    PascalScriptChoice_List(names);
    return names[Now(o)];
  }
  if (!IsPercent(o)) return o->values[Now(o)];
  snprintf(percent, sizeof(percent), "%d%%", Now(o));
  return percent;
}

const char *PascalOption_Help(const PascalOption *o) {
  if (IsScript(o))
    return PascalPlayerFile_Refused() ? PascalPlayerFile_Refused()
           : "Japanese or one of the English scripts. T switches between Japanese and English. More translations "
             "appear here once you have added their files.";
  /* An option that is blocked still says what it would do. */
  const int now = Now(o), shown = PascalOption_Blocked(o) && !now ? 1 : now;
  return o->help[1] ? o->help[shown] : o->help[0];
}

const char *PascalOption_Blocked(const PascalOption *o) {
  static const char kWide[] = "Wide screen only";
  switch (o->need) {
    case kNeed_Wide: return g_pascal_config.remaster ? NULL : kWide;
    case kNeed_Original: return g_pascal_config.remaster ? "Original screen only" : NULL;
    case kNeed_WideAndEnglish: return !g_pascal_config.remaster ? kWide
        : g_pascal_config.english ? NULL : "Needs English text";
    case kNeed_WideAndMap: return !g_pascal_config.remaster ? kWide
        : g_pascal_config.area_map ? NULL : "Needs the area map";
    default: return NULL;
  }
}

bool PascalOption_CanStep(const PascalOption *o, int by) {
  return !PascalOption_Blocked(o) && After(o, by, false) != Now(o);
}

bool PascalOption_Step(const PascalOption *o, int by, bool around) {
  if (PascalOption_Blocked(o)) return false;
  const int now = Now(o), next = After(o, by, around);
  if (next == now) return false;
  if (IsScript(o)) PascalScriptChoice_Set(next);
  else PascalConfig_Set(o->key, next);
  return true;
}

bool PascalOption_IsOff(const PascalOption *o) { return !IsScript(o) && !IsPercent(o) && !Now(o); }

bool PascalOption_Changed(const PascalOption *o) {
  const int rule = o->rule[PascalPreset_Base()];
  return rule != kFree && Stored(o) != rule;
}

/* ---- Presets ---- */

const char *PascalPreset_Name(PascalPreset preset) {
  static const char *const kNames[kPascalPresetCount] = {"Original", "Enhanced", "Experimental", "Custom"};
  return kNames[preset];
}

const char *PascalPreset_About(PascalPreset preset) {
  static const char *const kAbout[kPascalPresetCount] = {
    "The game as it was in 1992.", "In line with modern SMT titles.", "Enhanced, plus new ideas to try out.",
    "Choose your own preset."};
  return kAbout[preset];
}

const char *PascalPreset_Point(PascalPreset preset, int line, bool chosen) {
  enum { kMost = 6 };
  static const char *const kPoints[kPascalPresetCount][kMost + 1] = {
    {"Original picture and menus", "Every extra is off"},
    {"Wide screen", "Faster messages", "Maps that fill in as you go", "Demonic Compendium",
     "Weaknesses you discover", "Broken spells fixed"},
    {"Everything in Enhanced", "Quests and Auto-walk", "Faster steps", "Answers marked Law or Chaos"},
    {"Opens the settings first", "Starts from Enhanced", "Toggle individual settings"}};
  if (chosen && preset == kPascalPreset_Custom && line == 1) {
    static char from[48];
    if (PascalPreset_Changes()) return "Starts from what you have now";
    snprintf(from, sizeof(from), "Starts from %s", PascalPreset_Name(PascalPreset_Base()));
    return from;
  }
  return line < kMost ? kPoints[preset][line] : NULL;
}

void PascalPreset_Use(PascalPreset preset) {
  g_pascal_config.own_rules = preset == kPascalPreset_Custom;
  if (preset == kPascalPreset_Custom) return;
  g_pascal_config.preset = preset;
  for (int i = 0; i < kOptionCount; i++)
    if (kOptions[i].rule[preset] != kFree) PascalConfig_Set(kOptions[i].key, kOptions[i].rule[preset]);
}

PascalPreset PascalPreset_Base(void) { return (PascalPreset)g_pascal_config.preset; }

int PascalPreset_Changes(void) {
  int count = 0;
  for (int i = 0; i < kOptionCount; i++) count += PascalOption_Changed(&kOptions[i]);
  return count;
}

PascalPreset PascalPreset_Now(void) {
  return g_pascal_config.own_rules || PascalPreset_Changes() ? kPascalPreset_Custom : PascalPreset_Base();
}
