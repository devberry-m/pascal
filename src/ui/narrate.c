#include "ui/narrate.h"

#include <stdio.h>
#include <string.h>

#include "common_rtl.h"
#include "config/runtime_config.h"
#include "game/places.h"
#include "patches/game_state.h"
#include "snes/ppu.h"
#include "ui/script.h"
#include "ui/speech.h"

/* WRAM */
enum {
  kTaskAddress = 0x190E, kTaskBank = 0x1901, /* where the task for scenes goes on */
  kTitleAddress = 0x190C, kTitleBank = 0x1900, /* the same for the title and its load screen */
  kMenuText = 0x0E8C,   /* VRAM address of the first choice */
  kMenuIndex = 0x0E9A,
  kMenuShape = 0x0EC4,  /* length of a choice; bit 15: no empty row between */
  kListColumn = 0x09F2, kListRow = 0x09F3, kListKind = 0x09F4,
  kListCursorY = 0x09F7, /* pixels */
  kYesNo = 0,           /* the kind at the bottom right of the message box */
  kParty = 10,          /* the panel with everybody's health */
  kEquipment = 0x8C,    /* the kind that has a screen to itself */
  kBoxLines = 0x0A2A,
};
/* VRAM: tilemaps of 32 tiles a row */
enum { kBoxMap = 0x3C00, kEquipmentMap = 0x3800, kPartyMap = 0x3400, kBoxTop = 14, kBoxLeft = 4, kBoxRight = 28,
      kQuestionLines = 4 };
/* The scenes with a picture above the text, such as the endings: their code, and where they write. */
enum { kSceneBank = 0x0F, kSceneMap = 0x3800, kSceneTop = 19, kSceneLines = 4 };
enum { kWait_Menu = 0x00902F, kWait_List = 0x02C90C, kMaxLabels = 16 };

/* Screens that wait in loops of their own. */
enum { kWait_File = 0x0F88D9, kWait_FileSure = 0x0F8A2B, kWait_Status = 0x018C83, kWait_Button = 0x008F51,
      kPointsMenu = 0x3E83 };

static int Word(int at) { return g_ram[at] | g_ram[at + 1] << 8; }

static void Append(char *out, size_t size, const char *text) {
  const size_t used = strlen(out);
  if (*text) snprintf(out + used, size - used, "%s%s", used && out[used - 1] != '\n' ? " " : "", text);
}

/* Adds the lines of `text` that `before` does not have. */
static void AppendNewLines(char *out, size_t size, const char *text, const char *before) {
  while (*text) {
    char line[512];
    const size_t length = strcspn(text, "\n");
    snprintf(line, sizeof(line), "%.*s", (int)length, text);
    if (!strstr(before, line)) Append(out, size, line);
    text += length + (text[length] != 0);
  }
}

/* Reads one row of characters. False if it is empty. */
static bool ReadRow(int address, int first, int last, PascalTextRow *out) {
  enum { kLastText = 0xAA, kVoiced = 0x9E, kHalfVoiced = 0x9F };
  bool any = false;
  out->map_row = address >> 5 & 31;
  for (int i = 0; i < kPascalColumns; i++) {
    const int at = (address & 0x7FE0) + i;
    const int tile = g_ppu->vram[at] & 0x3FF, above = g_ppu->vram[(at - 32) & 0x7FFF] & 0x3FF;
    const bool text = i >= first && i < last && tile && tile <= kLastText &&
                      tile != kVoiced && tile != kHalfVoiced;
    out->cells[i] = (uint16_t)(!text ? kPascalBlank
                               : above == kVoiced || above == kHalfVoiced ? tile | above << 8 : tile);
    any |= text;
  }
  return any;
}

/* The game's own capitals and digits, for text that is not Japanese. */
static void AppendLatin(const PascalTextRow *row, char *out, size_t size) {
  char text[kPascalColumns + 1];
  int n = 0;
  for (int i = 0; i < kPascalColumns; i++) {
    const int c = row->cells[i];
    if (c >= 0x01 && c <= 0x0A) text[n++] = (char)('0' + c - 1);
    else if (c >= 0x0B && c <= 0x24) text[n++] = (char)('A' + c - 0x0B);
    else if (n && text[n - 1] != ' ') text[n++] = ' ';
  }
  while (n && text[n - 1] == ' ') n--;
  text[n] = 0;
  Append(out, size, text);
}

/* Whether the last message read is still being typed. */
static bool s_typing;

/* English for whole messages, or for the names in a row. */
static void Translate(const PascalTextRow *rows, int count, bool messages, char *out, size_t size) {
  static PascalLabel labels[kMaxLabels];
  const int found = count ? PascalScript_Translate(rows, count, messages, false, labels, kMaxLabels) : 0;
  for (int i = 0; i < found; i++)
    if (labels[i].dialogue == messages) {
      if (*out && strlen(out) + 1 < size) strcat(out, "\n");
      Append(out, size, labels[i].english);
      if (messages) s_typing = labels[i].shown < (int)strlen(labels[i].english);
    }
}

/* The lists that fill the box when it is as tall as the screen, as for fusion:
 * a title, a heading, then a line every 12 pixels. */
enum { kTallTitle = 6, kTallList = 10, kTallListY = 0x44, kTallPitch = 12 };

static bool IsTallList(void) {
  const int kind = g_ram[kListKind];
  return kind == 1 || kind == 2 || kind == 8 || kind == 9;
}

/* What a thing costs in a shop: the sign and the figures to the right of its name. */
static void AppendPrice(int address, char *out, size_t size) {
  enum { kYen = 0x5B, kMacca = 0x5C, kFirstDigit = 0x01, kLastDigit = 0x0A };
  int sign = 0, price = 0, digits = 0;
  for (int i = 16; i < kBoxRight; i++) {
    const int tile = g_ppu->vram[(address & 0x7FE0) + i] & 0x3FF;
    if (tile == kYen || tile == kMacca) sign = tile;
    else if (sign && tile >= kFirstDigit && tile <= kLastDigit && digits < 8) price = price * 10 + tile - kFirstDigit,
        digits++;
  }
  char text[32];
  snprintf(text, sizeof(text), "%d %s", price, sign == kYen ? "yen" : "macca");
  if (digits) Append(out, size, text);
}

/* What the mark in the last column of a fusion list says about the pair. While the first demon is
 * chosen, the column is a table of all pairs instead, under the numbers from 1. */
static void AppendVerdict(int address, char *out, size_t size) {
  enum { kHeading = 8, kMark = 19, kOne = 0x02 };
  static const struct { int tile; const char *text; } kVerdicts[] = {
    {0xA9, "Can be fused"}, {0xAA, "Makes an element"}, {0x0E, "Makes a dark demon"},
    {0x02, "Goes up one rank"}, {0x03, "Goes up two ranks"}, {0x22, "Goes down a rank"},
    {0x95, "Result unknown"}, {0x93, "Cannot be fused"}};
  if ((g_ppu->vram[kBoxMap + kHeading * 32 + kMark] & 0x3FF) == kOne) return;
  for (int i = 0; i < (int)(sizeof(kVerdicts) / sizeof(kVerdicts[0])); i++)
    if ((g_ppu->vram[address + kMark] & 0x3FF) == kVerdicts[i].tile) {
      const size_t used = strlen(out);
      snprintf(out + used, size - used, ". %s", kVerdicts[i].text);
    }
}

static void ReadChoice(int wait, char *out, size_t size) {
  PascalTextRow row;
  int address, first, last;
  if (wait == kWait_Menu) {
    const int shape = Word(kMenuShape);
    address = Word(kMenuText) + Word(kMenuIndex) * (shape & 0x8000 ? 32 : 64);
    first = address & 31, last = first + (shape & 0xFF);
  } else {
    if (g_ram[kListRow] & 0x80) return;
    const bool equipment = g_ram[kListKind] == kEquipment, yes_no = g_ram[kListKind] == kYesNo;
    address = equipment ? kEquipmentMap + 4 * 32 : kBoxMap + (kBoxTop + 2 * (yes_no ? kQuestionLines : 1)) * 32;
    address += g_ram[kListRow] * 64;
    const bool right = yes_no || (!equipment && g_ram[kListColumn]);
    first = right ? 16 : equipment ? 2 : kBoxLeft;
    last = right ? kBoxRight : 16;
    if (IsTallList()) {
      enum { kFirstName = 3, kAfterNames = 19 };
      address = kBoxMap + (kTallList + (g_ram[kListCursorY] - kTallListY) / kTallPitch * 2) * 32;
      first = kFirstName, last = kAfterNames;
    } else if (g_ram[kListKind] == kParty) {
      address = kPartyMap + (3 + g_ram[kListRow] * 2) * 32;
      last = 12;
    }
  }
  if (!ReadRow(address, first, last, &row)) return;
  Translate(&row, 1, false, out, size);
  if (!*out) Translate(&row, 1, true, out, size);
  if (!*out) AppendLatin(&row, out, size);
  if (wait == kWait_List && last == 16) AppendPrice(address, out, size);
  if (wait == kWait_List && IsTallList()) AppendVerdict(address, out, size);
}

static void ReadMessage(int wait, char *out, size_t size) {
  PascalTextRow rows[8];
  if (wait == kWait_List && IsTallList()) {
    if (ReadRow(kBoxMap + kTallTitle * 32, kBoxLeft, kBoxRight, rows)) Translate(rows, 1, false, out, size);
    return;
  }
  int count = 0, lines = Word(kBoxLines);
  if (wait >> 16 == kSceneBank && PPU_mode(g_ppu) == 1 && (PPU_bgTilemapAdr(g_ppu, 2) & 0x7C00) == kSceneMap) {
    for (int i = 0; i < kSceneLines; i++)
      count += ReadRow(kSceneMap + (kSceneTop + 2 * i) * 32, kBoxLeft, kBoxRight, &rows[count]);
    Translate(rows, count, true, out, size);
    return;
  }
  if (wait == kWait_List) lines = g_ram[kListKind] == kEquipment ? 0 : g_ram[kListKind] == kYesNo ? kQuestionLines : 1;
  for (int i = 0; i < lines && i < 8; i++)
    count += ReadRow(kBoxMap + (kBoxTop + 2 * i) * 32, kBoxLeft, kBoxRight, &rows[count]);
  Translate(rows, count, true, out, size);
}

/* One menu is a single text: a question, then its choices on indented lines. */
static void SplitChoices(char *message, char *choice, size_t size) {
  char *line = strstr(message, "\n  ");
  if (!line || g_ram[kListRow] & 0x80) return;
  *line++ = 0;
  for (int i = 0; i < g_ram[kListRow] && line; i++) line = strchr(line, '\n'), line = line ? line + 1 : NULL;
  if (line) {
    const char *trimmed = line + strspn(line, " ");
    snprintf(choice, size, "%.*s", (int)strcspn(trimmed, "\n"), trimmed);
  }
}

/* The two files, for saving and for loading. */
static void ReadFiles(bool sure, char *message, size_t message_size, char *choice, size_t choice_size) {
  enum { kFile = 0x0E02, kFileSize = 0x1000, kNames = 0x0710, kTag = 0x0FF8, kTagLength = 8, kTitleRow = 3 };
  static const uint8_t kValid[kTagLength] = {0x0E, 0x0E, 0x1D, 0x5A, 0x10, 0x13, 0x16, 0x0F};
  PascalTextRow row;
  if (ReadRow(kBoxMap + kTitleRow * 32, 0, kPascalColumns, &row)) {
    Translate(&row, 1, true, message, message_size);
    if (!*message) Translate(&row, 1, false, message, message_size);
  }
  if (sure) {
    snprintf(choice, choice_size, "File %d. Sure? %s", Word(kFile) ? 2 : 1, g_ram[kListRow] ? "No" : "Yes");
    return;
  }
  const int file = g_ram[kListRow] & 1;
  int n = snprintf(choice, choice_size, "File %d", file + 1);
  if (!g_sram || g_sram_size < 2 * kFileSize) return;
  const uint8_t *data = g_sram + file * kFileSize;
  if (memcmp(data + kTag, kValid, kTagLength)) {
    if (n < (int)choice_size) snprintf(choice + n, choice_size - (size_t)n, ", empty");
    return;
  }
  for (int i = 0; i < 4; i++) {
    char name[48];
    if (data[kNames + 8 * i] == 0xFF) continue;
    PascalScript_Name(data + kNames + 8 * i, name, sizeof(name));
    n += snprintf(choice + n, choice_size - (size_t)n, ", %s", name);
    if (n >= (int)choice_size) return;
  }
}

/* A demon's page waits for any button, like much else: look for its LV and HP. */
static bool ShowsStatus(void) {
  enum { kLevelRow = 4, kHealthRow = 6, kLabel = 3, kH = 0x12, kL = 0x16, kP = 0x1A, kV = 0x20 };
  PascalTextRow level, health;
  return PPU_mode(g_ppu) == 1 && ReadRow(kBoxMap + kLevelRow * 32, 0, kPascalColumns, &level) &&
         ReadRow(kBoxMap + kHealthRow * 32, 0, kPascalColumns, &health) &&
         level.cells[kLabel] == kL && level.cells[kLabel + 1] == kV &&
         health.cells[kLabel] == kH && health.cells[kLabel + 1] == kP;
}

/* Somebody's figures, and the points to share out among them. */
static void ReadStatus(bool points, char *message, size_t message_size, char *choice, size_t choice_size) {
  enum { kNames = 0x0410, kPointsGiven = 0x0578, kChosen = 0x0715, kPointsLeft = 0x0760, kNameRow = 2,
         kRecords = 0x1000, kRecordSize = 0x60, kRecordCount = 16, kPeople = 4, kLevel = 0x0A, kStats = 0x10,
         kHealth = 0x2E, kMostHealth = 0x30, kMagic = 0x32, kMostMagic = 0x34, kStatCount = 6 };
  static const char *const kStatNames[] = {"Strength", "Wisdom", "Magic", "Vitality", "Speed", "Luck"};
  const int record = Word(kChosen);
  if (record < 0 || record >= kRecordCount * kRecordSize || record % kRecordSize) return;
  const int at = kRecords + record;
  if (points && Word(kPointsGiven)) {
    const int stat = Word(kMenuIndex) % kStatCount;
    snprintf(message, message_size, "Points to assign: %d.", Word(kPointsGiven));
    snprintf(choice, choice_size, "%s %d, %d left", kStatNames[stat], Word(at + kStats + 2 * stat), Word(kPointsLeft));
    return;
  }
  char name[128] = "";
  PascalTextRow row;
  if (record < kPeople * kRecordSize) PascalScript_Name(&g_ram[kNames + record / kRecordSize * 8], name, sizeof(name));
  else if (ReadRow(kBoxMap + kNameRow * 32, 0, kPascalColumns, &row)) Translate(&row, 1, false, name, sizeof(name));
  int n = snprintf(message, message_size, "%s, level %d, health %d of %d", name, Word(at + kLevel), Word(at + kHealth),
                   Word(at + kMostHealth));
  if (Word(at + kMostMagic) && n < (int)message_size)
    n += snprintf(message + n, message_size - (size_t)n, ", magic points %d of %d", Word(at + kMagic),
                  Word(at + kMostMagic));
  for (int i = 0; i < kStatCount && n < (int)message_size; i++)
    n += snprintf(message + n, message_size - (size_t)n, ", %s %d", kStatNames[i], Word(at + kStats + 2 * i));
}

/* A hidden passage is a wall to everybody who has not been through it. */
static const char *Ahead(const PascalGameState *s) {
  switch (PascalPlaces_SideKnown(s->x, s->y, s->facing)) {
    case kPascalWall_Wall: return "wall";
    case kPascalWall_Open: return "open";
    case kPascalWall_Door: return "door";
    default: return "passage";
  }
}

static int s_last_place = -1;
static char s_message[1024], s_choice[256], s_said_message[1024], s_said_choice[256];
static int s_settled;
static bool s_was_typing;

void PascalNarrate_Forget(void) {
  s_last_place = -1;
  s_message[0] = s_choice[0] = s_said_message[0] = s_said_choice[0] = 0;
  s_settled = 0;
  s_was_typing = false;
}

static void DescribePlace(const PascalGameState *s) {
  static const char *const kFacing[] = {"North", "East", "South", "West"};
  static const char *const kRoom[] = {"", ", exit", ", stairs", ", elevator"};
  const int place = s->outdoors << 20 | s->y << 12 | s->x << 4 | s->facing;
  if (place == s_last_place) return;
  s_last_place = place;
  char text[96];
  if (s->outdoors) snprintf(text, sizeof(text), "City, %d %d", s->x, s->y);
  else snprintf(text, sizeof(text), "%s, %s%s, %d %d", kFacing[s->facing & 3],
                Ahead(s),
                kRoom[PascalGameState_Room(s->x, s->y) & 3], s->x, s->y);
  PascalSpeech_Say(text);
}

void PascalNarrate_Update(void) {
  static int loaded = -1;
  if (!g_pascal_config.speech) {
    PascalSpeech_Say("");
    return;
  }
  if (loaded < 0) loaded = PascalScript_Load();
  const int wait = Word(kTaskAddress) | g_ram[kTaskBank] << 16;
  PascalGameState state;
  PascalGameState_Read(&state);
  if (state.in_game && PascalGameState_Idle()) {
    *s_said_message = *s_said_choice = 0;
    DescribePlace(&state);
    return;
  }
  char new_message[1024] = "", new_choice[256] = "";
  const int title = Word(kTitleAddress) | g_ram[kTitleBank] << 16;
  const int file = wait == kWait_File || wait == kWait_FileSure ? wait : title;
  s_typing = false;
  if (file == kWait_File || file == kWait_FileSure) {
    ReadFiles(file == kWait_FileSure, new_message, sizeof(new_message), new_choice, sizeof(new_choice));
  } else if (wait == kWait_Status || (wait == kWait_Button && ShowsStatus())) {
    ReadStatus(wait == kWait_Status, new_message, sizeof(new_message), new_choice, sizeof(new_choice));
  } else {
    ReadMessage(wait, new_message, sizeof(new_message));
    if (wait == kWait_Menu || wait == kWait_List) ReadChoice(wait, new_choice, sizeof(new_choice));
    if (wait == kWait_List) SplitChoices(new_message, new_choice, sizeof(new_choice));
    /* This one shows no question. */
    if (wait == kWait_Menu && Word(kMenuText) == kPointsMenu) snprintf(new_message, sizeof(new_message),
            "Keep these stats?");
  }
  const bool typing = s_typing;
  /* Text appears a letter at a time; wait until it stands still. That takes
   * longer to tell while the game is not yet asking for anything, and some
   * scenes pause in the middle of a sentence. */
  const int enough = *new_choice ? 10 : typing ? 240 : 30;
  if (typing != s_was_typing || strcmp(s_message, new_message) || strcmp(s_choice, new_choice)) {
    s_was_typing = typing;
    memcpy(s_message, new_message, sizeof(s_message));
    memcpy(s_choice, new_choice, sizeof(s_choice));
    s_settled = 0;
  }
  if (s_settled <= enough) s_settled++;
  if (s_settled != enough) return;
  char text[1280] = "";
  AppendNewLines(text, sizeof(text), s_message, s_said_message);
  if (*text || strcmp(s_choice, s_said_choice)) Append(text, sizeof(text), s_choice);
  memcpy(s_said_message, s_message, sizeof(s_said_message));
  memcpy(s_said_choice, s_choice, sizeof(s_said_choice));
  if (!*text) return;
  PascalSpeech_Say(""); /* the game may well say the same thing twice */
  PascalSpeech_Say(text);
}
