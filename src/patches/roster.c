#include "patches/roster.h"

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game_rtl.h"
#include "snes/interp_bridge.h"

/* WRAM offsets. The menu runs in the second of the game's tasks. */
enum {
  kTaskBank = 0x1901, kTaskAddress = 0x190E, kTaskStack = 0x1916, kStackBase = 0x1EFF,
  kFrameDone = 0x0F7E, kInterrupts = 0x0F00, kBefore = 0x0F2F,
  kRecords = 0x1000, kRecordSize = 0x60, kRecordCount = 16, kDemons = 0x180, kParty = 0x0700,
  kList = 0x06A0, kKept = 0x06DE, /* the list's last word, which it is too short to use */
  kPage = 0x0688, kCount = 0x068A, kRow = 0x06E1, kChosen = 0x0715, kPoints = 0x0578,
  kCursor = 0x09F3, kLeaves = 0x09F8,
  kSoundPlace = 0x0F83, kSounds = 0x0F84,
};
enum { kRows = 6, kPages = 3, kNobody = 0xFFFF };
enum { kButtonL = 0x20, kButtonR = 0x10, kButtonB = 0x8000 };

/* Where the game is. */
enum {
  kStatus = 0x8347, kStatusEnd = 0x83E5, /* the menu's routine, in bank 1 */
  kAtMessage = 0x8379, kAtList = 0x837D, kAtPage = 0x83A4, /* what it has called returns there */
  kDrawing = 0x83E8, kDrawn = 0x844B,    /* somebody's page, up to where people and demons part */
  kOnPage = 0x8452,
  kWait_Choice = 0x02C90C, kWait_Page = 0x018C83,
  kFrameWait = 0x0081FC, kRefresh = 0x0082F8,
};

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }
static void SetWord(int at, int value) {
  g_ram[at] = (uint8_t)value;
  g_ram[at + 1] = (uint8_t)(value >> 8);
}

typedef struct Place {
  int menu;   /* where in the menu's routine, or 0 if the game is not in it */
  int page;   /* where in the one that shows somebody */
  int waits;
} Place;

static Place Where(void) {
  Place at = {0};
  at.waits = Word(kTaskAddress) | g_ram[kTaskBank] << 16;
  for (int s = Word(kTaskStack) + 1; s > 0x1E80 && s + 2 <= kStackBase; s++) {
    if (g_ram[s + 2] != 1 || Word(s) < kStatus || Word(s) >= kStatusEnd) continue;
    at.menu = Word(s);
    /* Below it are the flags and the next return address, of two bytes or three. */
    if (at.menu == kAtPage) at.page = g_ram[s - 2] == 1 ? Word(s - 4) : Word(s - 3);
    break;
  }
  return at;
}

static bool Choosing(const Place *at) { return at->menu == kAtList && at->waits == kWait_Choice; }
static bool Viewing(const Place *at) { return at->page == kOnPage && at->waits == kWait_Page && !Word(kPoints); }
static bool Busy(const Place *at) { return at->menu && !Choosing(at) && at->page != kOnPage; }

/* The party in its order, a gap up to the next page, and the others. Returns the length, or 0 to leave the list as the
 * game has it. */
static int Order(uint16_t list[kRows * kPages]) {
  bool listed[kRecordCount] = {false};
  int count = 0;
  for (int i = 0; i < kRows * kPages; i++) list[i] = kNobody;
  for (int i = 0; i < kRows; i++) {
    const int record = Word(kParty + 2 * i), number = record / kRecordSize;
    if (record >= kRecordCount * kRecordSize || record % kRecordSize || listed[number] ||
        !(g_ram[kRecords + record + 1] & 0x80)) continue;
    listed[number] = true;
    list[count++] = (uint16_t)record;
  }
  if (!count) return 0;
  const int party = count;
  count = kRows;
  for (int i = 0; i < kRecordCount; i++) {
    if (listed[i] || !(g_ram[kRecords + i * kRecordSize + 1] & 0x80)) continue;
    if (count == kRows * kPages) return 0;
    list[count++] = (uint16_t)(i * kRecordSize);
  }
  return count == kRows ? party : count;
}

static int PlaceOf(const uint16_t *list, int record) {
  for (int i = 0; i < kRows * kPages; i++) if (list[i] == record) return i;
  return -1;
}

static int s_last = -1; /* whose page was open last, while the menu is */

/* Once in each of the game's frames, after its tasks. */
static void Follow(const Place *at) {
  uint16_t list[kRows * kPages];
  if (!at->menu) s_last = -1;
  if (at->menu == kAtMessage) {
    const int count = Order(list), last = count ? PlaceOf(list, s_last) : -1;
    if (count) {
      for (int i = 0; i < kRows * kPages; i++) SetWord(kList + 2 * i, list[i]);
      SetWord(kCount, count);
    }
    if (last >= 0) SetWord(kPage, last / kRows), SetWord(kRow, last % kRows);
  }
  /* Going up from the reserves the game takes the party to be six. */
  if (at->menu == kAtList && !Choosing(at)) {
    int rows = 0;
    while (rows < kRows && Word(kList + 2 * (Word(kPage) % kPages * kRows + rows)) != kNobody) rows++;
    if (rows && Word(kRow) >= rows) SetWord(kRow, rows - 1);
  }
  /* The game has a page for people and one for demons, and leaves each its own way. Here there is only one: it draws
   * the hero's below, which nobody sees. */
  if (at->page >= kDrawing && at->page < kDrawn && Word(kChosen) >= kDemons)
    SetWord(kKept, Word(kChosen)), SetWord(kChosen, 0);
  if (!Viewing(at)) return;
  if (Word(kKept) < kRecordCount * kRecordSize) SetWord(kChosen, Word(kKept)), SetWord(kKept, kNobody);
  s_last = Word(kChosen);
}

/* The refresh routine writes to the video memory, which is closed while the beam draws. */
extern bool (*g_ppu_beam_hook)(uint16_t adr, uint16_t *h_clock, uint16_t *v);
static bool (*s_beam)(uint16_t adr, uint16_t *h_clock, uint16_t *v);
static bool InBlank(uint16_t adr, uint16_t *h_clock, uint16_t *v) {
  enum { kLine = 241 };
  (void)adr;
  *h_clock = 0, *v = kLine;
  return true;
}
static void EndRefresh(void) {
  if (g_ppu_beam_hook == InBlank) g_ppu_beam_hook = s_beam;
}

/* $00:81FC, where the game waits for the vertical blank. While it only gets from one screen to the next it need not: it
 * goes through its refresh routine at once and on to its next frame, as often as this frame has time for. */
static void OnFrameWait(CpuState *cpu, uint32_t pc24) {
  (void)pc24;
  EndRefresh();
  if (g_ram[kFrameDone]) return;
  const Place at = Where();
  Follow(&at);
  if (!Busy(&at) || !(g_ram[kInterrupts] & 0x80)) return;
  cpu_push_interrupt_frame_at(cpu, kFrameWait);
  interp_bridge_pre_opcode_redirect(kRefresh);
  s_beam = g_ppu_beam_hook;
  g_ppu_beam_hook = InBlank;
}

void PascalRoster_BeforeFrame(void) {
  static bool on;
  EndRefresh();
  if (on == g_pascal_config.remaster) return;
  on = g_pascal_config.remaster;
  if (on) interp_bridge_add_pre_opcode_hook(kFrameWait, OnFrameWait);
  else interp_bridge_remove_pre_opcode_hook(kFrameWait, OnFrameWait);
}

bool PascalRoster_WantsButtons(void) { return g_pascal_config.remaster && Where().menu; }

/* As the game itself does it. */
static void Sound(CpuState *cpu, int number) {
  enum { kPorts = 0x2140 };
  const int port = g_ram[kSoundPlace] & 3;
  if (cpu_read8(cpu, 0, kPorts + 1)) return; /* the last one has not been taken yet */
  g_ram[kSounds + port] = (uint8_t)number;
  cpu_write8(cpu, 0, (uint16_t)(kPorts + port), (uint8_t)number);
  g_ram[kSoundPlace] = (uint8_t)((port + 1) & 3);
}

bool PascalRoster_Viewing(PascalViewing *v) {
  uint16_t list[kRows * kPages], close[kRows * kPages];
  const Place at = Where();
  if (!g_pascal_config.remaster || !Viewing(&at) || !Order(list)) return false;
  *v = (PascalViewing){-1};
  for (int i = 0; i < kRows * kPages; i++) {
    if (list[i] == kNobody) continue;
    if (list[i] == Word(kChosen)) v->place = v->count, v->reserve = i >= kRows;
    close[v->count++] = list[i];
  }
  if (v->place < 0) return false;
  v->party = list[kRows] != kNobody && !v->reserve;
  v->previous = close[(v->place + v->count - 1) % v->count];
  v->next = close[(v->place + 1) % v->count];
  return true;
}

bool PascalRoster_List(int *page, int *pages) {
  const Place at = Where();
  if (!g_pascal_config.remaster || at.menu != kAtList) return false;
  *page = Word(kPage), *pages = (Word(kCount) + kRows - 1) / kRows;
  return *page < *pages;
}

bool PascalRoster_Busy(void) {
  const Place at = Where();
  return g_pascal_config.remaster && Busy(&at);
}

/* On somebody's page the game forgets every few frames what is held, so that it counts as pressed again. This keeps it
 * in the word that a record was in, where it cannot be taken for one. */
enum { kNoArrows = 0xF0F0, kIsButtons = 0x8000 };
static int WasHeld(void) {
  const int kept = Word(kKept);
  return kept & kIsButtons ? (kept & 0xF0) << 8 | (kept & 0x0F) << 4 : 0;
}
static void KeepHeld(int buttons) { SetWord(kKept, kIsButtons | (buttons >> 8 & 0xF0) | (buttons >> 4 & 0x0F)); }

uint16_t PascalRoster_Buttons(CpuState *cpu, uint16_t buttons) {
  const Place at = Where();
  /* What was held before is not new: with it a button can be kept from the game, or given to it. */
  int fresh = buttons & ~Word(kBefore), page, pages;
  PascalViewing v;
  if (Choosing(&at)) {
    if (!(fresh & (kButtonL | kButtonR)) || !PascalRoster_List(&page, &pages) || pages < 2) return buttons;
    g_ram[kLeaves] = 1; /* as if the cursor had left the list, below or above */
    g_ram[kCursor] = fresh & kButtonR ? 0 : 0xFF;
    return buttons;
  }
  if (!PascalRoster_Viewing(&v)) return buttons;
  const int held = WasHeld() & buttons;
  fresh &= ~held;
  KeepHeld(buttons);
  if (fresh & (kButtonL | kButtonR) && v.count > 1) {
    SetWord(kChosen, fresh & kButtonR ? v.next : v.previous);
    Sound(cpu, 1);
  }
  SetWord(kBefore, Word(kBefore) | held | (buttons & (kButtonL | kButtonR)));
  if (Word(kChosen) < kDemons) return buttons;
  /* A demon has nothing to choose: every button but the arrows goes back. */
  if (!(fresh & kNoArrows & ~(kButtonL | kButtonR))) {
    SetWord(kBefore, Word(kBefore) | buttons);
    return buttons;
  }
  SetWord(kBefore, 0);
  return kButtonB;
}

void PascalRoster_Forget(void) { s_last = -1; }

void PascalRoster_Rollback(PascalRollback *r) {
  PascalRollback_Move(r, &s_last, sizeof(s_last));
}
