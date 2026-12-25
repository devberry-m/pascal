#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "game/battle.h"
#include "game/demons.h"
#include "game/describe.h"
#include "patches/demon_memory.h"
#include "remaster/ui.h"
#include "ui/script.h"

/* A demon as its kind is: figures, skills and what hurts it. */

bool PascalUi_WasTried(int number, bool boss, PascalKind kind) {
  return (!boss && PascalMemory_Owned(number)) || PascalMemory_Tried(number, boss, kind);
}

bool PascalUi_TakesKnown(int number, bool boss, PascalKind kind) {
  return g_pascal_config.enemy_info == kPascalTell_All || PascalUi_WasTried(number, boss, kind);
}

float PascalUi_Takes(PascalPaint *p, const PascalTakes *t, float size, float label, float x, float y, float w,
                     bool paint) {
  enum { kUntried = kPascalAffinity_Drain + 1 };
  const struct { int kind; const char *label; uint32_t color; } kLines[] = {
    {kPascalAffinity_Weak, "Weak", PascalTheme_Bad()}, {kPascalAffinity_Null, "Immune", PascalTheme_Good()},
    {kPascalAffinity_Repel, "Reflects", PascalTheme_Gold()}, {kPascalAffinity_Drain, "Absorbs", PascalTheme_Gold()},
    {kPascalAffinity_Resist, "Resists", PascalTheme_Law()}, {kPascalAffinity_Normal, "Normal", PascalTheme_Text()},
    {kUntried, "?", PascalTheme_Dim()}};
  int takes[kPascalKind_Support], untried = 0;
  for (int kind = 0; kind < kPascalKind_Support; kind++) {
    const bool known = t->all || PascalUi_TakesKnown(t->number, t->boss, (PascalKind)kind);
    takes[kind] = known ? (int)PascalBattle_KindAffinity(t->number, t->boss, (PascalKind)kind).kind : kUntried;
    /* Nobody takes Almighty in a way of its own but a few bosses. */
    if (kind == kPascalKind_Almighty && !known) takes[kind] = kPascalAffinity_Unknown;
    untried += takes[kind] == kUntried;
  }
  const float top = y;
  for (int i = 0; i < (int)(sizeof(kLines) / sizeof(kLines[0])); i++) {
    const int which = kLines[i].kind;
    char text[256] = "";
    int n = 0;
    if (t->brief && (which == kPascalAffinity_Resist || which == kPascalAffinity_Normal)) continue;
    if (which == kPascalAffinity_Normal && !untried) continue; /* it goes without saying */
    if (which == kUntried && t->brief && untried) n = snprintf(text, sizeof(text), "%d not tried yet", untried);
    else
      for (int kind = 0; kind < kPascalKind_Support && n < (int)sizeof(text); kind++)
        if (takes[kind] == which)
          n += snprintf(text + n, sizeof(text) - (size_t)n, "%s%s", n ? ", " : "", PascalDescribe_Kind(kind));
    if (!n) continue;
    const float before = label > 0 ? label : PascalPaint_TextWidth(p, kPascalFace_Strong, size, kLines[i].label) + 8;
    if (paint) PascalPaint_Text(p, kPascalFace_Strong, size, x, y, kPascalAlign_Left, kLines[i].color, kLines[i].label);
    y += fmaxf(PascalPaint_Paragraph(p, kPascalFace_Text, size, x + before, y, w - before, which == kUntried
                                     ? PascalTheme_Dim() : PascalTheme_Text(), text, -1, paint), size * 1.25f);
  }
  return y - top;
}

enum { kAsEnemy = 0x6A }; /* from here on come skills that a demon has no use for once it is with the party */

float PascalUi_DemonSheet(PascalPaint *p, int number, bool boss, bool all, float x, float y, float w) {
  static const char *const kShort[] = {"Str", "Wis", "Mag", "Vit", "Spd", "Luk"};
  PascalDemon d;
  if (!(boss ? PascalBoss_Read(number, &d) : PascalDemon_Read(number, &d))) return 0;
  const float top = y;
  char text[160];
  const char *name = PascalScript_NameOf(boss ? kPascalThing_Boss : kPascalThing_Demon, number);
  const char *race = PascalScript_NameOf(kPascalThing_Class, d.race);
  const float used = PascalPaint_TextFit(p, kPascalFace_Strong, 44, x, y, w - 200, kPascalAlign_Left,
                                         PascalTheme_Text(), name ? name : "?");
  snprintf(text, sizeof(text), "%s   Lv %d", race ? race : "", d.level);
  PascalPaint_TextFit(p, kPascalFace_Text, 27, x + used + 18, y + 14, w - used - 20, kPascalAlign_Left,
                      PascalTheme_Dim(), text);
  y += 60;
  snprintf(text, sizeof(text), "HP %d   MP %d   Attack %d   Defense %d   Magic %d", d.hp, d.mp, d.attack, d.defence,
           d.magic_power);
  if (PascalPaint_TextWidth(p, kPascalFace_Strong, 26, text) > w)
    snprintf(text, sizeof(text), "HP %d  MP %d  Atk %d  Def %d  Mag %d", d.hp, d.mp, d.attack, d.defence,
             d.magic_power);
  PascalPaint_TextFit(p, kPascalFace_Strong, 26, x, y, w, kPascalAlign_Left, PascalTheme_Text(), text);
  y += 42;
  const float column = w / 6;
  for (int i = 0; i < 6; i++) {
    snprintf(text, sizeof(text), "%d", d.stats[i]);
    const float at = x + (float)i * column;
    const float label = PascalPaint_Text(p, kPascalFace_Text, 21, at, y + 3, kPascalAlign_Left, PascalTheme_Dim(),
                                         kShort[i]), spare = fminf(22, column * 0.18f);
    PascalPaint_TextFit(p, kPascalFace_Strong, 25, at + column - spare, y, column - spare - label - 4,
                        kPascalAlign_Right, PascalTheme_Text(), text);
    PascalUi_Gauge(p, at, y + 33, column - 22, 6, (float)d.stats[i] / 40, 0xFF2E9E62, PascalTheme_Good());
  }
  y += 56;
  PascalUi_AlignmentGauge(p, x, y + 6, w - 22, 7, d.alignment);
  y += 34;
  for (int i = 0; i < 3; i++) {
    PascalSkill skill;
    if (d.skills[i].id < 0 || !PascalSkill_Read(d.skills[i].id, &skill)) continue;
    const char *words = PascalDescribe_Skill(d.skills[i].id);
    name = PascalScript_NameOf(kPascalThing_Skill, d.skills[i].id);
    const float label = PascalPaint_Text(p, kPascalFace_Strong, 27, x, y, kPascalAlign_Left, PascalTheme_Gold(), name
                                         ? name
                                         : "?");
    PascalDescribe_SkillFacts(d.skills[i].id, text, sizeof(text));
    if (d.skills[i].id >= kAsEnemy) snprintf(text, sizeof(text), "Only as an enemy");
    /* Beside the name, or below it if the sheet is too narrow for that. */
    const bool beside = label + 16 + PascalPaint_TextWidth(p, kPascalFace_Text, 21, text) <= w;
    if (!beside) y += 29;
    PascalPaint_TextFit(p, kPascalFace_Text, 21, beside ? x + label + 16 : x, y + 6, beside ? w - label - 16 : w,
                        kPascalAlign_Left, PascalTheme_Dim(), text);
    y += 33;
    if (words) y += PascalPaint_Paragraph(p, kPascalFace_Text, 24, x, y, w, PascalTheme_Text(), words, -1, true);
    y += 8;
  }
  const PascalTakes takes = {number, boss, all, false};
  return y + 6 + PascalUi_Takes(p, &takes, 24, 104, x, y + 6, w, true) - top;
}
