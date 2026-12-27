#include "patches/bug_fixes.h"

#include "common_rtl.h"
#include "game/battle.h"
#include "game/fusion.h"
#include "mod_hook.h"
#include "patches/arm.h"
#include "patches/game_state.h"
#include "patches/run.h"
#include "remaster/ui.h"

void PascalBugs_Apply(bool fixed) {
  ARM(fixed, 0x01C4F9, 0x01D0C5, 0x01DE87, 0x01D172, 0x01D28D, 0x01D295, 0x01B733);
  ARM(fixed, 0x01CE9B, 0x01D239, 0x01C0DE, 0x01C014, 0x01C31F, 0x01D2AC, 0x01F410);
  ARM(fixed, 0x01F13E, 0x01F957, 0x01FA33, 0x01FCF7, 0x01F3D3, 0x01B24B, 0x01A20B);
  ARM(fixed, 0x0194B5, 0x0196C9, 0x01D3A2, 0x01D3BA, 0x02AC6B);
  ARM(fixed, 0x03DDA2, 0x038A9F, 0x038602, 0x03BE64, 0x03B16D, 0x03DA59, 0x03ECC5);
  ARM(fixed, 0x03F201, 0x03EE0B, 0x03EE3B, 0x03EEC1, 0x03EA98);
  ARM(fixed, 0x0F95AA, 0x0F95CD, 0x0F9F9D, 0x0F9C1F, 0x0F9C51, 0x0F99C8, 0x0F9F14);
}

enum {
  kMoney = 0x0405, kMag = 0x0409, kActor = 0x0518, kTarget = 0x051A, kDamage = 0x0562,
  kStatue = 0x057E, kBeads = 0x0580, kRosary = 0x0582, kTalisman = 0x0586, kEffect = 0x05AA,
  kUser = 0x0715, kBag = 0x0780, kSlots = 30, kItem = 0x0A50,
  kRecord = 0x60, kDemon = 0x180, kEnemy = 0x600, kEnd = 0x900,
  kState = 0x1000, kAilments = 0x1002, kAction = 0x1008, kLevel = 0x100A, kStats = 0x1010,
  kAlignment = 0x101C, kHp = 0x102E, kMp = 0x1032, kGearBonus = 0x1036, kAmmo = 0x1046,
  kRecipient = 0x105A, kFallen = 0xC000, kNothing = 0xFFFF,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}
static uint32 Pair(int at) { return Word(at) | (uint32)Word(at + 2) << 16; }
static void SetPair(int at, uint32 value) {
  SetWord(at, value & 0xFFFF);
  SetWord(at + 2, value >> 16);
}
static void Clamp(int at, uint32 cap) {
  const uint32 n = Pair(at);
  SetPair(at, n & 0x80000000u ? 0 : n > cap ? cap : n);
}

static uint32 GoTo(uint32 pc, int target) { return (pc & 0xFF0000u) | target; }

/* The stock insertion sort starts at the end. Start at the first record of this pass, keeping the
 * healthier status groups ahead even when they have more HP. The masks get less strict each pass. */
static int StartOfPass(void) {
  const int pass = Word(0x0620);
  if (!pass) return 0;
  const int previous = pass == 2 ? 0xFFFF : 0xF160;
  int offset = Word(0x0550);
  while (offset && (Word(kAilments + Word(0x0552 + offset - 2)) & previous)) offset -= 2;
  return offset;
}

static uint32 Protect(CpuState *cpu, uint32 pc, bool drain) {
  const int target = cpu->X, alignment = Word(kAlignment + target);
  const int chaos = drain ? kBeads : kStatue;
  int ward;
  if (alignment >= 0x91 && Word(chaos)) ward = chaos;
  else if (alignment < 0x70 && Word(kRosary)) ward = kRosary;
  else if (!drain && (Word(kEffect) & kFallen) && Word(kTalisman)) ward = kTalisman;
  else return GoTo(pc, drain ? 0xF444 : 0xD301);
  SetWord(ward, 0);
  if (!drain) SetWord(kAilments + target, ward == kTalisman ? 0 : Word(kAilments + target) & ~kFallen);
  cpu->A = 0xDA + (ward - kStatue) / 2;
  return GoTo(pc, drain ? 0xF428 : 0xD2DC);
}

static void Drain(int target) {
  int highest = 1, field = -1;
  for (int i = 0; i < 12; i += 2) {
    const int stat = Word(kStats + target + i) - (target < kDemon ? Word(kGearBonus + target + i) : 0);
    if (stat > 1 && stat >= highest) highest = stat, field = kStats + target + i;
  }
  if (field >= 0) SetWord(field, Word(field) - 1);
}

/* Story scripts either branch away on a full bag or grant the item directly and ignore failure.
 * Record only these five rewards, never a shop, trade or other call to the inventory routines. */
static const struct {
  int bank, command, item;
} kGifts[] = {
  {8, 0xB579, 0xF0}, /* ID Card */
  {8, 0xD6F5, 0xF2}, /* Fake ID Card */
  {11, 0x8BA2, 0xF6}, /* Tortoise Bell */
  {11, 0x8E36, 0xF7}, /* Octopus Whistle */
  {11, 0xA394, 0xFC}, /* Belial's Jar */
};
enum { kGiftsCount = sizeof(kGifts) / sizeof(kGifts[0]) };

static bool AtCommand(int bank, int command) {
  return (g_ram[0xC2] & 0x7F) == bank && Word(0xC0) >= command && Word(0xC0) <= command + 3;
}

static void HoldGift(void) {
  for (int i = 0; i < kGiftsCount; i++) {
    if (g_ram[kItem] != kGifts[i].item || !AtCommand(kGifts[i].bank, kGifts[i].command)) continue;
    PascalRun_SetPending(PascalRun_Pending() | (1 << i));
    PascalUi_Notify("Your bag is full. Make room for a story item", PascalTheme_Gold());
    return;
  }
}

/* If two stacks will fit together, make room without losing a single item. */
static int MergeStacks(void) {
  for (int a = kBag; a < kBag + 2 * kSlots; a += 2) {
    for (int b = a + 2; b < kBag + 2 * kSlots; b += 2) {
      if (g_ram[a] != g_ram[b] || g_ram[a + 1] + g_ram[b + 1] > 9) continue;
      g_ram[a + 1] += g_ram[b + 1];
      g_ram[b + 1] = 0;
      return b;
    }
  }
  return -1;
}

/* No event replay, even when the scene also added a companion. Wait until the inventory menu
 * has closed so its cursor and counts stay valid. The pending bits travel with the save. */
void PascalBugs_Deliver(void) {
  int pending = PascalRun_Pending();
  if (!pending || !PascalGameState_Idle()) return;
  for (int i = 0; i < kGiftsCount; i++) {
    if (!(pending & (1 << i))) continue;
    int slot = -1;
    for (int at = kBag; at < kBag + 2 * kSlots; at += 2) {
      if (!g_ram[at + 1]) {
        if (slot < 0) slot = at;
      } else if (g_ram[at] == kGifts[i].item) {
        slot = at;
        break;
      }
    }
    if (slot < 0) slot = MergeStacks();
    if (slot < 0) continue;
    if (!g_ram[slot + 1]) {
      g_ram[slot] = (uint8_t)kGifts[i].item;
      g_ram[slot + 1] = 1;
      PascalUi_Notify("Story item added to your bag", PascalTheme_Gold());
    }
    pending &= ~(1 << i);
    PascalRun_SetPending(pending);
  }
}

/* The fusion animation clears one of 64 bits per draw. With both shift bytes stuck at FF
 * some bits can never be drawn and the animation waits forever. Only replace a rejected pick
 * in that state, without changing the random stream. The low three bits select the byte. */
static int FusionPixel(int pick) {
  const uint8_t *left = &g_ram[0x0AAB];
  if (g_ram[0x0ED7] != 0xFF || g_ram[0x0ED9] != 0xFF) return pick;
  if (left[pick & 7] & (1 << ((pick >> 4) & 7))) return pick;
  for (int i = 0; i < 8; i++)
    for (int bit = 0; bit < 8; bit++)
      if (left[i] & (1 << bit)) return (bit << 4) | i;
  return pick;
}

uint32 PascalHook_BugFix(CpuState *cpu, uint32 pc) {
  switch (pc & 0x7FFFFF) {
    /* Battle order, individual blows and AUTO commands. */
    case 0x01C4F9: /* moon phase */
    case 0x01B24B: /* Estoma's demon number */
      cpu->A &= 0xFF;
      break;
    case 0x01D0C5:
      SetWord(kEffect, 0);
      break;
    case 0x01DE87:
      return GoTo(pc, PascalBattle_WallBlocks(Word(kActor), cpu->X) ? 0xDED4 : 0xDF2E);
    case 0x01D172:
      if (!Word(kDamage)) return GoTo(pc, 0xD17D);
      break;
    case 0x01D28D: /* dividend in X:A */
      cpu->X = PascalBattle_ForceHigh(Word(kActor));
      break;
    case 0x01D295: /* after rounding, before the final decrement and sign test */
      if (cpu->X || cpu->A > 0x7FFF) cpu->A = 0x7FFF;
      break;
    case 0x01B733: {
      const uint32 xp = (uint32)Word(0x0620) << cpu->Y; /* one to five shifts */
      SetWord(0x0620, xp > 0xFFFF ? 0xFFFF : (int)xp);
      cpu->Y = 0;
      return GoTo(pc, 0xB75A);
    }
    case 0x01CE9B:
      cpu->Y = StartOfPass();
      return GoTo(pc, 0xCE9E);
    case 0x01D239:
      if (Word(kAmmo + cpu->Y) == kNothing) return GoTo(pc, 0xD251);
      break;
    case 0x01C0DE:
      cpu->A &= 0xFEFF; /* curse alone does not stun */
      break;
    case 0x01C014:
      SetWord(0x0600, (cpu->A & 0xFF) % (Word(0x0600) + 1));
      return GoTo(pc, 0xC01A);
    case 0x01C31F:
      if ((Word(kAilments + cpu->X) & 0xF070) && (Word(kAction + cpu->X) & 0x0C00))
        return GoTo(pc, 0xC32A);
      break;

    /* Wards, failed revivals and item effects. */
    case 0x01D2AC: return Protect(cpu, pc, false);
    case 0x01F410: return Protect(cpu, pc, true);
    case 0x01F13E:
      if (cpu->X < kDemon) return GoTo(pc, 0xF142);
      break;
    case 0x01F957: /* displaying the failure message lost the recipient */
      cpu->X = Word(kRecipient + Word(kUser));
      SetWord(kHp + cpu->X, 0);
      SetWord(kMp + cpu->X, 0);
      break;
    case 0x01FA33:
      cpu->X = Word(kRecipient + Word(kUser));
      break;
    case 0x01FCF7:
      for (int r = kEnemy; r < kEnd; r += kRecord) SetWord(kState + r, 0);
      break;
    case 0x01F3D3:
      Drain(Word(kTarget));
      return GoTo(pc, 0xF3F6);
    case 0x03DDA2:
      if (Word(kAilments + cpu->X) & 0x4000) {
        SetWord(kAilments + cpu->X, 0x8000);
        SetWord(kHp + cpu->X, 0);
        return GoTo(pc, 0xDDAC);
      }
      break;
    case 0x0F95AA:
      if (Word(0x0BA1) >= kDemon) return GoTo(pc, 0x95BE);
      break;
    case 0x0F95CD: /* no room for the cursed equipment */
      if (cpu->_flag_C) {
        SetPair(kMoney, Pair(kMoney) + Pair(0x0A14));
        return GoTo(pc, 0x95F7);
      }
      break;
    case 0x038A9F:
      if ((cpu->A & 0x8080) == 0x8080 && (g_ram[0x09F3] == 0xFF || g_ram[0x0A58] == 0xFF)) cpu->A = 0x8000;
      break;
    case 0x01A20B:
      if (!Word(0x0690)) return GoTo(pc, 0xA230);
      break;

    /* Currency, one-time gifts and alignment. */
    case 0x0F9F9D:
      Clamp(kMoney, 999999);
      Clamp(kMag, 99999);
      return GoTo(pc, 0x9FF0);
    case 0x038602:
      if ((cpu->A & 0xFF) == 0xEC && AtCommand(8, 0xC373)) SetPair(kMoney, 0);
      break;
    case 0x03BE64:
      if (cpu->_flag_C) HoldGift();
      break;
    case 0x03B16D:
      HoldGift();
      break;
    case 0x0194B5:
      if (g_ram[0x07DF] & 8) return GoTo(pc, 0x94C2);
      break;
    case 0x0196C9:
      if (g_ram[0x07DF] & 8) return GoTo(pc, 0x96EF);
      break;
    case 0x01D3A2:
      if (g_ram[0x07DF] & 8) return GoTo(pc, 0xD3BD);
      break;
    case 0x0F9C1F:
    case 0x0F9C51:
      cpu->A = Word(kAlignment);
      break;
    case 0x03DA59:
      g_ram[kAlignment + 1] = 0;
      SetWord(kAlignment + kRecord, g_ram[kAlignment]);
      break;
    case 0x01D3BA:
      SetWord(kAlignment + kRecord, cpu->A);
      break;
    case 0x0F99C8:
      if (Word(kLevel) <= Word(kLevel + kRecord)) return GoTo(pc, 0x9A1F);
      break;
    case 0x0F9F14:
      cpu->A = Word(kAlignment + cpu->X);
      break;

    /* Cathedral of Shadows. */
    case 0x02AC6B:
      cpu->A = FusionPixel(cpu->A);
      break;
    case 0x03ECC5:
      cpu->X = 0; /* wrap within the first race */
      break;
    case 0x03F201:
      SetWord(0x0C0D, 0x19);
      break;
    case 0x03EE0B:
      if (cpu->A == Word(0x0C0B)) return GoTo(pc, 0xEE0D);
      break;
    case 0x03EE3B:
    case 0x03EEC1:
      SetWord(0x0C3B, kNothing);
      SetWord(0x0C3D, kNothing);
      break;
    case 0x03EA98:
      if (Word(0x0C11) == 5 && (cpu->_flag_C || Word(0x0C0B) == kNothing)) {
        int race, level;
        const int demon = PascalFusion_Redraw(Word(0x0BED), Word(0x0BEF), Word(0x0ED8), &race, &level);
        SetWord(0x0C0B, demon);
        SetWord(0x0C0D, race);
        SetWord(0x0C0F, level);
        return GoTo(pc, 0xEA9D);
      }
      break;
  }
  return 0;
}
