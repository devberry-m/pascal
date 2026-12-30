#include "remaster/page.h"

#include <string.h>

#include "common_rtl.h"
#include "patches/roster.h"
#include "snes/ppu.h"

/* Tiles of the game's font and frames. */
enum {
  kDigit = 0x01, kCapital = 0x0B, kDots = 0x93, kArrow = 0xAB, kNumberSign = 0xA0, kYen = 0x5B, kMacca = 0x5C,
  kCorner = 0xD8, kAcross = 0xD9, kDown = 0xDA, kTile = 0x3FF, kUpsideDown = 0x8000,
};
enum { kColumns = kPascalColumns, kPartyHeading = 1, kPartyFirst = 3, kWindowPalette = 0, kButton = 4,
      kButtonChosen = 6 };
/* The parts of the view that hold the panel with the moon and the buttons. */
enum { kPanelRight = 9, kPanelBottom = 11, kButtonsLeft = 24, kViewBottom = 13 };
enum { kSign = 0x0E00 }; /* the number of the sign being typed over a door */

/* Where the game's tasks sleep while the player chooses: in a list, in a menu, among the party or the enemies. */
enum { kWait_List = 0x02C90C, kWait_Menu = 0x00902F, kWait_Target = 0x01C067 };
static bool WaitsAt(int where) {
  enum { kBank = 0x1900, kAddress = 0x190C };
  for (int task = 0; task < 3; task++) {
    const int at = kAddress + 2 * task;
    if ((g_ram[at] | g_ram[at + 1] << 8 | g_ram[kBank + task] << 16) == where) return true;
  }
  return false;
}

static PascalPage s_page;
static PascalTextLayer s_text, s_party, s_list;
static bool s_english;
static int s_files_chosen;
static char s_what_heading[768];
static bool s_what_has_heading;
static int s_what_lines, s_what_since;
static unsigned s_what_version;

static void CopyPiece(PascalPiece *dst, const PascalPiece *src) {
  *dst = *src;
  if (src->text == src->latin) dst->text = dst->latin;
}

static void RebasePiece(PascalPiece *p, const PascalPiece *src, const PascalTextLayer *const from[3],
                        const PascalTextLayer to[3]) {
  if (src->text == src->latin) p->text = p->latin;
  for (int i = 0; i < 3; i++) {
    const char *f0 = (const char *)from[i], *f1 = f0 + sizeof(*from[i]);
    if (p->cells && (const char *)p->cells >= f0 && (const char *)p->cells < f1)
      p->cells = (const uint16_t *)((const char *)&to[i] + ((const char *)p->cells - f0));
    if (p->text && p->text >= f0 && p->text < f1)
      p->text = (const char *)&to[i] + (p->text - f0);
  }
}

static void RebaseLine(PascalLine *dst, const PascalLine *src, const PascalTextLayer *const from[3],
                       const PascalTextLayer to[3]) {
  for (int i = 0; i < 3; i++) {
    const char *f0 = (const char *)from[i], *f1 = f0 + sizeof(*from[i]);
    if (dst->message && (const char *)dst->message >= f0 && (const char *)dst->message < f1)
      dst->message = (const PascalLabel *)((const char *)&to[i] + ((const char *)dst->message - f0));
  }
  for (int k = 0; k < dst->count && k < kPascalPieces; k++) RebasePiece(&dst->piece[k], &src->piece[k], from, to);
}

void PascalPage_Copy(PascalPage *dst, PascalTextLayer layers_copy[3], const PascalPage *src) {
  const PascalTextLayer *const from[3] = {&s_text, &s_party, &s_list};
  layers_copy[0] = s_text;
  layers_copy[1] = s_party;
  layers_copy[2] = s_list;
  *dst = *src;
  for (int i = 0; i < dst->lines && i < kPascalLines; i++) RebaseLine(&dst->line[i], &src->line[i], from, layers_copy);
  for (int i = 0; i < dst->sheet_lines && i < kPascalLines; i++)
    RebaseLine(&dst->sheet[i], &src->sheet[i], from, layers_copy);
  for (int i = 0; i < dst->buttons && i < kPascalButtons; i++)
    RebasePiece(&dst->button[i], &src->button[i], from, layers_copy);
  for (int i = 0; i < dst->signs && i < kPascalSigns; i++)
    RebasePiece(&dst->sign[i], &src->sign[i], from, layers_copy);
  for (int i = 0; i < kPascalMembers; i++) {
    RebasePiece(&dst->member[i].name, &src->member[i].name, from, layers_copy);
    RebasePiece(&dst->member[i].status, &src->member[i].status, from, layers_copy);
  }
  for (int f = 0; f < kPascalFiles; f++) {
    RebasePiece(&dst->file[f].place, &src->file[f].place, from, layers_copy);
    for (int k = 0; k < dst->file[f].people && k < kPascalPeople; k++)
      RebasePiece(&dst->file[f].person[k], &src->file[f].person[k], from, layers_copy);
  }
}

void PascalPage_Forget(void) {
  s_files_chosen = 0;
  s_what_heading[0] = 0;
  s_what_has_heading = false;
  s_what_lines = s_what_since = 0;
  s_what_version = 0;
}

static char Letter(int tile) {
  static const struct { uint8_t tile; char letter; } kSigns[] = {
    {0x5A, '-'}, {0x94, '!'}, {0x95, '?'}, {0x96, '&'}, {0x97, '>'}, {0x98, '/'}, {0x99, '\''}, {0x9A, ':'},
        {0x9B, '.'},
    {0x9C, '_'}, {0xA0, '#'}, {kDots, '.'}, {0x01, '0'}};
  if (tile >= kDigit && tile < kDigit + 10) return (char)('0' + tile - kDigit);
  if (tile >= kCapital && tile < kCapital + 26) return (char)('A' + tile - kCapital);
  for (int i = 0; i < (int)(sizeof(kSigns) / sizeof(*kSigns)); i++)
    if (kSigns[i].tile == tile) return kSigns[i].letter;
  return 0;
}

/* The writing over the view uses letters of its own, without a dark ground. They have the
 * shapes of the others, which tells what they are. */
static char LetterByShape(const PascalTextLayer *l, int tile) {
  enum { kLast = 0xA0, kWords = 8 };
  const uint16_t *vram = g_ppu->vram;
  uint8_t shape[kWords], any = 0;
  for (int i = 0; i < kWords; i++) {
    const uint16_t word = vram[(l->tiles + tile * kWords + i) & 0x7FFF];
    any |= shape[i] = word & word >> 8 & 0xFF;
  }
  for (int t = kDigit; t <= kLast && any; t++) {
    if (!Letter(t)) continue;
    int i = 0;
    for (; i < kWords; i++) {
      const uint16_t word = vram[(l->tiles + t * kWords + i) & 0x7FFF];
      if ((word & word >> 8 & 0xFF) != shape[i]) break;
    }
    if (i == kWords) return Letter(t);
  }
  return 0;
}

static bool IsDigit(uint16_t cell) { return cell >= kDigit && cell < kDigit + 10; }

/* The colour of a tile's ink: the last of its palette. */
static uint32_t Ink(const PascalTextLayer *l, int layer, int row, int column) {
  const int palette = l->map[row * 32 + column] >> 10 & 7;
  const int color = (PPU_mode(g_ppu) == 0 ? layer * 32 : 0) + palette * 4 + 3;
  const uint16_t c = g_ppu->cgram[color & 255];
  return 0xFF000000u | (uint32_t)(c & 31) * 255 / 31 << 16 | (uint32_t)(c >> 5 & 31) * 255 / 31 << 8 |
         (uint32_t)(c >> 10 & 31) * 255 / 31;
}

/* A sign of money by itself or before a sum, and not the first letter of a name such as that of the wad of yen. */
static bool IsMoney(const PascalTextRow *row, int at, int end) {
  if (row->cells[at] != kYen && row->cells[at] != kMacca) return false;
  return at + 1 >= end || row->cells[at + 1] == kPascalBlank || IsDigit(row->cells[at + 1]);
}

static int Palette(const PascalTextLayer *l, int row, int column) { return l->map[row * 32 + column] >> 10 & 7; }

/* The run of characters from `first`, which ends at two empty columns, or where figures meet letters
 * after an empty one. */
static void MakePiece(const PascalTextLayer *l, int layer, const PascalTextRow *row, int first, int end,
                      PascalPiece *p) {
  memset(p, 0, sizeof(*p));
  p->first = first;
  p->cells = row->cells;
  p->color = Ink(l, layer, row->map_row, first);
  p->chosen = Palette(l, row->map_row, first) >= kButtonChosen; /* or the same on a black ground */
  bool latin = true, number = true;
  int last = first;
  for (int i = first; i < end; i++) {
    if (row->cells[i] == kPascalBlank) {
      if (i + 1 >= end || row->cells[i + 1] == kPascalBlank) break;
      if (number || IsDigit(row->cells[i + 1]) || row->cells[i + 1] == kDots) break;
      continue;
    }
    if (i > first && IsMoney(row, i, end)) break;
    last = i;
    if (!Letter(row->cells[i])) latin = false;
    if (!IsDigit(row->cells[i]) && row->cells[i] != 0x98) number = false;
  }
  p->last = last;
  if (IsMoney(row, first, end)) {
    p->last = first, latin = false;
    p->text = row->cells[first] == kYen ? "\xC2\xA5" : "Macca";
  }
  p->figures = number;
  if (!latin) return;
  for (int i = first; i <= p->last; i++) p->latin[i - first] = row->cells[i] == kPascalBlank ? ' '
      : Letter(row->cells[i]);
  p->text = p->latin;
}

/* One line of text between two columns, as pieces: the names found in it, and what is left. */
static void ReadLine(const PascalTextLayer *l, int layer, int index, int left, int right, PascalLine *out) {
  const PascalTextRow *row = &l->rows[index];
  memset(out, 0, sizeof(*out));
  out->row = row->map_row;
  out->y = PascalTextLayer_RowTop(l, row->map_row, kPascalFieldHeight);
  for (int i = 0; i < l->labels; i++) {
    const PascalLabel *label = &l->label[i];
    if (!label->dialogue || index < label->row || index >= label->row + label->rows) continue;
    if (label->row == index) out->message = label;
    else out->covered = true;
    if (label->rows > 1) return;
    left = label->last + 1; /* a sum of money may stand behind it */
    break;
  }
  for (int column = left; column <= right && out->count < kPascalPieces;) {
    if (row->cells[column] == kPascalBlank) {
      column++;
      continue;
    }
    PascalPiece *p = &out->piece[out->count++];
    int end = right + 1;
    const PascalLabel *found = NULL;
    for (int i = 0; i < l->labels; i++) {
      const PascalLabel *label = &l->label[i];
      if (label->dialogue || label->row != index || label->last < column) continue;
      if (label->first <= column) found = label;
      else if (label->first < end) end = label->first;
    }
    MakePiece(l, layer, row, column, end, p);
    if (found) {
      p->last = found->last;
      if (s_english) p->text = found->english, p->brief = found->brief;
      p->name = true, p->figures = false;
      p->thing = found->thing, p->number = found->number;
    }
    column = p->last + 1;
  }
}

/* A window's frame, from its upper left corner. False if there is none here. */
static bool FindFrame(const PascalTextLayer *l, int row, int column, int *bottom, int *right) {
  const uint16_t *map = l->map;
#define TILE(r, c) (map[(r) * 32 + (c)] & kTile)
  if (TILE(row, column) != kCorner || column + 1 >= 32 || TILE(row, column + 1) != kAcross) return false;
  if (row + 1 >= 32 || TILE(row + 1, column) != kDown) return false;
  int c = column + 1, r = row + 1;
  while (c + 1 < 32 && (TILE(row, c + 1) == kAcross || TILE(row, c + 1) == kCorner)) c++;
  while (r + 1 < 32 && TILE(r, column) == kDown) r++;
#undef TILE
  *right = c;
  *bottom = r;
  return true;
}

static void ReadWindows(PascalPage *page) {
  const PascalTextLayer *l = &s_text;
  int next_row = 0;
  for (int row = 0; row < 31; row++)
    for (int column = 0; column < 31; column++) {
      int bottom, right;
      if (!FindFrame(l, row, column, &bottom, &right)) continue;
      if (PascalTextLayer_RowTop(l, row, kPascalFieldHeight) < 0 &&
          PascalTextLayer_RowTop(l, row + 1, kPascalFieldHeight) < 0) continue;
      if (!page->windows || column + 1 < page->left) page->left = column + 1;
      if (!page->windows || right - 1 > page->right) page->right = right - 1;
      if (page->windows < kPascalWindows) page->window[page->windows] = (PascalWindow){column, row, right, bottom};
      page->windows++;
      for (int i = 0; i < l->count && page->lines < kPascalLines; i++) {
        const int at = l->rows[i].map_row;
        if (at <= row || at >= bottom || at < next_row) continue;
        PascalLine *line = &page->line[page->lines];
        ReadLine(l, kPascalText, i, column + 1, right - 1, line);
        if (line->y < 0 || line->y > kPascalFieldHeight - 8) continue;
        if (line->count || line->message || line->covered) page->lines++;
        next_row = at + 1;
      }
      column = right;
    }
  if (page->windows)
    for (int row = 1; row < 31; row++)
      for (int column = page->left; column <= page->right; column++) {
        const uint16_t cell = l->map[row * 32 + column];
        if ((cell & kTile) != kArrow || PascalTextLayer_RowTop(l, row, kPascalFieldHeight) < 0) continue;
        if (cell & kUpsideDown) page->more_above = true;
        else page->more_below = true;
      }
  if (WaitsAt(kWait_List)) return;
  /* No list, so the arrow asks for a button. */
  page->waiting = page->more_below, page->more_above = page->more_below = false;
}

/* The buttons at the right of the view and other writing over it. */
static void ReadView(PascalPage *page) {
  const PascalTextLayer *l = &s_text;
  page->chosen = -1;
  for (int i = 0; i < l->count; i++) {
    const PascalTextRow *row = &l->rows[i];
    if (row->map_row >= kViewBottom) break;
    bool inside = false; /* of a window */
    for (int k = 0; k < page->lines; k++) inside |= page->line[k].row == row->map_row;
    if (inside) continue;
    int column = 0;
    while (column < kColumns && row->cells[column] == kPascalBlank) column++;
    const int palette = column < kColumns ? Palette(l, row->map_row, column) : 0;
    if (column >= kButtonsLeft && (palette == kButton || palette == kButtonChosen) && page->buttons < kPascalButtons) {
      PascalPiece *p = &page->button[page->buttons];
      MakePiece(l, kPascalText, row, column, kColumns - 1, p);
      for (int k = column; k < kColumns - 1; k++) /* "N O" is one word */
        if (row->cells[k] != kPascalBlank) p->last = k;
      int n = 0;
      for (int k = column; k <= p->last; k++)
        if (Letter(row->cells[k])) p->latin[n++] = Letter(row->cells[k]);
      p->latin[n] = 0;
      p->text = p->latin;
      if (palette == kButtonChosen) page->chosen = page->buttons;
      page->buttons++;
      continue;
    }
  }
  for (int row = 1; row < kViewBottom; row++) {
    if (PascalTextLayer_RowTop(l, row, kPascalFieldHeight) < 0) continue;
    for (int column = row <= kPanelBottom ? kPanelRight + 1 : 2; column < kColumns - 2 &&
         page->signs < kPascalSigns; column++) {
      if (!LetterByShape(l, l->map[row * 32 + column] & kTile) || Letter(l->map[row * 32 + column] & kTile)) continue;
      PascalPiece *p = &page->sign[page->signs++];
      p->first = column;
      int n = 0, blanks = 0;
      for (; column < kColumns - 2 && blanks < 2; column++) {
        const char letter = LetterByShape(l, l->map[row * 32 + column] & kTile);
        blanks = letter ? 0 : blanks + 1;
        const bool cursor = letter == '_'; /* it blinks behind the last letter */
        if (letter && !cursor) p->last = column;
        p->latin[n++] = letter && !cursor ? letter : ' ';
      }
      while (n && p->latin[n - 1] == ' ') n--;
      p->latin[n] = 0;
      p->text = p->latin;
      char sign[sizeof(p->latin)];
      if (s_english && PascalScript_Sign(p->latin, g_ram[kSign], sign, sizeof(sign))) strcpy(p->latin, sign);
      if (!n) page->signs--;
    }
  }
}

static int Number(const PascalTextRow *row, int first, int last) {
  int value = -1;
  for (int i = first; i <= last; i++)
    if (IsDigit(row->cells[i])) value = (value < 0 ? 0 : value) * 10 + row->cells[i] - kDigit;
  return value;
}

static void ReadParty(PascalPage *page, bool shown) {
  enum { kName = 4, kNameEnd = 12, kHp = 13, kMostHp = 17, kMp = 21, kStatus = 25, kStatusEnd = 30 };
  const PascalTextLayer *l = &s_party;
  page->party = shown && (l->map[kPartyHeading * 32 + 1] & kTile) == kNumberSign;
  if (!page->party) {
    for (int i = 0; i < l->count && page->sheet_lines < kPascalLines; i++) {
      PascalLine *line = &page->sheet[page->sheet_lines];
      ReadLine(l, kPascalParty, i, 1, kColumns - 2, line);
      if (line->count && line->y >= 0) page->sheet_lines++;
    }
    page->party_covered = page->sheet_lines == 1 && page->sheet[0].count > 2 &&
                          page->sheet[0].piece[0].cells[page->sheet[0].piece[0].first] == kNumberSign;
    return;
  }
  for (int i = 0; i < l->count; i++) {
    const PascalTextRow *row = &l->rows[i];
    const int place = (row->map_row - kPartyFirst) / 2;
    if (row->map_row < kPartyFirst || (row->map_row - kPartyFirst) % 2 || place >= kPascalMembers) continue;
    PascalMember *m = &page->member[place];
    PascalLine line;
    ReadLine(l, kPascalParty, i, kName, kNameEnd, &line);
    if (!line.count) continue;
    m->shown = true;
    m->line_y = line.y;
    CopyPiece(&m->name, &line.piece[0]);
    if (!m->name.name) m->name.text = NULL;
    m->hp = Number(row, kHp, kHp + 2);
    m->most_hp = Number(row, kMostHp, kMostHp + 2);
    m->mp = Number(row, kMp, kMp + 2);
    ReadLine(l, kPascalParty, i, kStatus, kStatusEnd, &line);
    if (line.count && line.piece[0].cells[line.piece[0].first] != kDots)
      CopyPiece(&m->status, &line.piece[0]);
  }
}

/* The game draws the bag and other lists over the left column, on a layer of their own. Below that
 * column it asks its questions. */
static void ReadStatus(PascalPage *page, bool loaded) {
  enum { kChosen = 0x0715, kLeft = 3, kRight = 14, kListFirst = 3, kListLast = 23, kAskFirst = 16, kDemons = 0x180 };
  PascalViewing viewing;
  page->record = g_ram[kChosen] | g_ram[kChosen + 1] << 8;
  if (PascalRoster_Viewing(&viewing)) return; /* what the game has below may be somebody else's */
  PascalTextLayer_Read(&s_list, kPascalFigures, kPascalFieldHeight, false, false, loaded);
  for (int i = 0; i < s_list.count && page->sheet_lines < kPascalLines; i++) {
    PascalLine *line = &page->sheet[page->sheet_lines];
    if (s_list.rows[i].map_row < kListFirst || s_list.rows[i].map_row > kListLast) continue;
    ReadLine(&s_list, kPascalFigures, i, kLeft, kRight, line);
    if (line->count) page->sheet_lines++;
  }
  for (int i = 0; i < s_text.count; i++) {
    const PascalTextRow *row = &s_text.rows[i];
    if (row->map_row < kAskFirst || row->map_row > kListLast || page->record >= kDemons ||
        page->lines >= kPascalLines) continue;
    ReadLine(&s_text, kPascalText, i, kLeft, kRight, &page->line[page->lines]);
    if (page->line[page->lines].count || page->line[page->lines].message) page->lines++;
  }
}

static PascalComing WhatFollows(void);

static bool WaitsForMenu(void) { return WaitsAt(kWait_Menu) || WaitsAt(kWait_Target); }

static bool IsChoiceLine(const PascalPage *page, int index) {
  if (page->line[index].message) return false;
  return !page->line[index].covered || WhatFollows() != kPascalComing_Nothing; /* some menus are one text */
}

/* Whose row the cursor's bar lies on. */
static void PlaceCursor(PascalPage *page, const PascalLayers *layers) {
  const int *c = layers->cursor, middle = (c[1] + c[3]) / 2;
  if (c[2] <= c[0]) return;
  page->cursor_first = c[0] / 8, page->cursor_last = (c[2] - 1) / 8;
  for (int i = 0; i < page->sheet_lines; i++)
    if (middle >= page->sheet[i].y - 4 && middle < page->sheet[i].y + 12) page->cursor_sheet = i;
  if (page->screen != kPascalScreen_Status && (page->waiting || WaitsForMenu())) return;
  const bool over_window = layers->pixels[kPascalText][middle < kPascalFieldHeight ? middle
                                                       : 0][(c[0] + c[2]) / 2 & 255] >> 24;
  for (int i = 0; i < page->lines && over_window; i++) {
    if (IsChoiceLine(page, i) && middle >= page->line[i].y - 4 && middle < page->line[i].y + 12) page->cursor_line = i;
  }
  for (int i = 0; i < kPascalMembers && !over_window; i++)
    if (page->member[i].shown && middle >= page->member[i].line_y - 3 && middle < page->member[i].line_y + 11)
      page->cursor_member = i;
}

/* "FILE 1" and "FILE 2", where only that page has them. */
enum { kFileRow = 6, kFileRows = 10, kFileColumn = 3 };
static bool HasFiles(const uint16_t *map) {
  static const uint8_t kFile[] = {0x10, 0x13, 0x16, 0x0F, 0xCF};
  for (int f = 0; f < kPascalFiles; f++) {
    const uint16_t *at = map + (kFileRow + f * kFileRows) * 32 + kFileColumn;
    for (int i = 0; i < (int)sizeof(kFile); i++) if ((at[i] & kTile) != kFile[i]) return false;
    if ((at[sizeof(kFile)] & kTile) != 2 + f) return false;
  }
  return true;
}

static void ReadFiles(PascalPage *page) {
  enum { kBox = 10, kBoxEnd = 28, kLevel = 21, kCursor = 0x09F3, kFileAsked = 0x0E02, kBank = 0x1900, kAddress = 0x190C,
         kWait_File = 0x0F88D9, kWait_Sure = 0x0F8A2B };
  PascalLine line;
  for (int i = 0; i < s_text.count; i++) {
    const int row = s_text.rows[i].map_row, f = row < kFileRow ? -1 : row < kFileRow + kFileRows ? 0 : 1;
    if (f < 0) {
      if (page->lines) continue;
      ReadLine(&s_text, kPascalText, i, 2, kBoxEnd, &page->line[0]);
      page->lines = page->line[0].message || page->line[0].count;
      continue;
    }
    PascalFile *file = &page->file[f];
    if (row == kFileRow + f * kFileRows) {
      ReadLine(&s_text, kPascalText, i, kBox, kBoxEnd, &line);
      for (int k = 0; k < line.count; k++) if (line.piece[k].name) CopyPiece(&file->place, &line.piece[k]);
      continue;
    }
    ReadLine(&s_text, kPascalText, i, kBox + 1, kLevel, &line);
    if (line.count && !strcmp(line.piece[0].latin, "NO DATA")) file->no_data = true;
    else if (line.count && file->people < kPascalPeople) CopyPiece(&file->person[file->people++], &line.piece[0]);
  }
  page->file_answer = -1;
  for (int task = 0; task < 3; task++) {
    const int at = kAddress + 2 * task, wait = g_ram[at] | g_ram[at + 1] << 8 | g_ram[kBank + task] << 16;
    if (wait == kWait_File) s_files_chosen = g_ram[kCursor] & 1;
    if (wait == kWait_Sure) s_files_chosen = g_ram[kFileAsked] & 1, page->file_answer = g_ram[kCursor] & 1;
  }
  page->file_chosen = s_files_chosen;
}

/* The game writes somebody's figures line by line, for a third of a second. */
static bool WritesStatus(void) {
  enum { kBank = 0x1900, kAddress = 0x190C, kFirst = 0x018480, kEnd = 0x018F00 };
  for (int task = 0; task < 3; task++) {
    const int at = kAddress + 2 * task, waits = g_ram[at] | g_ram[at + 1] << 8 | g_ram[kBank + task] << 16;
    if (waits >= kFirst && waits < kEnd) return true;
  }
  return false;
}

enum { kFrame = 0x3C00 };
static bool UsualFrame(void) {
  enum { kFrameTile = 0xBF };
  return (PPU_bgTilemapAdr(g_ppu, kPascalText) & 0x7C00) == kFrame && (g_ppu->vram[kFrame] & kTile) == kFrameTile;
}

static PascalScreen WhichScreen(const PascalLayers *l) {
  enum { kInCity = 0x0404, kStrengthRow = 24, kStr = 0x36, kInt = 0x35 };
  if (!l->valid) return kPascalScreen_None;
  const bool usual = UsualFrame();
  if (l->shown & 1 << kPascalText && (PPU_bgTilemapAdr(g_ppu, kPascalText) & 0x7C00) == kFrame &&
      HasFiles(g_ppu->vram + kFrame)) return kPascalScreen_Files;
  if (!usual) return kPascalScreen_Other;
  if (g_ppu->vram[kFrame + kStrengthRow * 32 + 3] % 0x400 == kStr &&
      g_ppu->vram[kFrame + (kStrengthRow + 1) * 32 + 3] % 0x400 == kInt) return kPascalScreen_Status;
  if (WritesStatus() && !(l->shown & 1 << kPascalView)) return kPascalScreen_Status;
  if (!(l->shown & 1 << kPascalView)) return kPascalScreen_Other;
  if (l->shown & 1 << kPascalParty) return kPascalScreen_View;
  if (g_ram[kInCity]) return kPascalScreen_City;
  return l->shown & 1 << kPascalFigures ? kPascalScreen_Other : kPascalScreen_View; /* the lists of the fusion house */
}

/* The headings of the game's menus: nothing but a list ever follows them. */
static PascalComing WhatFollows(void) {
  enum { kText = 0x0A22, kGroup = 0x0A24, kBank = 0x0A26, kComputer = 0x00, kUseEquipDiscard = 0x04, kOnWhom = 0x08,
         kFirstCommand = 0x0A, kLastCommand = 0x0F, kSummon = 0x14, kSwitch = 0x18, kEquip = 0x24, kDiscard = 0x26,
         kUseOnWhom = 0x2B, kWhoseMagic = 0x3B, kWhichSpell = 0x3C };
  if (g_ram[kBank] != 3 || g_ram[kGroup] || g_ram[kText + 1]) return kPascalComing_Nothing;
  const int text = g_ram[kText];
  if (text == kUseEquipDiscard) return kPascalComing_Question;
  return text == kComputer || text == kOnWhom || (text >= kFirstCommand && text <= kLastCommand) ||
         (text >= kSummon && text <= kSwitch) || (text >= kEquip && text <= kDiscard) || text == kUseOnWhom ||
         text == kWhoseMagic || text == kWhichSpell ? kPascalComing_List : kPascalComing_Nothing;
}

/* Whether the game waits for a choice, in a list or among the party. */
static bool Chooses(void) { return WaitsAt(kWait_List) || WaitsForMenu(); }

static const char *LastHeading(const PascalPage *page) {
  for (int i = page->lines - 1; i >= 0; i--)
    if (page->line[i].message) return page->line[i].message->english;
  return NULL;
}

static bool HasListRows(const PascalPage *page) {
  for (int i = 0; i < page->lines; i++)
    if (!page->line[i].message && !page->line[i].covered) return true;
  return false;
}

static PascalComing WhatComes(PascalPage *page) {
  enum { kLeaves = 6, kLongest = 24 }; /* pictures; a list may also turn to a shorter page */
  const char *now = LastHeading(page);
  const PascalComing follows = page->windows ? WhatFollows() : kPascalComing_Nothing;
  const bool reset = s_what_version != PascalScript_Version();
  s_what_version = PascalScript_Version();
  if (!page->windows || reset || !now || !s_what_has_heading || strcmp(now, s_what_heading) != 0)
    s_what_has_heading = false, s_what_heading[0] = 0, s_what_lines = 0;
  if (!page->windows) return kPascalComing_Nothing;
  if (page->cursor_line >= 0) {
    if (follows && now) {
      snprintf(s_what_heading, sizeof(s_what_heading), "%s", now);
      s_what_has_heading = true;
    }
    if (page->lines >= s_what_lines || snes_frame_counter < s_what_since || snes_frame_counter - s_what_since > kLeaves)
      s_what_lines = page->lines, s_what_since = snes_frame_counter;
    else if (s_what_has_heading) page->cursor_line = -1; /* the window has lost lines, and the cursor goes next */
  } else if (s_what_has_heading && ((unsigned)(snes_frame_counter - s_what_since) > kLongest ||
                                    (page->buttons && !follows && !HasListRows(page)))) {
    s_what_has_heading = false, s_what_heading[0] = 0, s_what_lines = 0;
  }
  /* The bar of a list that has just gone lies over the party. A window that had it does not give it away. */
  if (s_what_has_heading || (follows && !Chooses())) page->cursor_member = -1;
  if (page->waiting || page->cursor_line >= 0 || page->cursor_member >= 0 || page->cursor_sheet >= 0)
    return kPascalComing_Nothing;
  return follows ? follows : s_what_has_heading ? kPascalComing_Rest : kPascalComing_Nothing;
}

enum { kStatusButton = 3 }; /* the last of the menu's four */
const PascalPage *PascalPage_Read(const PascalLayers *layers, bool english) {
  static int loaded = -1;
  if (loaded < 0) loaded = PascalScript_Load();
  PascalPage *page = &s_page;
  memset(page, 0, sizeof(*page));
  page->cursor_line = page->cursor_member = page->cursor_sheet = page->chosen = -1;
  page->screen = WhichScreen(layers);
  if (page->screen == kPascalScreen_Other && UsualFrame()) {
    PascalTextLayer_Read(&s_text, kPascalText, kPascalFieldHeight, false, false, false);
    page->framed = true;
    page->empty = !s_text.count;
  }
  if (page->screen == kPascalScreen_None || page->screen == kPascalScreen_Other) return page;
  s_english = english && loaded;
  if (loaded && !s_english) PascalTextLayer_ReadOriginal(&s_text, kPascalText, kPascalFieldHeight);
  else PascalTextLayer_Read(&s_text, kPascalText, kPascalFieldHeight, true, false, loaded);
  if (page->screen == kPascalScreen_Status) {
    ReadStatus(page, loaded);
    PlaceCursor(page, layers);
    return page;
  }
  if (page->screen == kPascalScreen_Files) {
    ReadFiles(page);
    return page;
  }
  PascalTextLayer_Read(&s_party, kPascalParty, kPascalFieldHeight, false, true, loaded);
  ReadWindows(page);
  ReadView(page);
  if (page->screen == kPascalScreen_View) ReadParty(page, layers->shown & 1 << kPascalParty);
  PlaceCursor(page, layers);
  page->menu = WhatFollows() == kPascalComing_List;
  page->coming = WhatComes(page);
  /* Coming back to the list of whom to check, the game has all of its buttons there and marks none. */
  int shown, pages;
  if (page->buttons == kStatusButton + 1 && page->chosen < 0 && PascalRoster_List(&shown, &pages)) {
    CopyPiece(&page->button[0], &page->button[kStatusButton]);
    page->button[0].chosen = true, page->buttons = 1, page->chosen = 0;
  }
  return page;
}
