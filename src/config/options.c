#include "config/options.h"

#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/difficulty.h"
#include "patches/demon_memory.h"
#include "patches/run.h"
#include "script/file.h"
#include "ui/achievements.h"
#include "ui/controls.h"
#include "ui/script.h"
#include "ui/script_choice.h"
#include "ui/sign_in.h"

/* What has to be so for an option to matter. */
typedef enum Need { kNeed_Nothing, kNeed_Wide, kNeed_Original, kNeed_WideAndMap } Need;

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

static const char kScriptKey[] = "Script", kNuzlockeKey[] = "Nuzlocke", kDifficultyKey[] = "Difficulty", kPressKey[] = "PressTurn",
                  kCapKey[] = "LevelCap", kItemsKey[] = "RandomItems", kDemonsKey[] = "RandomDemons",
                  kLayoutKey[] = "PadLayout", kResetKey[] = "ResetControls",
                  kAccountKey[] = "Account", kFairKey[] = "OriginalRules";

static const PascalOption kOptions[] = {
  {kPascalGroup_Display, "Remaster", "Screen layout", {0, 1, 1}, kNeed_Nothing,
   {"Original 4:3", "Widescreen", "Classic frame", "Classic scene"},
   {"The 4:3 picture and menus from 1992.",
    "A new layout for wide windows. Your party's HP and MP stay on screen, and menus open beside the scene.",
    "The 1992 look on a wide window, with the scene in the middle, status and commands beside it, and the party below. "
    "Nothing is stretched.",
    "The scene fills the window, with the 1992 menus and text over it. Nothing is stretched."}},
  {kPascalGroup_Display, "SecondScreen", "Second screen", ALONE, kNeed_Wide, SWITCH,
   {"Shows the map, enemy info and menus on a second screen, so nothing covers the scene. On a computer, this opens a "
    "second window. You can click or tap it."}},
  {kPascalGroup_Display, "HdSprites", "HD sprites", ALONE, kNeed_Original, SWITCH,
   {"Uses the 4x sprites in your hd/sprites folder. Pascal does not include any."}},

  {kPascalGroup_Comfort, "MessageSpeed", "Message speed", {0, 1, 1}, kNeed_Nothing, {"Original", "Fast", "Fastest"},
   {"Text appears at its original speed.",
    "Text appears instantly, menus open faster and battle messages advance sooner. Story scenes keep their timing.",
    "Like Fast, but battle messages advance as soon as possible, and there are no pauses after \"...\" in the story."}},
  {kPascalGroup_Comfort, "FastSteps", "Faster walking", {0, 0, 1}, kNeed_Nothing, SWITCH,
   {"Walk and turn twice as fast in dungeons."}},
  {kPascalGroup_Comfort, "QuickHeal", "Quick healing", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Press {Heal} to heal the party with its own spells. They cost MP as usual."}},
  {kPascalGroup_Comfort, "SortItems", "Auto-sort items", {0, 1, 1}, kNeed_Nothing, SWITCH,
   {"Keeps your items sorted by type."}},
  {kPascalGroup_Comfort, "AreaMap", "Area map", {0, 2, 2}, kNeed_Nothing, {"Off", "Full map", "Full map and minimap"},
   {"No map.", "Press {Map} for a map of the walls, doors and shops you have discovered.",
    "Press {Map} for the full map. A minimap also stays in the corner while you explore. Press {Minimap} to hide it."}},
  {kPascalGroup_Comfort, "Hud", "Status bar", {0, 0, 0}, kNeed_Original, SWITCH,
   {"Shows your location, the moon phase and your money below the picture. Widescreen always shows them."}},
  {kPascalGroup_Comfort, "Compendium", "Demonic Compendium", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"A record of every demon you know: its picture, stats and skills, where it appears and how to fuse it. You cannot "
    "summon from it."}},
  {kPascalGroup_Comfort, "Descriptions", "Descriptions", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Explains the selected item, spell or attack."}},
  {kPascalGroup_Comfort, "StatPreview", "Equipment preview", {0, 0, 0}, kNeed_Original, SWITCH,
   {"Shows how an item would change your stats. Widescreen always shows this."}},
  {kPascalGroup_Comfort, "TitleAfterSave", "After saving", {0, 1, 1}, kNeed_Nothing, {"Original", "Title screen"},
   {"If you save and choose not to continue, the game tells you to turn off the power and stops there.",
    "If you save and choose not to continue, you return to the title screen."}},
  {kPascalGroup_Comfort, "KeyHints", "Key hints", {0, 1, 1}, kNeed_Wide, SWITCH,
   {"Shows the extra keys at the bottom of the screen."}},
  {kPascalGroup_Comfort, "MenuSounds", "Menu sounds", ALONE, kNeed_Nothing, SWITCH,
   {"Plays the game's own menu sounds in the settings, the database and the map."}},

  {kPascalGroup_Intel, "EnemyInfo", "Enemy info", {0, 0, 1}, kNeed_Wide, {"Off", "Known", "All"},
   {"Shows only the enemy's name.",
    "Shows how an enemy reacts to attacks you have already used on it, and a ? for the rest. Demons that have been in "
    "your party are fully known. For others, level and HP need the Devil Analyzer.",
    "Shows the level, HP, weaknesses and resistances of every enemy, including bosses."}},
  {kPascalGroup_Intel, "DamageForecast", "Damage forecast", {0, 0, 0}, kNeed_Wide, {"Off", "Known", "All"},
   {"Shows no forecast for your attacks.",
    "Shows the expected damage, hit chance and kills for attacks you have already used on that demon.",
    "Shows the expected damage, hit chance and kills against every enemy."}},
  {kPascalGroup_Intel, "FusionResults", "Fusion results", {0, 1, 1}, kNeed_Wide,
   {"Off", "On", "Full details"},
   {"The original list. You see the result after choosing.",
    "Shows the result beside each choice. Its resistances stay hidden until you know that demon.",
    "Shows the result beside each choice, including its resistances."}},
  {kPascalGroup_Intel, "TalkHints", "Negotiation hints", {0, 0, 0}, kNeed_Wide,
   {"Off", "Can join", "Known demons", "All demons"},
   {"No hints when you talk to demons.",
    "Shows whether a demon can join you, and why not if it cannot.",
    "Shows whether a demon can join you. For demons you know, also shows how they react to each answer and their chance "
    "to join.",
    "Shows whether a demon can join you, how it reacts to each answer and its chance to join."}},
  {kPascalGroup_Intel, "AlignmentHints", "Alignment hints", {0, 0, 2}, kNeed_Wide,
   {"Off", "Gauge", "Gauge and answers", "Exact amounts"},
   {"No hints about Law and Chaos.", "Shows a gauge from Law to Chaos and tells you when it moves.",
    "Shows the gauge and marks the answers that lead toward Law or Chaos.",
    "Shows the gauge and exactly how far each answer will move it."}},
  {kPascalGroup_Intel, "Journal", "Quest log", {0, 0, 1}, kNeed_Wide, SWITCH,
   {"Shows what to do next and where to go, on its own page and on the maps."}},
  {kPascalGroup_Intel, "AutoWalk", "Auto-walk", {0, 0, 1}, kNeed_WideAndMap, SWITCH,
   {"Select a discovered place on the map, and the party walks there."}},

  {kPascalGroup_Challenge, kDifficultyKey, "Difficulty", ALONE, kNeed_Nothing, {"Easy", "Normal", "Hard", "Merciless"},
   {"Enemies deal about a third less damage and take more.",
    "Enemies have their original strength.",
    "Enemies deal more damage and take less, especially later in the story. Some choose their attacks and targets "
    "carefully, and bosses always do. Bosses can no longer be disabled forever. Rewards stay the same.",
    "Like Hard, but with stronger enemies. Every boss also has a new attack, and acts twice per round when badly hurt. "
    "Rewards stay the same."}},
  {kPascalGroup_Challenge, kPressKey, "Press Turn", ALONE, kNeed_Wide, SWITCH,
   {"Hitting a weakness earns another turn, and a miss costs one. You give each command as its turn comes. "
    "Starts with the next battle. An early version."}},
  {kPascalGroup_Challenge, kNuzlockeKey, "Nuzlocke run", ALONE, kNeed_Nothing, SWITCH,
   {"Your next new game will be a standard one. Turn this on first to play it by Nuzlocke rules.",
    "Only one demon can join you in each area, and demons that fall are gone for good. You cannot rewind or load save "
    "states. You can switch to a standard game at any time, but not back. If you lose a "
    "battle, you continue from your last save."}},
  {kPascalGroup_Challenge, kItemsKey, "Random items", ALONE, kNeed_Nothing,
   {"Off", "Chests and drops", "Chests, drops and shops"},
   {"All items are where they were in 1992.",
    "Chests and demons hold different items in every playthrough. Key items and story items stay in place. You can "
    "change this at any time.",
    "Like Chests and drops, but shops also swap their goods. Everything that was for sale still is, somewhere."}},
  {kPascalGroup_Challenge, kDemonsKey, "Random demons", ALONE, kNeed_Nothing, SWITCH,
   {"Demons in random battles swap places with others of a similar level, differently in every playthrough. You can "
    "still meet all of them somewhere. You can change this at any time."}},
  {kPascalGroup_Challenge, kCapKey, "Level cap", ALONE, kNeed_Nothing, SWITCH,
   {"Characters at the level cap get no experience from battles. The cap is a little above the next bosses and rises "
    "with the story."}},
  {kPascalGroup_Challenge, "BattleItems", "Battle item limit", ALONE, kNeed_Nothing,
   {"No limit", "5 items", "3 items", "1 item", "No items"},
   {"How many items your party can use in one battle. There is no limit outside of battle."}},
  {kPascalGroup_Challenge, "PartyDemons", "Summon limit", ALONE, kNeed_Nothing,
   {"Original", "2 demons", "1 demon", "No demons"},
   {"You can have three demons with you, and later four.",
    "You can have two demons with you. Any extra ones stay until you return them.",
    "You can have one demon with you. Any extra ones stay until you return them.",
    "You cannot summon demons. Those already with you stay until you return them."}},

  {kPascalGroup_Rules, "DamageTaken", "Damage taken", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much damage your party takes, in addition to Difficulty. At 0%, hits deal at most 1 damage."}},
  {kPascalGroup_Rules, "DamageDealt", "Damage dealt", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much damage your party deals, in addition to Difficulty. This includes bosses."}},
  {kPascalGroup_Rules, "Experience", "Experience", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much experience battles give. 100% is the original amount."}},
  {kPascalGroup_Rules, "Money", "Money", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much money battles give. 100% is the original amount."}},
  {kPascalGroup_Rules, "EncounterRate", "Encounter rate", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How often random battles start. 100% is the original rate, and 0% turns them off. Story battles always happen."}},
  {kPascalGroup_Rules, "MagnetiteUse", "Magnetite use", {100, 100, 100}, kNeed_Nothing, {NULL},
   {"How much Magnetite your demons use as you walk. 100% is the original amount."}},
  {kPascalGroup_Rules, "SpellFixes", "Spell fixes", {0, 1, 1}, kNeed_Nothing, SWITCH,
   {"Keeps the spell bugs from 1992. Sukukaja, Sukunda and Fog Breath do nothing, and Sabbatmaon cannot be cast. "
    "Tarunda and Rakunda do not cancel Tarukaja and Rakukaja.",
    "Sukukaja, Sukunda and Fog Breath change accuracy and evasion. Tarunda and Rakunda cancel Tarukaja and Rakukaja. "
    "Sabbatmaon summons demons from your COMP until there is no more room."}},
  {kPascalGroup_Rules, "BugFixes", "Bug fixes", {0, 1, 1}, kNeed_Nothing, SWITCH,
   {"Keeps the original rules, including the bugs from 1992.",
    "Fixes turn order, wards, revivals, shops, money, alignment and fusion. If your bag is full, story items wait until "
    "you have room."}},

  {kPascalGroup_Achievements, kAccountKey, "RetroAchievements", ALONE, kNeed_Nothing, {NULL},
   {"Sign in with your account to earn the achievements of retroachievements.org for the 1992 game, in casual mode. "
    "Pascal sends your password there once and does not keep it.",
    "The achievements of retroachievements.org for the 1992 game, in casual mode. Select this to sign out."}},
  {kPascalGroup_Achievements, kFairKey, "Original rules", ALONE, kNeed_Nothing, {NULL},
   {"RetroAchievements only count while everything in Challenge and Rules is as it was in 1992. Screen, comfort, "
    "translation and controls are up to you.",
    "RetroAchievements only count while everything in Challenge and Rules is as it was in 1992. Select this to change "
    "back: "}},
#if defined(PASCAL_DISCORD_APPLICATION) && !defined(__ANDROID__)
  {kPascalGroup_Achievements, "DiscordStatus", "Discord status", ALONE, kNeed_Nothing, SWITCH,
   {"Shows your friends on Discord where you are, your level and the moon. Needs the Discord app on this computer."}},
#endif

  {kPascalGroup_Controls, kLayoutKey, "Controller layout", ALONE, kNeed_Nothing, {"A confirms", "Super Famicom"},
   {"A or Cross confirms. B or Circle cancels.",
    "Buttons are placed as on a Super Famicom controller: B or Circle confirms, A or Cross cancels."}},
  {kPascalGroup_Controls, kResetKey, "Reset to defaults", ALONE, kNeed_Nothing, {NULL},
   {"Restores the default key and button for everything below, and the controller layout. Presets do not change these."}},

  {kPascalGroup_Accessibility, "LessFlashing", "Less flashing", ALONE, kNeed_Nothing, SWITCH,
   {"Softens full-screen flashes."}},
  {kPascalGroup_Accessibility, "ReadableFont", "Readable font", ALONE, kNeed_Nothing, SWITCH,
   {"Uses larger letters that are easier to tell apart."}},
  {kPascalGroup_Accessibility, "Speech", "Speech", ALONE, kNeed_Nothing, SWITCH, {"Reads menus and messages aloud."}},
  {kPascalGroup_Accessibility, "HighContrast", "High contrast", ALONE, kNeed_Nothing, SWITCH,
   {"Shows white text on solid black panels."}},

  {kPascalGroup_Language, kScriptKey, "Language", ALONE, kNeed_Nothing, {NULL}, {NULL}},
};
enum { kOptionCount = sizeof(kOptions) / sizeof(*kOptions) };

const char *PascalOptions_GroupName(PascalGroup group) {
  static const char *const kNames[kPascalGroupCount] = {"Display", "Comfort", "Intel", "Challenge", "Rules",
                                                        "Achievements", "Controls", "Accessibility", "Language"};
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
/* Not settings, but something to do. */
static bool IsReset(const PascalOption *o) { return o->key == kResetKey; }
static bool IsAccount(const PascalOption *o) { return o->key == kAccountKey; }
static bool IsFair(const PascalOption *o) { return o->key == kFairKey; }
static bool IsDeed(const PascalOption *o) { return IsReset(o) || IsAccount(o) || IsFair(o); }
static bool IsPercent(const PascalOption *o) { return !o->values[0] && !IsScript(o) && !IsDeed(o); }

static int Stored(const PascalOption *o) {
  const int *value = PascalConfig_Find(o->key);
  return value ? *value : 0;
}

/* In a game this one is about the run, at the title about the next one. */
static bool IsRun(const PascalOption *o) { return o->key == kNuzlockeKey && PascalRun_IsOn(); }

static int Now(const PascalOption *o) {
  return IsScript(o) ? PascalScriptChoice_Get() : IsRun(o) ? PascalRun_IsNuzlocke() : Stored(o);
}

/* What a rule was in 1992. */
static int Original(const PascalOption *o) {
  const int rule = o->rule[kPascalPreset_Original];
  return rule != kFree ? rule : o->key == kDifficultyKey ? kPascalDifficulty_Normal : 0;
}

static bool IsOtherRule(const PascalOption *o) {
  /* A battle that began with Press Turn keeps it, even when the setting is off again. */
  if (o->key == kPressKey && PascalPress_Active()) return true;
  return (o->group == kPascalGroup_Challenge || o->group == kPascalGroup_Rules) && Now(o) != Original(o);
}

int PascalOptions_OtherRules(char *names, size_t size) {
  int count = 0;
  size_t used = 0;
  names[0] = 0;
  for (int i = 0; i < kOptionCount; i++) {
    if (!IsOtherRule(&kOptions[i])) continue;
    if (used < size) used += (size_t)snprintf(names + used, size - used, "%s%s", count ? ", " : "", kOptions[i].label);
    count++;
  }
  return count;
}

bool PascalOptions_Easier(void) {
  const PascalRuntimeConfig *c = &g_pascal_config;
  return c->difficulty < kPascalDifficulty_Normal || c->damage_taken < 100 || c->damage_dealt > 100 ||
         c->experience > 100 || c->money > 100 || c->encounter_rate < 100 || c->magnetite_use < 100;
}

static void RestoreRules(void) {
  for (int i = 0; i < kOptionCount; i++)
    if (IsOtherRule(&kOptions[i])) PascalConfig_Set(kOptions[i].key, Original(&kOptions[i]));
}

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
  static char percent[24];
  if (IsAccount(o)) return PascalAchievements_Account();
  if (IsFair(o)) {
    char names[8];
    const int others = PascalOptions_OtherRules(names, sizeof(names));
    if (!others) return "In force";
    snprintf(percent, sizeof(percent), "%d changed", others);
    return percent;
  }
  if (IsReset(o)) {
    if (!PascalControls_Changes()) return "Nothing changed";
    snprintf(percent, sizeof(percent), "%d changed", PascalControls_Changes());
    return percent;
  }
  if (IsScript(o)) {
    const char *names[kPascalMaxChoices];
    PascalScriptChoice_List(names);
    return names[Now(o)];
  }
  if (!IsPercent(o)) return o->values[Now(o)];
  snprintf(percent, sizeof(percent), "%d%%", Now(o));
  return percent;
}

const char *PascalOptions_Losses(void) {
  enum { kNames = 12 };
  static char text[512];
  uint8_t demons[kNames];
  const int lost = PascalRun_IsNuzlocke() ? PascalRun_Lost() : 0, named = PascalRun_LostDemons(demons, kNames);
  if (!lost) return NULL;
  int used = snprintf(text, sizeof(text), "Demons lost in this run: %d. %s", lost, lost > named ? "Most recent: " : "");
  for (int i = 0; i < named && used < (int)sizeof(text); i++) {
    const char *name = g_pascal_config.english ? NULL : PascalScript_OriginalNameOf(kPascalThing_Demon, demons[i]);
    if (!name) name = PascalScript_NameOf(kPascalThing_Demon, demons[i]);
    used += snprintf(text + used, sizeof(text) - (size_t)used, "%s%s", i ? ", " : "", name ? name : "?");
  }
  if (used < (int)sizeof(text)) snprintf(text + used, sizeof(text) - (size_t)used, ".");
  return text;
}

static const char *HelpOf(const PascalOption *o) {
  if (IsScript(o))
    return PascalPlayerFile_Refused() ? PascalPlayerFile_Refused()
           : "Play in Japanese or with an English translation. Press {Language} to switch between the two. More translations "
             "appear here once you add their files.";
  if (IsRun(o) && PascalRun_IsNuzlocke() && PascalRun_Lost()) {
    static char text[400];
    snprintf(text, sizeof(text), "%s Demons lost: %d.", o->help[1], PascalRun_Lost());
    return text;
  }
  if (o->key == kCapKey && Now(o) && PascalRun_IsOn()) {
    static char text[160];
    snprintf(text, sizeof(text), "%s Current cap: %d", o->help[0], PascalDifficulty_LevelCap());
    return text;
  }
  if (IsAccount(o)) return o->help[PascalAchievements_IsSignedIn()];
  if (IsFair(o)) {
    static char text[512];
    char names[256];
    if (!PascalOptions_OtherRules(names, sizeof(names))) return o->help[0];
    snprintf(text, sizeof(text), "%s%s.", o->help[1], names);
    return text;
  }
  /* An option that is blocked still says what it would do. */
  const int now = Now(o), shown = PascalOption_Blocked(o) && !now ? 1 : now;
  const char *help = o->help[1] ? o->help[shown] : o->help[0];
  if ((o->key == kItemsKey || o->key == kDemonsKey) && now && PascalRun_IsOn() && PascalRun_Number()) {
    static char text[320];
    snprintf(text, sizeof(text), "%s Seed: %d", help, PascalRun_Number());
    return text;
  }
  return help;
}

const char *PascalOption_Help(const PascalOption *o) { return PascalControls_Fill(HelpOf(o)); }

const char *PascalOption_Blocked(const PascalOption *o) {
  static const char kWide[] = "Widescreen only";
  if (IsRun(o) && !PascalRun_IsNuzlocke()) {
    if (PascalRun_WasNuzlocke()) return "This run has ended";
    if (!PascalRun_AtStart()) return "New games only";
  }
  if (IsFair(o) && PascalRun_IsNuzlocke()) return "Nuzlocke run";
  switch (o->need) {
    case kNeed_Wide: return PascalConfig_IsWide() ? NULL : kWide;
    case kNeed_Original: return PascalConfig_IsWide() ? "Not for Widescreen" : NULL;
    case kNeed_WideAndMap: return !PascalConfig_IsWide() ? kWide
        : g_pascal_config.area_map ? NULL : "Needs Area map";
    default: return NULL;
  }
}

bool PascalOption_CanStep(const PascalOption *o, int by) {
  return !IsDeed(o) && !PascalOption_Blocked(o) && After(o, by, false) != Now(o);
}

bool PascalOption_Step(const PascalOption *o, int by, bool around) {
  if (PascalOption_Blocked(o)) return false;
  if (IsDeed(o)) {
    char names[8];
    if (!around || (IsFair(o) && !PascalOptions_OtherRules(names, sizeof(names)))) return false;
    if (IsReset(o)) PascalControls_Reset();
    else if (IsFair(o)) RestoreRules();
    else if (PascalAchievements_IsSignedIn()) PascalAchievements_SignOut();
    else PascalSignIn_Ask();
    return true;
  }
  const int now = Now(o), next = After(o, by, around);
  if (next == now) return false;
  if (IsScript(o)) PascalScriptChoice_Set(next);
  else PascalConfig_Set(o->key, next);
  if (o->key == kLayoutKey) PascalControls_LayoutChanged();
  if (IsRun(o) && next) PascalRun_BeginNuzlocke();
  else if (IsRun(o)) PascalRun_EndNuzlocke();
  return true;
}

const char *PascalOption_Question(const PascalOption *o) {
  if (IsReset(o)) return PascalControls_Changes() ? "Restore the default keys, buttons and controller layout?" : NULL;
  if (IsAccount(o)) return PascalAchievements_IsSignedIn() ? "Sign out of RetroAchievements on this device?" : NULL;
  if (IsFair(o)) {
    static char text[320];
    char names[256];
    if (!PascalOptions_OtherRules(names, sizeof(names))) return NULL;
    snprintf(text, sizeof(text), "Set these back to the original rules? %s.", names);
    return text;
  }
  return IsRun(o) && PascalRun_IsNuzlocke()
      ? "Turn this Nuzlocke run into a standard game? This also changes its saves, and you cannot undo it." : NULL;
}

bool PascalOption_IsOff(const PascalOption *o) {
  if (IsReset(o)) return !PascalControls_Changes();
  if (IsAccount(o)) return !PascalAchievements_IsSignedIn();
  if (IsFair(o)) {
    char names[8];
    return PascalOptions_OtherRules(names, sizeof(names)) != 0;
  }
  if (o->key == kDifficultyKey) return Now(o) == kPascalDifficulty_Normal;
  return !IsScript(o) && !IsPercent(o) && !Now(o);
}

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
    "The game as it was in 1992.", "Quality of life and UI tweaks.", "Enhanced, plus new ideas to try out.",
    "Choose your own settings."};
  return kAbout[preset];
}

const char *PascalPreset_Point(PascalPreset preset, int line, bool chosen) {
  enum { kMost = 6 };
  static const char *const kPoints[kPascalPresetCount][kMost + 1] = {
    {"Original picture and menus", "All extras off"},
    {"Widescreen layout", "Faster messages", "Maps that fill in as you go", "Demonic Compendium",
     "Bug and spell fixes"},
    {"Everything in Enhanced", "Weaknesses you discover", "Quest log and Auto-walk", "Faster walking",
     "Law and Chaos hints"},
    {"Opens the settings first", "Starts from Enhanced", "Change any setting"}};
  if (chosen && preset == kPascalPreset_Custom && line == 1) {
    static char from[48];
    if (PascalPreset_Changes()) return "Starts from your current settings";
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
