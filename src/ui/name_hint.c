#include "ui/name_hint.h"

#include "common_rtl.h"
#include "remaster/book.h"

bool PascalNameHint_Read(PascalNameHint *out) {
  enum { kBank = 0x1900, kAddress = 0x190C, kFirst = 0x02D59F, kEnd = 0x02E230, kPageOfLetters = 0x0990 };
  bool typing = false;
  for (int task = 0; task < 3; task++) {
    const int at = kAddress + 2 * task, waits = g_ram[at] | g_ram[at + 1] << 8 | g_ram[kBank + task] << 16;
    typing |= waits >= kFirst && waits < kEnd;
  }
  if (!typing) return false;
  *out = (PascalNameHint){PascalBook_UpperName(), !(g_ram[kPageOfLetters] & 1)};
  return true;
}
