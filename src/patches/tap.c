#include "patches/tap.h"

#include "game_rtl.h"
#include "remaster/page.h"

enum { kUp = 0x0800, kDown = 0x0400, kLeft = 0x0200, kRight = 0x0100 };
enum { kHold = 3, kLeastRest = 3, kLongestRest = 24, kMostFailures = 2, kMostPresses = 60 };

typedef struct Cursor { int buttons, chosen, line, first, last; } Cursor;

static Cursor s_seen = {0, -1, -1, 0, 0};
static struct {
  bool on, confirm, last; /* last: the button that is down is the one that confirms */
  PascalTap goal;
  Cursor before;          /* the button was pressed */
  uint16_t button;
  int held, rest, failures, presses;
} s_tap;

void PascalTap_See(const PascalPage *page) {
  s_seen = (Cursor){page->buttons, page->chosen, page->cursor_line, page->cursor_first, page->cursor_last};
}

static bool InColumns(const PascalTap *t) {
  return t->first < 0 || (t->first <= s_seen.last && t->last >= s_seen.first);
}

bool PascalTap_IsChosen(PascalTap tap) {
  if (tap.kind == kPascalTap_Button) return s_seen.chosen == tap.index;
  return tap.kind == kPascalTap_Row && s_seen.line == tap.index && InColumns(&tap);
}

bool PascalTap_Active(void) { return s_tap.on; }

void PascalTap_Start(PascalTap tap, bool confirm) {
  s_tap.on = tap.kind > kPascalTap_Own;
  s_tap.confirm = confirm, s_tap.last = false, s_tap.goal = tap, s_tap.before = s_seen;
  s_tap.held = s_tap.rest = s_tap.failures = s_tap.presses = 0;
}

static bool Moved(void) {
  return s_seen.chosen != s_tap.before.chosen || s_seen.line != s_tap.before.line ||
      s_seen.first != s_tap.before.first || s_seen.buttons != s_tap.before.buttons;
}

/* What brings the cursor closer, or 0 if it is there or cannot get any closer. */
static uint16_t Next(void) {
  const PascalTap *t = &s_tap.goal;
  const int at = t->kind == kPascalTap_Button ? s_seen.chosen : s_seen.line;
  if (at != t->index) return at < t->index ? kDown : kUp;
  if (InColumns(t) || s_tap.failures) return 0;
  return t->first > s_seen.last ? kRight : kLeft;
}

static uint16_t Press(uint16_t button, bool last) {
  s_tap.button = button, s_tap.last = last, s_tap.before = s_seen;
  s_tap.held = 1, s_tap.rest = 0;
  s_tap.on = ++s_tap.presses < kMostPresses;
  return button;
}

uint16_t PascalTap_Buttons(uint16_t pressed) {
  if (!s_tap.on) return pressed;
  if (pressed) return s_tap.on = false, pressed;
  if (s_tap.held && s_tap.held < kHold) return s_tap.held++, s_tap.button;
  if (s_tap.held && s_tap.last) return s_tap.on = false, 0;
  if (s_tap.held) {
    if (++s_tap.rest < kLeastRest || (!Moved() && s_tap.rest < kLongestRest)) return 0;
    s_tap.failures = Moved() ? 0 : s_tap.failures + 1;
  }
  if (s_tap.goal.kind == kPascalTap_Press) {
    /* In the middle of a step the game does not open its menu: that is tried again. */
    const bool again = s_tap.goal.index == kPascalPress_A;
    if (s_tap.presses && (Moved() || s_tap.failures > kMostFailures)) return s_tap.on = false, 0;
    return Press((uint16_t)s_tap.goal.index, !again);
  }
  /* The menu has gone, or the cursor does not go there. */
  const bool there = s_tap.goal.kind == kPascalTap_Button ? s_tap.goal.index < s_seen.buttons && s_seen.chosen >= 0
      : s_seen.line >= 0;
  const uint16_t next = there ? Next() : 0;
  if (!there || (next && s_tap.failures >= kMostFailures)) return s_tap.on = false, 0;
  if (next) return Press(next, false);
  if (s_tap.confirm) return Press(kPascalPress_A, true);
  return s_tap.on = false, 0;
}

void PascalTap_Forget(void) {
  s_seen = (Cursor){0, -1, -1, 0, 0};
  memset(&s_tap, 0, sizeof(s_tap));
}

void PascalTap_Rollback(PascalRollback *r) {
  typedef struct Saved {
    Cursor seen, before;
    int kind, index, first, last;
    int held, rest, failures, presses;
    uint16_t button;
    uint8_t on, confirm, is_last, spare;
  } Saved;
  Saved s = {
    s_seen, s_tap.before,
    (int)s_tap.goal.kind, s_tap.goal.index, s_tap.goal.first, s_tap.goal.last,
    s_tap.held, s_tap.rest, s_tap.failures, s_tap.presses,
    s_tap.button, s_tap.on, s_tap.confirm, s_tap.last, 0
  };
  PascalRollback_Move(r, &s, sizeof(s));
  if (r->in && r->ok) {
    s_seen = s.seen;
    s_tap.before = s.before;
    s_tap.goal = (PascalTap){(PascalTapKind)s.kind, s.index, s.first, s.last};
    s_tap.held = s.held, s_tap.rest = s.rest, s_tap.failures = s.failures, s_tap.presses = s.presses;
    s_tap.button = s.button;
    s_tap.on = s.on != 0, s_tap.confirm = s.confirm != 0, s_tap.last = s.is_last != 0;
  }
}
