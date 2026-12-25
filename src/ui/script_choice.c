#include "ui/script_choice.h"

#include "config/runtime_config.h"
#include "ui/script.h"

/* In the order of the menu, by the value of the setting. */
static const char *const kNames[kPascalMaxChoices] = {
  "Japanese (original)", "English: iOS", "English: Aeon Genesis", "English: Orden", "English: Pascal (AI)"};

static bool IsThere(int setting) {
  return !setting || setting == kPascalScriptCount || PascalScript_Has((PascalScript)setting);
}

int PascalScriptChoice_List(const char *name[kPascalMaxChoices]) {
  int count = 0;
  for (int i = 0; i < kPascalMaxChoices; i++)
    if (IsThere(i)) name[count++] = kNames[i];
  return count;
}

int PascalScriptChoice_Get(void) {
  if (!g_pascal_config.english) return 0;
  const PascalScript script = PascalScript_ForSetting(g_pascal_config.script);
  const int setting = script == kPascalScript_Own ? kPascalScriptCount : (int)script;
  int place = 0;
  for (int i = 0; i < setting; i++) place += IsThere(i);
  return place;
}

void PascalScriptChoice_Set(int choice) {
  int setting = 0;
  while (setting < kPascalScriptCount && (!IsThere(setting) || choice-- > 0)) setting++;
  g_pascal_config.english = setting != 0;
  if (setting) g_pascal_config.script = setting;
}

void PascalScriptChoice_Apply(void) {
  const PascalRuntimeConfig *c = &g_pascal_config;
  if (c->english || c->speech) PascalScript_Use(PascalScript_ForSetting(c->script));
  PascalScript_SetPaging(c->english);
}
