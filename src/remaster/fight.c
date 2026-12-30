#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/alignment.h"
#include "game/battle.h"
#include "game/demons.h"
#include "game/describe.h"
#include "game/talk.h"
#include "remaster/lower.h"
#include "remaster/ui.h"
#include "ui/script.h"

/* Help in a battle: who is there, what hurts them, and what the choice under the cursor would do. */

enum { kPad = 18 };

/* Whether a setting lets the player know about this enemy. */
static bool MayTell(int setting, int demon, bool boss) {
  return setting == kPascalTell_All || (setting == kPascalTell_Known && !boss && PascalDemon_OnRecord(demon));
}

static const char *NameOf(int demon, bool boss) {
  const char *name = PascalUi_NameOf(boss ? kPascalThing_Boss : kPascalThing_Demon, demon);
  return name ? name : "?";
}

/* What is in force for one side, as one line. Returns its height. Accuracy only counts with the broken spells fixed. */
static float ForceLine(PascalPaint *p, const PascalBattleSide *s, const char *label, uint32_t color, float x, float y,
                       float w, bool paint) {
  const struct { const char *name; int steps, percent; } figures[] = {
    {"Attack", s->attack, s->attack_percent}, {"Defense", s->defense, s->defense_percent},
        {"Magic", s->magic, s->magic_percent}};
  const struct { bool on; const char *name; } wards[] = {
    {s->reflects_blows, "reflects physical"}, {s->reflects_magic, "reflects magic"}, {s->stops_tricks, "blocks demon skills"},
    {s->stops_fire, "blocks fire"}, {s->stops_ice, "blocks ice"}};
  char text[200] = "";
  int n = 0;
  for (int i = 0; i < 3; i++)
    if (figures[i].steps) n += snprintf(text + n, sizeof(text) - (size_t)n, "%s%s %d%%", n ? ", "
                                        : "", figures[i].name, figures[i].percent);
  if (s->accuracy && g_pascal_config.spell_fixes)
    n += snprintf(text + n, sizeof(text) - (size_t)n, "%sAccuracy and evasion %+d", n ? ", " : "", s->accuracy);
  for (int i = 0; i < 5; i++)
    if (wards[i].on) n += snprintf(text + n, sizeof(text) - (size_t)n, "%s%s", n ? ", " : "", wards[i].name);
  if (!n) return 0;
  if (paint) PascalPaint_Text(p, kPascalFace_Strong, 22, x, y, kPascalAlign_Left, color, label);
  return fmaxf(PascalPaint_Paragraph(p, kPascalFace_Text, 22, x + 78, y, w - 78, PascalTheme_Text(), text, -1, paint),
               27);
}

static float DrawForces(PascalPaint *p, const PascalBattle *b, float x, float y, float w, bool paint) {
  const float ours = ForceLine(p, &b->ours, "Party", PascalTheme_Good(), x + kPad, y + 10, w - 2 * kPad, paint);
  const float theirs = ForceLine(p, &b->theirs, "Enemy", PascalTheme_Bad(), x + kPad, y + 10 + ours, w - 2 * kPad,
                                 paint);
  return ours + theirs > 0 ? ours + theirs + 20 : 0;
}

static float TakesLines(PascalPaint *p, const PascalFoes *foes, bool brief, float x, float y, float w, bool paint) {
  const PascalTakes takes = {foes->demon, foes->boss, false, brief};
  return PascalUi_Takes(p, &takes, 22, 0, x, y, w, paint);
}

/* One group. Returns its height; draws nothing if `paint` is false. */
static float DrawFoes(PascalPaint *p, const PascalFoes *foes, bool brief, float x, float y, float w, bool paint) {
  const bool tell = MayTell(g_pascal_config.enemy_info, foes->demon, foes->boss);
  const float inner = w - 2 * kPad;
  char text[96];
  float at = y + 9;
  if (paint) {
    snprintf(text, sizeof(text), "%s  \xC3\x97%d", NameOf(foes->demon, foes->boss), foes->left);
    PascalPaint_TextFit(p, kPascalFace_Strong, 28, x + kPad, at, inner - 70, kPascalAlign_Left, PascalTheme_Text(),
                        text);
  }
  if (!tell) {
    if (paint) PascalPaint_Text(p, kPascalFace_Text, 23, x + w - kPad, at + 5, kPascalAlign_Right, PascalTheme_Dim(),
                                "Lv ?");
    return 48 + TakesLines(p, foes, brief, x + kPad, y + 48, inner, paint) + 10;
  }
  int level = 0, shown = 0;
  for (int i = 0; i < PASCAL_FOES; i++) {
    if (foes->members[i].record >= 0) level = foes->members[i].level;
    shown += foes->members[i].record >= 0 && foes->members[i].alive;
  }
  snprintf(text, sizeof(text), "Lv %d", level);
  if (paint) PascalPaint_Text(p, kPascalFace_Text, 23, x + w - kPad, at + 5, kPascalAlign_Right, PascalTheme_Dim(),
                              text);
  at += 36;
  static PascalDemon data;
  if (foes->boss ? PascalBoss_Read(foes->demon, &data) : PascalDemon_Read(foes->demon, &data)) {
    const char *race = PascalUi_NameOf(kPascalThing_Class, data.race);
    const PascalLeaning side = PascalAlignment_Leaning(data.alignment);
    if (paint) {
      PascalPaint_Text(p, kPascalFace_Text, 22, x + kPad, at, kPascalAlign_Left, PascalTheme_Dim(), race ? race : "");
      PascalPaint_Text(p, kPascalFace_Text, 22, x + w - kPad, at, kPascalAlign_Right,
                       PascalTheme_Alignment((PascalAlignment)side), PascalUi_SideName(side));
    }
    at += 31;
  }
  const float bar = shown ? (inner - (float)(shown - 1) * 6) / (float)shown : 0;
  for (int i = 0, k = 0; i < PASCAL_FOES && paint; i++) {
    const PascalFighter *m = &foes->members[i];
    if (m->record < 0 || !m->alive) continue;
    PascalUi_Gauge(p, x + kPad + (float)k++ * (bar + 6), at, bar, 9, m->max_hp ? (float)m->hp / (float)m->max_hp
                      : 0, 0xFFA8323C,
                      PascalTheme_Bad());
  }
  at += 17;
  bool ailing = false;
  for (int i = 0, k = 0; i < PASCAL_FOES; i++) {
    const PascalFighter *m = &foes->members[i];
    if (m->record < 0 || !m->alive) continue;
    const float left = x + kPad + (float)k++ * (bar + 6);
    if (m->worst == kPascalAilment_None) continue;
    ailing = true;
    if (paint) PascalPaint_TextFit(p, kPascalFace_Strong, 19, left + bar / 2, at - 4, bar + 5, kPascalAlign_Center,
                                   PascalTheme_Gold(), PascalDescribe_Ailment(m->worst));
  }
  if (ailing) at += 23;
  return at + TakesLines(p, foes, brief, x + kPad, at, inner, paint) + 10 - y;
}

static PascalBattle s_now;
static bool s_revealed; /* not before the game has said who it is */

void PascalUi_ForgetFight(void) {
  memset(&s_now, 0, sizeof(s_now));
  s_revealed = false;
}

float PascalUi_FoesPage(PascalFrame *f, float x, float y, float w, bool brief, bool paint) {
  enum { kGap = 10, kLeastBeside = 340 };
  PascalPaint *p = &f->paint;
  if (!s_revealed) return 0;
  const bool both = s_now.foes[0].active && s_now.foes[1].active, beside = both && w >= 2 * kLeastBeside + kGap;
  const float each = beside ? (w - kGap) / 2 : w;
  float used = 0, tallest = 0;
  for (int g = 0; g < PASCAL_FOE_GROUPS; g++)
    if (s_now.foes[g].active) tallest = fmaxf(tallest, DrawFoes(p, &s_now.foes[g], brief, 0, 0, each, false));
  for (int g = 0, k = 0; g < PASCAL_FOE_GROUPS; g++) {
    const PascalFoes *foes = &s_now.foes[g];
    if (!foes->active) continue;
    const float at = x + (beside ? (float)k++ * (each + kGap) : 0);
    const float h = beside ? tallest : DrawFoes(p, foes, brief, at, 0, each, false);
    if (paint) PascalUi_Box(p, kPascalBox_Inset, at, y + used, each, h, PascalTheme_Edge());
    if (paint) DrawFoes(p, foes, brief, at, y + used, each, true);
    if (!beside) used += h + kGap;
  }
  if (beside) used = tallest + kGap;
  const float forces = DrawForces(p, &s_now, x, y + used, w, false);
  if (paint && forces > 0) {
    PascalUi_Box(p, kPascalBox_Inset, x, y + used, w, forces, PascalTheme_Edge());
    DrawForces(p, &s_now, x, y + used, w, true);
  }
  return used + (forces > 0 ? forces : -kGap);
}

void PascalUi_Foes(PascalFrame *f, float y) {
  const bool battle = g_pascal_config.enemy_info && PascalBattle_Read(&s_now);
  s_revealed = battle && (s_revealed || f->page->lines || f->page->buttons);
  if (!s_revealed || PascalLower_IsOn()) return;
  const PascalBattle *now = &s_now;
  PascalPaint *p = &f->paint;
  const float x = f->margin, w = 380;
  const bool both = now->foes[0].active && now->foes[1].active;
  const bool brief = both || f->page->cursor_line >= 0; /* an open list comes up close to it */
  for (int g = 0; g < PASCAL_FOE_GROUPS; g++) {
    const PascalFoes *foes = &now->foes[g];
    if (!foes->active) continue;
    const float h = DrawFoes(p, foes, brief, x, y, w, false);
    PascalUi_Box(p, kPascalBox_Glass, x, y, w, h, PascalTheme_Edge());
    y += DrawFoes(p, foes, brief, x, y, w, true) + 10;
  }
  const float forces = DrawForces(p, now, x, y, w, false);
  if (forces <= 0 || f->page->cursor_line >= 0) return; /* an open list would cover it */
  PascalUi_Box(p, kPascalBox_Glass, x, y, w, forces, PascalTheme_Edge());
  DrawForces(p, now, x, y, w, true);
}

/* One line on what an attack does to one group. */
static float ForecastLine(PascalPaint *p, const PascalBattle *b, int id, int group, bool several, float x, float y,
                          float w, bool paint) {
  static const char *const kTakes[] = {"", "Weak!", "", "Resists", "Immune", "Reflects", "Absorbs"};
  PascalForecast c;
  const PascalFoes *foes = &b->foes[group];
  if (!foes->active || !PascalBattle_Predict(b->actor, b->attack, id, group, &c)) return 0;
  /* A forecast would give away how it takes an attack that was never tried, whatever the panel beside it tells. */
  if (g_pascal_config.damage_forecast != kPascalTell_All && !PascalUi_WasTried(foes->demon, foes->boss, c.kind))
    return 0;
  char text[240], name[96] = "";
  int n = 0;
  uint32_t color = c.affinity.kind == kPascalAffinity_Weak ? PascalTheme_Good()
      : c.affinity.kind == kPascalAffinity_Normal ||
      c.affinity.kind == kPascalAffinity_Unknown ? PascalTheme_Text() : PascalTheme_Law();
  if (several) snprintf(name, sizeof(name), "%s: ", NameOf(foes->demon, foes->boss));
  if (b->other_id >= 0) { /* luck decides between two */
    const char *skill = PascalUi_NameOf(kPascalThing_Skill, id);
    const size_t used = strlen(name);
    snprintf(name + used, sizeof(name) - used, "%s: ", skill ? skill : "?");
  }
  n = snprintf(text, sizeof(text), "%s", name);
#define ADD(...) (n += n < (int)sizeof(text) ? snprintf(text + n, sizeof(text) - (size_t)n, __VA_ARGS__) : 0)
  if (c.fate == kPascalFate_NoEffect) {
    ADD("No effect%s", c.warded ? " while the barrier is up" : ""), color = PascalTheme_Bad();
  } else if (c.fate == kPascalFate_Returns) {
    ADD("Reflected back at you%s", c.warded ? " while the barrier is up" : ""), color = PascalTheme_Bad();
  } else if (c.fate == kPascalFate_Heals) {
    ADD("Heals the target"), color = PascalTheme_Bad();
  } else {
    if (c.affinity.kind != kPascalAffinity_Normal && c.affinity.kind != kPascalAffinity_Unknown) ADD("%s  \xC2\xB7  ",
            kTakes[c.affinity.kind]);
    if (c.most) {
      if (c.least == c.most) ADD("%d damage", c.most);
      else ADD("%d-%d damage", c.least, c.most);
      if (c.blows_most > 1) {
        if (c.blows_least == c.blows_most) ADD(" \xC3\x97%d", c.blows_most);
        else ADD(" \xC3\x97%d-%d", c.blows_least, c.blows_most);
      }
    }
    if (c.ailment > kPascalAilment_None && c.ailment < kPascalAilment_Count)
      ADD("%s%s %d%%", c.most ? "  \xC2\xB7  " : "", PascalDescribe_Ailment(c.ailment), c.ailment_chance);
    if (c.dims)
      ADD("%sLowers accuracy and evasion",
          (c.most || (c.ailment > kPascalAilment_None && c.ailment < kPascalAilment_Count)) ? "  \xC2\xB7  " : "");
    if (c.hit_chance < 100) ADD("  \xC2\xB7  %d%% to hit", c.hit_chance);
    if (c.kills_percent >= 10) {
      const int tenths = (c.kills_percent + 5) / 10;
      ADD(tenths % 10 ? "  \xC2\xB7  fells about %d.%d" : "  \xC2\xB7  fells %d", tenths / 10, tenths % 10);
    }
  }
#undef ADD
  return PascalPaint_Paragraph(p, kPascalFace_Strong, 25, x, y, w, color, text, -1, paint);
}

float PascalUi_Forecast(PascalPaint *p, float x, float y, float w, bool paint) {
  static PascalBattle b;
  if (!g_pascal_config.damage_forecast || !PascalBattle_Read(&b) || b.fighting || b.actor < 0) return 0;
  if (b.attack == kPascalAttack_None || b.attack == kPascalAttack_Defend) return 0;
  const bool several = b.foes[0].active && b.foes[1].active;
  float used = 0;
  for (int g = 0; g < PASCAL_FOE_GROUPS; g++) {
    if (several && b.menu == kPascalMenu_Foes && g != b.target_group) continue;
    used += ForecastLine(p, &b, b.id, g, several, x, y + used, w, paint);
    if (b.other_id >= 0) used += ForecastLine(p, &b, b.other_id, g, several, x, y + used, w, paint);
    if (b.third_id >= 0) used += ForecastLine(p, &b, b.third_id, g, several, x, y + used, w, paint);
  }
  return used;
}

/* Whether the player is told how the demon in front of them takes each answer. */
static bool AnswersTold(const PascalBattle *b) {
  const int hints = g_pascal_config.talk_hints;
  if (hints != kPascalTalkHints_Known) return hints == kPascalTalkHints_All;
  const PascalFoes *speaker = NULL; /* the first one standing */
  int first = 0;
  for (int g = 0; g < PASCAL_FOE_GROUPS; g++)
    for (int i = 0; i < PASCAL_FOES; i++) {
      const PascalFighter *m = &b->foes[g].members[i];
      if (m->record >= 0 && m->alive && (!speaker || m->record < first)) speaker = &b->foes[g], first = m->record;
    }
  return speaker && !speaker->boss && PascalDemon_OnRecord(speaker->demon);
}

/* While choosing between sword, gun and the rest: the weapon in hand and what it would do. */
float PascalUi_CommandBox(PascalFrame *f, float x, float top, float w, bool paint) {
  static PascalBattle b;
  if (f->page->buttons < 4 || !PascalBattle_Read(&b) || b.fighting) return 0;
  PascalPaint *p = &f->paint;
  const float inner = w - 2 * kPad;
  float h = 0;
  char odds[160] = "";
  int item = -1;
  const char *title = NULL;
  if (b.menu == kPascalMenu_Main && f->page->chosen == 2 && g_pascal_config.talk_hints) {
    const PascalTalk talk = PascalTalk_JudgeEnemy();
    PascalTalkOdds o;
    if (AnswersTold(&b) && PascalTalk_Odds(&o) && o.ready) snprintf(odds, sizeof(odds),
                                                                    "%s: %d%% chance with the best answers",
                                                 PascalUi_WithSides(talk.text), o.chance);
    else snprintf(odds, sizeof(odds), "%s", PascalUi_WithSides(talk.text));
    h = PascalPaint_Paragraph(p, kPascalFace_Text, 26, 0, 0, inner, 0, odds, -1, false);
  } else if (b.menu == kPascalMenu_Command && (b.attack == kPascalAttack_Plain || b.attack == kPascalAttack_Gun ||
                                               (b.attack == kPascalAttack_Skill && b.id >= 0))) {
    /* Demons have neither. */
    enum { kRecords = 0x1000, kSword = 0x42, kPeople = 0x180, kNothing = 0xFFFF };
    const int at = kRecords + b.actor + kSword + (b.attack == kPascalAttack_Gun ? 2 : 0);
    if (b.actor >= 0 && b.actor < kPeople && b.attack != kPascalAttack_Skill) item = g_ram[at] | g_ram[at + 1] << 8;
    if (item == kNothing) item = -1;
    if (item >= 0) title = PascalUi_NameOf(kPascalThing_Item, item & 0xFF);
    else if (b.attack == kPascalAttack_Skill && b.other_id < 0) title = PascalUi_NameOf(kPascalThing_Skill, b.id);
    h = PascalUi_Forecast(p, 0, 0, inner, false);
    if ((h > 0 || b.attack == kPascalAttack_Skill) && title) h += 36;
  }
  if (h <= 0) return 0;
  if (!paint) return h + 24;
  PascalUi_Box(p, kPascalBox_Window, x, top, w, h + 24, PascalTheme_Edge());
  if (*odds) {
    PascalPaint_Paragraph(p, kPascalFace_Text, 26, x + kPad, top + 10, inner, PascalTheme_Text(), odds, -1, true);
    return h + 24;
  }
  float y = top + 10;
  if (title) {
    PascalPaint_TextFit(p, kPascalFace_Strong, 26, x + kPad, y, inner, kPascalAlign_Left, PascalTheme_Gold(), title);
    y += 36;
  }
  PascalUi_Forecast(p, x + kPad, y, inner, true);
  return h + 24;
}

void PascalUi_Command(PascalFrame *f) {
  const float w = fminf(f->paint.width * 0.34f, 640);
  PascalUi_CommandBox(f, f->view_x + f->view_w - f->margin - w, f->margin + (float)f->page->buttons * 62 + 6, w, true);
}

/* How the demon will take the replies of the open question: labels that end at `right`. Fills in how
 * much room each took. */
void PascalUi_Replies(PascalPaint *p, float right, float y, float row, int rows, float *used) {
  static PascalBattle b;
  PascalTalkOdds o;
  if (!g_pascal_config.talk_hints || !PascalBattle_Read(&b) || !AnswersTold(&b) || !PascalTalk_Odds(&o)) return;
  const int above = rows > o.count ? rows - o.count : 0; /* rows of the question, in Japanese */
  for (int i = above; i < above + o.count && i < rows; i++) {
    const PascalReply *r = &o.replies[i - above];
    char text[64];
    if (r->chance > 0) snprintf(text, sizeof(text), "%s  \xC2\xB7  joins %d%%", r->hint, r->chance);
    else snprintf(text, sizeof(text), "%s", r->hint);
    const uint32_t color = r->best ? PascalTheme_Good() : r->attacks >= 50 ? PascalTheme_Bad() : PascalTheme_Dim();
    used[i] = PascalUi_Chip(p, right, y + (float)i * row, color, text) + 8;
  }
}
