#pragma once
#include <stdbool.h>

/* Player settings for this port's additions, kept in pascal.ini beside the
 * executable. The defaults are the stock game. options.h has the presets and the texts of the menu. */
enum { kPascalAreaMap_Off, kPascalAreaMap_Page, kPascalAreaMap_Corner }; /* the last also has the page */

/* What the player is told about. */
enum { kPascalOrder_Race, kPascalOrder_Name, kPascalOrder_Level, kPascalOrderCount };
enum { kPascalTell_Nothing, kPascalTell_Known, kPascalTell_All };
enum { kPascalTalkHints_Off, kPascalTalkHints_CanJoin, kPascalTalkHints_Known, kPascalTalkHints_All };

typedef struct PascalRuntimeConfig {
  int hud;            /* status strip: place, facing, moon, money, alignment */
  int high_contrast;  /* solid black panels with white text */
  int hd_sprites;     /* 4x pictures from hd/sprites/ replace matching sprites */
  int english;        /* English in place of the Japanese */
  int script;         /* whose: see PascalScript_ForSetting */
  int encounter_rate; /* percent of the stock chance, 0 to 200 */
  int magnetite_use;  /* percent of the stock cost of walking with demons */
  int difficulty;     /* kPascalDifficulty_*, see game/difficulty.h */
  int damage_taken, damage_dealt; /* percent of what the difficulty makes of it, 0 to 200 */
  int experience;     /* percent of what a fight gives, 0 to 200 */
  int money;          /* the same */
  int level_cap;
  int press_turn;     /* Press Turn battles, from the next battle on, see patches/demon_memory.h */
  int battle_items, party_demons; /* see patches/limits.c */
  int nuzlocke;       /* for the next new game; what holds in a game is in patches/run.h */
  int randomizer;     /* kPascalRandomizer_*, see patches/randomizer.h */
  int random_demons;
  int seed;           /* what a playthrough gets when it first needs one, or 0 for one of its own */
  int bug_fixes;      /* stock Japanese 1.0 gameplay corrections */
  int spell_fixes;    /* the four spells that the original left unfinished work */
  int fast_steps;     /* shorter dungeon steps and turns */
  int message_speed;  /* 0 stock, 1 fast, 2 fastest */
  int sort_items;     /* keep the bag ordered by kind */
  int stat_preview;   /* what equipping the item under the cursor would change */
  int pad_layout;     /* controllers: 0 the lower button confirms, 1 the right one, as on a Super Famicom */
  int title_after_save; /* "no" to "continue the game?" leads to the title screen */
  int less_flashing;  /* limits how fast the whole picture changes brightness */
  int readable_font;  /* overlay text in larger letters that are hard to mistake for each other */
  int speech;         /* menus, places and messages read aloud */
  int menu_sounds;    /* those of the game in our menus */
  int area_map;       /* kPascalAreaMap_*: the squares already visited */
  int preset;        /* the PascalPreset the values came from, never Custom */
  int own_rules;      /* the player chose Custom */
  int remaster;       /* kPascalScreenMode_* */
  /* What only the wide layout has, or what is on its pages: */
  int second_screen;  /* map, menus and lists on a screen of their own */
  int descriptions;   /* what the item or skill under the cursor does */
  int alignment_hints; /* 0 none, 1 a gauge, 2 where an answer leads, 3 by how much */
  int key_hints;      /* the keys of the wide screen, at the bottom */
  int quick_heal;     /* a key that heals the party with its own spells */
  int compendium;     /* the pages about demons and their fusions */
  int demon_order;    /* kPascalOrder_*, chosen on the page itself */
  int enemy_info;     /* kPascalTell_*, as are the next two */
  int damage_forecast;
  int fusion_results;
  int talk_hints;     /* kPascalTalkHints_* */
  int auto_walk;      /* the party walks to a place chosen on the map */
  int journal;        /* the goal of the moment, here and on maps */
  int discord_status; /* friends on Discord see where the player is */
} PascalRuntimeConfig;

extern PascalRuntimeConfig g_pascal_config;

/* The original 4:3 picture, the wide layout that is drawn anew, and the look of 1992 on a wide window. */
enum { kPascalScreenMode_Original, kPascalScreenMode_Wide, kPascalScreenMode_ClassicFrame,
       kPascalScreenMode_ClassicScene, kPascalScreenMode_Count };
/* Whether the layout is the one drawn anew. The classic ones play as the original does. */
static inline bool PascalConfig_IsWide(void) { return g_pascal_config.remaster == kPascalScreenMode_Wide; }
static inline bool PascalConfig_IsClassic(void) { return g_pascal_config.remaster > kPascalScreenMode_Wide; }

void PascalConfig_Load(void);
/* Whether there was no file to load: the program runs for the first time. */
bool PascalConfig_IsNew(void);
/* Puts in what the player chose in RecompLauncher before the first start, over a preset. */
void PascalConfig_UseEarly(void);
void PascalConfig_Save(void);
/* From true to false only the controls are saved, and then the other settings are again as they were at first. */
void PascalConfig_Hold(bool on);
/* The setting stored under this name in pascal.ini, or NULL. */
int *PascalConfig_Find(const char *key);
/* Stores a value, held to the setting's range; false if there is no such name. */
int PascalConfig_Set(const char *key, int value);
/* The largest value, or 0. */
int PascalConfig_Most(const char *key);
