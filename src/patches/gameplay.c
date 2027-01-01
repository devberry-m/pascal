#include "patches/gameplay.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game_rtl.h"
#include "mod_hook.h"
#include "mod_operand.h"
#include "patches/arm.h"
#include "patches/auto_walk.h"
#include "patches/battle_names.h"
#include "patches/demon_memory.h"
#include "patches/difficulty.h"
#include "patches/game_state.h"
#include "patches/limits.h"
#include "patches/nuzlocke.h"
#include "patches/randomizer.h"
#include "patches/roster.h"
#include "patches/run.h"
#include "patches/bug_fixes.h"
#include "patches/spell_fixes.h"
#include "patches/tap.h"
#include "snes/ppu.h"
#include "ui/achievements.h"
#include "ui/script.h"

/* The game's own state is all these hooks draw on, so that loading a save
 * state or rewinding repeats what happened the first time. */
enum {
  kDraw = 0x0100,          /* text writes queued for the next vertical blank */
  kFrameCounter = 0x0451,
  kMagneticDebt = 0x045C,  /* tenths of Magnetite owed, 16-bit */
  kChance = 0x00E0,        /* encounter roll: multiplier, then base */
  kParty = 0x0700,         /* six 16-bit offsets into the characters */
  kItems = 0x0780,         /* 30 pairs of item number and quantity */
  kMessageIndex = 0x0A22, kMessageGroup = 0x0A24, kMessageBank = 0x0A26,
  kRandom = 0x0ED5,
  kIncrement = 0x0F5D,     /* copy of VMAIN */
  kDemonCost = 0x104A,     /* Magnetite tenths per step, by character offset */
  kItemSlots = 30, kFirstDemon = 0x0180,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}

/* A number below `range` that the stock rolls do not depend on. */
static int Spread(int range) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 5; i++) h = (h ^ g_ram[kRandom + i]) * 16777619u;
  h = (h ^ g_ram[kFrameCounter]) * 16777619u;
  return (int)((h >> 16) * (uint32_t)range >> 16);
}

/* $01:B18E, with the roll of 0 to 15 in A. The stock game meets demons when
 * roll * multiplier + base passes 255. */
uint32 PascalHook_Encounter(CpuState *cpu, uint32 pc24) {
  enum { kMeet = 0xB1A9, kNothing = 0xB1B4, kRange = 1200 };
  const int multiplier = g_ram[kChance], base = g_ram[kChance + 1];
  int hits = 0;
  for (int roll = 0; roll < 16; roll++) hits += roll * multiplier + base > 255;
  const int rate = g_pascal_config.encounter_rate;
  bool meet = (cpu->A & 15) * multiplier + base > 255;
  if (meet) meet = Spread(100) < rate;
  else if (rate > 100 && hits < 16)
    meet = Spread(kRange) < kRange * hits * (rate - 100) / (100 * (16 - hits));
  return (pc24 & 0xFF0000u) | (meet ? kMeet : kNothing);
}

/* $00:CCE8. Free demons also need no Magnetite in stock to stay healthy. */
uint32 PascalHook_MagnetiteFree(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  return g_pascal_config.magnetite_use ? 0 : (pc24 & 0xFF0000u) | 0xCD13;
}

/* $00:CD3A, after a step's cost has been added to the debt. A hook runs again
 * when the interpreter hands over to compiled code, or the other way round,
 * right at its address. This one must not, so it leaves a mark in A, which the
 * game is about to load. */
uint32 PascalHook_Magnetite(CpuState *cpu, uint32 pc24) {
  enum { kDone = 0x5AA5 };
  (void)pc24;
  if (cpu->A == kDone) return 0;
  cpu->A = kDone;
  int cost = 0;
  for (int i = 0; i < 6; i++) {
    const int at = Word(kParty + 2 * i);
    if (at & 0x8000) break;
    if (at >= kFirstDemon) cost += Word(kDemonCost + at);
  }
  const int reduced = (cost * g_pascal_config.magnetite_use + Spread(100)) / 100;
  SetWord(kMagneticDebt, Word(kMagneticDebt) - cost + reduced);
  return 0;
}

/* $00:9898. The routine sleeps between parts of the next view only to spread
 * its work out; the picture is sent once at the end. */
uint32 PascalHook_BuildView(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  return (pc24 & 0xFF0000u) | 0x989C;
}

/* Performs the queued writes as the vertical blank handler would. */
static bool FlushDraw(void) {
  int count = Word(kDraw), at = kDraw + 2;
  if (!count || count & 0x8000 || g_ram[kIncrement] != 0x80) return false;
  for (; count; count--) {
    int address = Word(at), length = Word(at + 2);
    if (length == 0 || at + 4 + 2 * length > 0x0400) return false;
    for (at += 4; length; length--, at += 2) {
      g_ppu->vram[address++ & 0x7FFF] = (uint16_t)Word(at);
      g_ppu->vramWriteCount++;
    }
  }
  SetWord(kDraw, 0);
  return true;
}

/* $03:8265, asleep until the queue is empty. The prompt that blinks until a
 * button is pressed polls through here and has to keep sleeping. With nothing
 * queued only the message reader, which sleeps after every command, may go on. */
uint32 PascalHook_DrawText(CpuState *cpu, uint32 pc24) {
  enum { kPromptReturn = 0x0394BC, kReaderReturn = 0x038405, kSaved = 10 };
  const int at = cpu->S + kSaved + 1, caller = Word(at) | g_ram[at + 2] << 16;
  if (caller == kPromptReturn || (!FlushDraw() && (Word(kDraw) || caller != kReaderReturn))) return 0;
  return (pc24 & 0xFF0000u) | 0x826E;
}

/* $00:A82D, asleep after each letter of the compass. */
uint32 PascalHook_DrawCompass(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  return FlushDraw() ? (pc24 & 0xFF0000u) | 0xA831 : 0;
}

/* $00:BAA6 and $00:BB08. A window opens and closes line by line and takes three or four frames for each. */
uint32 PascalHook_WindowStep(CpuState *cpu, uint32 pc24) {
  (void)cpu;
  return (pc24 & 0xFF0000u) | ((pc24 + 4) & 0xFFFF);
}

/* Three places where a finished text waits for the next frame: $0F:9350 before it shows the usual layers and
 * $02:FCFE after it has set the usual colours, which is for nothing if they are there already, and $01:81AA after
 * a line of a menu. Only the menus' own texts go on at once. */
static bool s_menu_usual;

uint32 PascalHook_MenuText(CpuState *cpu, uint32 pc24) {
  enum { kLayers = 0x0F74, kUsual = 0x1F, kShowLayers = 0x0F9350, kSetColors = 0x02FCFE };
  (void)cpu;
  if (g_ram[kMessageBank] != 3 || g_ram[kMessageGroup]) return 0;
  if (pc24 == kShowLayers) s_menu_usual = g_ram[kLayers] == kUsual;
  if (pc24 == kSetColors || pc24 == kShowLayers ? !s_menu_usual : Word(kDraw) && !FlushDraw()) return 0;
  return (pc24 & 0xFF0000u) | ((pc24 + 4) & 0xFFFF);
}

/* $03:89C5 and $03:A99A, about to hold a message for Y frames: always 7, or one
 * less than the byte in A. Only battle messages are shortened: story scenes
 * time music and pictures this way. The half second after every "..." is a
 * phrase of its own, $08:8062, and times nothing else: Fastest leaves it out. */
uint32 PascalHook_HoldMessage(CpuState *cpu, uint32 pc24) {
  enum { kPhrase_Dots = 0x0B };
  const bool dots = g_ram[kMessageBank] == 0 && g_ram[kMessageGroup] == 0 && g_ram[kMessageIndex] == kPhrase_Dots;
  if (dots && g_pascal_config.message_speed == 2) cpu->Y = 1;
  if (g_ram[kMessageBank] != 3 || g_ram[kMessageGroup] != 1) return 0;
  const int stock = (pc24 & 0xFFFF) == 0x89C5 ? 7 : (cpu->A - 1) & 0xFF;
  const int frames = stock >> g_pascal_config.message_speed;
  cpu->Y = (uint16)(frames ? frames : 1);
  return 0;
}

/* The wide screen has the two files side by side: left and right choose one there, as up and down do. */
static bool ChoosesFile(void) {
  enum { kBank = 0x1900, kAddress = 0x190C, kWait_File = 0x0F88D9 };
  if (!PascalConfig_IsWide()) return false;
  for (int task = 0; task < 3; task++)
    if ((Word(kAddress + 2 * task) | g_ram[kBank + task] << 16) == kWait_File) return true;
  return false;
}

static uint16 SideBySide(uint16 buttons) {
  enum { kUp = 0x0800, kDown = 0x0400, kLeft = 0x0200, kRight = 0x0100, kFile = 0x09F3 };
  /* Up and down go round: to the side where there is no other file nothing moves. */
  if (buttons & kLeft && g_ram[kFile] & 1) buttons |= kUp;
  if (buttons & kRight && !(g_ram[kFile] & 1)) buttons |= kDown;
  return buttons & (uint16)~(kLeft | kRight);
}

static int s_buttons_frame = -1;
static int s_pause_frame = -1;

/* $00:8238, with the buttons just read in A. */
uint32 PascalHook_Buttons(CpuState *cpu, uint32 pc24) {
  (void)pc24;
  /* Compiled code may hand over to the interpreter right here, which then calls this again. */
  if (s_buttons_frame == snes_frame_counter) return 0;
  s_buttons_frame = snes_frame_counter;
  cpu->A = PascalTap_Buttons(PascalWalk_Buttons(cpu->A));
  if (PascalScript_Pages()) cpu->A = PascalScript_Buttons(cpu->A);
  if (ChoosesFile()) cpu->A = SideBySide(cpu->A);
  if (PascalRoster_WantsButtons()) cpu->A = PascalRoster_Buttons(cpu, cpu->A);
  return 0;
}

/* $0F:ED38 in the endings and $0F:F804 in the credits, about to pause for A times kPauseUnit frames. */
uint32 PascalHook_EndingPause(CpuState *cpu, uint32 pc24) {
  enum { kRead = 0x0D0F, kPauseUnit = 0x0D14, kEndings = 0x1AF002, kCredits = 0x1AF802 };
  const uint32_t command = ((pc24 & 0xFFFF) == 0xED38 ? kEndings : kCredits) + (uint32_t)Word(kRead);
  const int unit = g_ram[kPauseUnit];
  if (!unit || s_pause_frame == snes_frame_counter) return 0;
  s_pause_frame = snes_frame_counter;
  const int stock = cpu->A * unit, needed = PascalScript_Pause(command, stock);
  if (needed > stock) cpu->A = (uint16)((needed + unit - 1) / unit);
  return 0;
}

void PascalArm_Hooks(bool on, const uint32 *pcs, int count) {
  for (int i = 0; i < count; i++) {
    static bool warned;
    if (snes_mod_hook_is_armed(pcs[i]) == on || snes_mod_hook_arm(pcs[i], on) || warned) continue;
    warned = true;
    fprintf(stderr, "[pascal] the generated code predates this option's hooks; run tools/regen.sh\n");
  }
}

void PascalArm_Operand(bool on, uint32 pc, uint16 value) {
  if (on) snes_mod_operand_set(pc, value);
  else snes_mod_operand_clear(pc);
}

static void SortItems(void) {
  uint8_t sorted[2 * kItemSlots] = {0};
  int count = 0, last = -1;
  for (;;) {
    int next = 256, slot = -1;
    for (int i = 0; i < kItemSlots; i++) {
      const int item = g_ram[kItems + 2 * i];
      if (g_ram[kItems + 2 * i + 1] && item > last && item < next) next = item, slot = i;
    }
    if (slot < 0) break;
    for (int i = slot; i < kItemSlots; i++)
      if (g_ram[kItems + 2 * i] == next && g_ram[kItems + 2 * i + 1])
        memcpy(sorted + 2 * count++, g_ram + kItems + 2 * i, 2);
    last = next;
  }
  for (int i = 0; i < 2 * count; i++)
    if (g_ram[kItems + i] != sorted[i]) {
      memcpy(g_ram + kItems, sorted, sizeof(sorted));
      return;
    }
}

/* "Please turn off the power and rest well." asks for a button for ever. The game's own way back to its title, which it
 * takes when everybody has died, is a mark that the field looks at in every frame. */
enum { kMode = 0x0400, kToTitle = 0x80 /* in its second byte */ };
static int s_leaving; /* pictures left until the title has to be there */
static void LeaveAfterSaving(void) {
  enum { kSpeaking = 0x00C0, kGoodbye = 0xE49F, kGoodbyeEnd = 0xE4B7, kTerminals = 11, kLongest = 120 };
  const int at = Word(kSpeaking);
  if (at > kGoodbye && at < kGoodbyeEnd && !g_ram[kMessageBank] && g_ram[kMessageGroup] == kTerminals) {
    if (!(g_ram[kMode + 1] & kToTitle)) s_leaving = kLongest;
    g_ram[kMode + 1] |= kToTitle;
  }
}

bool PascalGameplay_IsLeaving(void) {
  enum { kFirstTaskBank = 0x1900, kFirstTaskAddress = 0x190C, kTitleDrawn = 0x0FD83D };
  PascalGameState state;
  PascalGameState_Read(&state);
  const bool elsewhere = state.in_game && !(g_ram[kMode + 1] & kToTitle); /* a state was loaded */
  return s_leaving && !elsewhere && (Word(kFirstTaskAddress) | g_ram[kFirstTaskBank] << 16) != kTitleDrawn;
}

void PascalGameplay_BeforeFrame(void) {
  PascalAchievements_Frame(); /* looks at what the last frame left */
  static PascalRuntimeConfig applied;
  static bool started;
  const PascalRuntimeConfig *c = &g_pascal_config;
  if (!started || memcmp(&applied, c, sizeof(applied))) {
    started = true;
    applied = *c;
    ARM(true, 0x01D78C, 0x02D450, 0x02D4AF);
    ARM(c->encounter_rate != 100, 0x01B18E);
    ARM(c->magnetite_use != 100, 0x00CCE8, 0x00CD3A);
    ARM(c->message_speed != 0, 0x038265, 0x0389C5, 0x03A99A, 0x00BAA6, 0x00BB08, 0x0F9350, 0x02FCFE, 0x0181AA);
    ARM(c->fast_steps, 0x009898, 0x00A82D);
    PascalArm_Operand(c->fast_steps, 0x00CA03, 0x20); /* pixels per frame in a turn */
    PascalArm_Operand(c->fast_steps, 0x00CA8B, 0x20);
    PascalArm_Operand(c->fast_steps, 0x00C3B2, 0x04); /* pause before a held step repeats */
    PascalSpells_Apply(c->spell_fixes);
    PascalBugs_Apply(c->bug_fixes);
    PascalDifficulty_Apply();
    PascalLimits_Apply();
  }
  PascalRun_Update();
  PascalNuzlocke_Update();
  PascalRandomizer_Update();
  PascalLimits_Update();
  PascalRoster_BeforeFrame();
  ARM(PascalWalk_Active() || PascalTap_Active() || PascalScript_Pages() || ChoosesFile() || PascalRoster_WantsButtons(),
      0x008238);
  ARM(PascalScript_Pages(), 0x0FED38, 0x0FF804);
  if (s_leaving) s_leaving = PascalGameplay_IsLeaving() ? s_leaving - 1 : 0;
  if (c->title_after_save) LeaveAfterSaving();
  if (c->bug_fixes) PascalBugs_Deliver();
  if (c->sort_items && PascalGameState_Idle()) SortItems();
  PascalMemory_Update();
  PascalBattleNames_Update(c->remaster);
  PascalRun_Store();
}

void PascalGameplay_Forget(void) {
  s_buttons_frame = s_pause_frame = -1;
  s_menu_usual = false;
  s_leaving = 0;
}

void PascalGameplay_Rollback(PascalRollback *r) {
  int s[4] = {s_buttons_frame, s_pause_frame, s_leaving, s_menu_usual};
  PascalRollback_Move(r, s, sizeof(s));
  if (r->in && r->ok) {
    s_buttons_frame = s[0], s_pause_frame = s[1];
    s_leaving = s[2], s_menu_usual = s[3] != 0;
    PascalRandomizer_Update();
  }
}
