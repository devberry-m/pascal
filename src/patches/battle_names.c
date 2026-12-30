#include "patches/battle_names.h"

#include "common_rtl.h"
#include "cpu_state.h"
#include "game_rtl.h"
#include "patches/arm.h"

enum {
  kMode = 0x0400, kInBattle = 0x0040,
  kEnemyKind = 0x050A,
  kChosen = 0x0A3E,  /* whose name the next message prints */
  kEnemies = 0x0600, /* the records of enemies, from there on */
};
enum { kKept = 6 };

static PascalBattleName s_named[kKept]; /* the latest first */
static int s_count;
static bool s_chose_enemy;

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

static void Add(int who, bool enemy) {
  for (int i = kKept - 1; i > 0; i--) s_named[i] = s_named[i - 1];
  s_named[0] = (PascalBattleName){who, enemy};
  if (s_count < kKept) s_count++;
}

/* Compiled code may hand over to the interpreter at a hook, which then calls it again in the same frame. */
static bool Again(int *frame, int *last, int who) {
  if (*frame == snes_frame_counter && *last == who) return true;
  *frame = snes_frame_counter, *last = who;
  return false;
}

/* "STA $0A3E" with the fighter's kind; the instruction before it has read that from the record in X or Y. */
uint32 PascalHook_ChooseName(CpuState *cpu, uint32 pc24) {
  enum { kLoadByX = 0xBD };
  const int record = *RomPtr(pc24 - 3) == kLoadByX ? cpu->X : cpu->Y;
  s_chose_enemy = record >= kEnemies;
  return 0;
}

static int s_chosen_frame = -1, s_chosen_last;
static int s_enemy_frame = -1, s_enemy_last;

/* $03:910B, about to print that name. */
uint32 PascalHook_PrintChosen(CpuState *cpu, uint32 pc24) {
  const int who = Word(kChosen);
  const bool enemy = !(who & 0x8000) && s_chose_enemy;
  (void)cpu, (void)pc24;
  if (!Again(&s_chosen_frame, &s_chosen_last, (who << 1) | (int)enemy)) Add(who, enemy);
  return 0;
}

/* $03:9250, about to print the name of the enemies. */
uint32 PascalHook_PrintEnemy(CpuState *cpu, uint32 pc24) {
  const int who = Word(kEnemyKind);
  (void)cpu, (void)pc24;
  if (!Again(&s_enemy_frame, &s_enemy_last, who)) Add(who, true);
  return 0;
}

int PascalBattleNames_Read(PascalBattleName *names, int most) {
  int count = 0;
  for (; count < s_count && count < most; count++) names[count] = s_named[count];
  return count;
}

void PascalBattleNames_Update(bool wanted) {
  if (!(g_ram[kMode] & kInBattle)) s_count = 0;
  ARM(wanted,
    0x01963A, 0x01AB8C, 0x01C6E4, 0x01C8E7, 0x01C9F0, 0x01CAAA, 0x01CB2F, 0x01CBFE, 0x01D0B2, 0x01D1EA, 0x01D207,
    0x01D31B, 0x01D48E, 0x01D4C3, 0x01D5DE, 0x01D814, 0x01DE27, 0x01E976, 0x01ED76, 0x01EDA7, 0x01EDC3, 0x01EDDF,
    0x01EE9F, 0x01EEBB, 0x01EED7, 0x01F025, 0x01F0C8, 0x01F11F, 0x01F1E9, 0x01F253, 0x01F378, 0x01F3FC, 0x01F45B,
    0x01F689, 0x01F944, 0x01F987, 0x01FA43, 0x01FC24, 0x01FEB8, 0x01FFCB,
    0x03910B, 0x039250);
}

void PascalBattleNames_Forget(void) {
  s_count = 0;
  s_chose_enemy = false;
  s_chosen_frame = s_enemy_frame = -1;
  s_chosen_last = s_enemy_last = 0;
}

void PascalBattleNames_Rollback(PascalRollback *r) {
  typedef struct Saved {
    int who[kKept];
    uint8_t enemy[kKept], chose_enemy, count;
    int chosen_frame, chosen_last, enemy_frame, enemy_last;
  } Saved;
  Saved s = {0};
  for (int i = 0; i < s_count && i < kKept; i++)
    s.who[i] = s_named[i].who, s.enemy[i] = s_named[i].enemy;
  s.chose_enemy = s_chose_enemy, s.count = (uint8_t)s_count;
  s.chosen_frame = s_chosen_frame, s.chosen_last = s_chosen_last;
  s.enemy_frame = s_enemy_frame, s.enemy_last = s_enemy_last;
  PascalRollback_Move(r, &s, sizeof(s));
  if (r->in && r->ok) {
    s_count = s.count <= kKept ? s.count : 0;
    for (int i = 0; i < s_count; i++)
      s_named[i] = (PascalBattleName){s.who[i], s.enemy[i] != 0};
    s_chose_enemy = s.chose_enemy != 0;
    s_chosen_frame = s.chosen_frame, s_chosen_last = s.chosen_last;
    s_enemy_frame = s.enemy_frame, s_enemy_last = s.enemy_last;
  }
}
