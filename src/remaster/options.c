#include "remaster/options.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config/runtime_config.h"
#include "remaster/ui.h"
#include "ui/controls.h"
#include "ui/menu_pad.h"
#include "ui/second_window.h"
#include "ui/sign_in.h"

/* The pages are laid out on 1920 by 1080 units, which go to the middle of windows of another shape. */
enum { kWidth = 1920, kHeight = 1080, kHead = 112, kText = 30, kRow = 56 };
static float s_left, s_top;

/* ---- What can be clicked ---- */

enum { kMostSpots = 96 };
static struct {
  float width, height;
  int count;
  struct { float x, y, w, h; PascalMenuTarget target; } spots[kMostSpots];
} s_page;

static void Spot(float x, float y, float w, float h, PascalMenuTarget target) {
  if (s_page.count == kMostSpots) return;
  s_page.spots[s_page.count].x = x, s_page.spots[s_page.count].y = y;
  s_page.spots[s_page.count].w = w, s_page.spots[s_page.count].h = h;
  s_page.spots[s_page.count++].target = target;
}

bool PascalUi_OptionsAt(float x, float y, PascalMenuTarget *out) {
  x *= s_page.width, y *= s_page.height;
  for (int i = s_page.count - 1; i >= 0; i--) { /* the last one drawn is on top */
    if (x < s_page.spots[i].x || y < s_page.spots[i].y || x >= s_page.spots[i].x + s_page.spots[i].w ||
        y >= s_page.spots[i].y + s_page.spots[i].h) continue;
    *out = s_page.spots[i].target;
    return true;
  }
  return false;
}

/* ---- Parts ---- */

bool PascalUi_BeginOptions(PascalPaint *p, int pixel_width, int pixel_height) {
  if (!PascalPaint_Begin(p, pixel_width, pixel_height)) return false;
  if (p->width < kWidth) {
    p->scale = (float)pixel_width / kWidth;
    p->width = kWidth, p->height = (float)pixel_height / p->scale;
  }
  return true;
}

static void Button(PascalPaint *p, float x, float y, float w, bool on, bool cursor, const char *text) {
  enum { kTall = 60, kRing = 8 };
  if (cursor) PascalPaint_Fill(p, x - kRing, y - kRing, w + 2 * kRing, kTall + 2 * kRing, 0xFF2194DE);
  PascalUi_Box(p, on ? kPascalBox_Chosen : kPascalBox_Button, x, y, w, kTall, PascalTheme_Edge());
  PascalPaint_TextFit(p, kPascalFace_Strong, kText, x + w / 2, y + 12, w - 24, kPascalAlign_Center,
                      PascalTheme_Text(), text);
}

static void Buttons(PascalPaint *p, const PascalMenuView *v, const float x[], const float w[], float y) {
  const PascalMenuPlace place = v->presets ? kPascalMenuPlace_CardButtons : kPascalMenuPlace_Buttons;
  for (int i = 0; i < v->buttons; i++) {
    const bool here = v->place == place && v->button == i;
    Button(p, s_left + x[i], y, w[i], here, here, v->names[i]);
    Spot(s_left + x[i], y, w[i], 60, (PascalMenuTarget){place, i, 0, false});
  }
}

static void Header(PascalPaint *p, uint32_t color, const char *title, float *end) {
  PascalUi_Ground(p, 0, 0, p->width, p->height);
  PascalUi_Header(p, s_top + kHead);
  *end = s_left + 48 + PascalPaint_Text(p, kPascalFace_Strong, 50, s_left + 48, s_top + 24, kPascalAlign_Left, color,
                                        title);
}

/* A value with an arrow at each side that leads somewhere. `right` is where the right arrow ends. */
static void Value(PascalPaint *p, const PascalOption *o, bool asks, float right, float y, float most, bool arrows,
                  uint32_t ink, PascalMenuTarget row) {
  enum { kArrow = 34 };
  const char *blocked = PascalOption_Blocked(o);
  const float used = PascalPaint_TextFit(p, kPascalFace_Text, kText, right - kArrow - 10, y, most, kPascalAlign_Right,
                                         ink, asks ? "Confirm?" : blocked ? blocked : PascalOption_Value(o));
  if (blocked) return;
  const float left = right - kArrow - 10 - used;
  PascalMenuTarget target = row;
  target.by = 1, target.around = true;
  Spot(left - 6, y - 9, used + 12, kRow, target);
  if (!arrows) return;
  for (int side = -1; side <= 1; side += 2) {
    const float x = side < 0 ? left - 10 - kArrow : right - kArrow;
    PascalPaint_Text(p, kPascalFace_Strong, kText, x + kArrow / 2.0f, y, kPascalAlign_Center,
                     PascalOption_CanStep(o, side) ? ink : (ink & 0xFFFFFF) | 0x50000000, side < 0 ? "<" : ">");
    target.by = side, target.around = false;
    Spot(x, y - 9, kArrow, kRow, target);
  }
}

/* The way to say "Esc" and the like for the device in use. */
static const char *Keys(char *out, size_t size, bool settings, bool back) {
  const char *turning = settings ? PascalControls_Turning() : "";
  snprintf(out, size, "%s: Navigate    %s: Select%s%s%s%s%s%s", PascalMenuPad_IsThere() ? "D-pad" : "Arrows",
           PascalControls_OnPage(kPascalAction_Confirm), *turning ? "    " : "", turning, *turning ? ": Group" : "",
           back ? "    " : "", back ? PascalControls_OnPage(kPascalAction_Cancel) : "", back ? ": Back" : "");
  return out;
}

/* ---- The settings ---- */

static float Note(PascalPaint *p, float x, float y, float w, uint32_t color, const char *text) {
  return PascalPaint_Paragraph(p, kPascalFace_Text, 26, x, y, w, color, text, -1, true) + 6;
}

/* Below the rows, what holds for the whole group. */
static void GroupNotes(PascalPaint *p, PascalGroup group, float x, float y, float w) {
  static const char *const kNotes[kPascalGroupCount] = {
    [kPascalGroup_Challenge] =
        "Presets do not change these. You can change them at any time, except Nuzlocke run.",
    [kPascalGroup_Rules] =
        "Enhanced and Experimental turn both fixes on. Every preset starts with the percentages at 100%.",
    [kPascalGroup_Achievements] =
        "RecompLauncher's own achievements for Pascal need no account here. If you start the game from there, it shows "
        "them itself.",
    [kPascalGroup_Accessibility] = "Presets do not change these.",
    [kPascalGroup_Language] = "Presets do not change this."};
  if (!kNotes[group] && group != kPascalGroup_Intel) return;
  PascalPaint_Fill(p, x, y, w, PascalPaint_Dot(p, 1), PascalTheme_Edge());
  y += 18;
  if (kNotes[group]) {
    y += Note(p, x, y, w, PascalTheme_Dim(), kNotes[group]);
    if (group == kPascalGroup_Challenge && PascalOptions_Losses())
      Note(p, x, y, w, PascalTheme_Text(), PascalOptions_Losses());
    return;
  }
  y += Note(p, x, y, w, PascalTheme_Gold(), "Intel shows what the original game kept hidden.");
  y += Note(p, x, y, w, PascalTheme_Text(), "Known demons are those that have been in your party or are recorded in your "
            "Devil Analyzer.");
  Note(p, x, y, w, PascalTheme_Dim(), "Fusion results always warn you about fusions that would freeze the game.");
}

static void OptionRow(PascalPaint *p, const PascalMenuView *v, int i, float x, float line, float w) {
  const PascalOption *o = PascalOptions_At(v->group, i);
  const PascalMenuTarget row = {kPascalMenuPlace_Rows, i, 0, false};
  const bool here = v->place == kPascalMenuPlace_Rows && i == v->row, blocked = PascalOption_Blocked(o) != NULL;
  const uint32_t faint = (PascalTheme_Dim() & 0xFFFFFF) | 0xA0000000;
  const uint32_t ink = here ? PascalTheme_Text() : blocked ? faint : PascalOption_IsOff(o) ? PascalTheme_Dim()
      : PascalTheme_Good();
  if (here) PascalUi_Cursor(p, x + 12, line, w - 24, kRow);
  if (PascalOption_Changed(o)) PascalPaint_Fill(p, x + 26, line + 23, 11, 11, PascalTheme_Gold());
  Spot(x + 12, line, w - 24, kRow, row);
  PascalPaint_TextFit(p, kPascalFace_Text, kText, x + 52, line + 9, w * 0.46f, kPascalAlign_Left,
                      blocked && !here ? faint : PascalTheme_Text(), PascalOption_Label(o));
  Value(p, o, here && v->question, x + w - 24, line + 9, w * 0.4f, here, ink, row);
}

static void Rows(PascalPaint *p, const PascalMenuView *v, float x, float y, float w, float h) {
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  float line = y + 12;
  for (int i = 0; i < PascalOptions_Count(v->group); i++, line += kRow) OptionRow(p, v, i, x, line, w);
  GroupNotes(p, v->group, x + 26, line + 20, w - 52);
}

/* ---- Longer lists: what has a key and a button, and the achievements ---- */

enum { kCell = 236, kKeysAt = 440, kButtonsAt = 684, kLines = 12, kMostLines = 512 };

static void HeadingRow(PascalPaint *p, PascalGroup group, const char *text, float x, float line, float w) {
  PascalPaint_Fill(p, x + 26, line + kRow - 4, w - 66, PascalPaint_Dot(p, 1), PascalTheme_Edge());
  PascalPaint_Text(p, kPascalFace_Strong, 28, x + 26, line + 12, kPascalAlign_Left, PascalTheme_Gold(), text);
  if (group != kPascalGroup_Controls) return;
  PascalPaint_Text(p, kPascalFace_Text, 24, x + kKeysAt + kCell / 2.0f, line + 16, kPascalAlign_Center,
                   PascalTheme_Dim(), "Keyboard");
  PascalPaint_Text(p, kPascalFace_Text, 24, x + kButtonsAt + kCell / 2.0f, line + 16, kPascalAlign_Center,
                   PascalTheme_Dim(), "Controller");
}

static void ActionRow(PascalPaint *p, const PascalMenuView *v, int i, float x, float line, float w) {
  const PascalAction action = PascalMenu_ActionAt(v->group, i);
  const bool here = v->place == kPascalMenuPlace_Rows && i == v->row;
  if (here) PascalPaint_Fill(p, x + 12, line, w - 40, kRow, (PascalTheme_Text() & 0xFFFFFF) | 0x18000000);
  Spot(x + 12, line, w - 40, kRow, (PascalMenuTarget){kPascalMenuPlace_Rows, i, 0, false});
  PascalPaint_TextFit(p, kPascalFace_Text, kText, x + 52, line + 9, kKeysAt - 64, kPascalAlign_Left, PascalTheme_Text(),
                      PascalControls_Label(action));
  for (int d = 0; d < kPascalDeviceCount; d++) {
    const float cell = x + (d == kPascalDevice_Controller ? kButtonsAt : kKeysAt);
    const bool chosen = here && d == (int)v->device, asks = chosen && PascalControls_Asks();
    const int value = PascalControls_Get(action, (PascalDevice)d);
    if (chosen) PascalUi_Cursor(p, cell, line + 2, kCell, kRow - 4);
    if (PascalControls_IsChanged(action, (PascalDevice)d))
      PascalPaint_Fill(p, cell + 8, line + 23, 11, 11, PascalTheme_Gold());
    PascalPaint_TextFit(p, kPascalFace_Text, kText, cell + kCell / 2.0f, line + 9, kCell - (asks ? 24 : 48), kPascalAlign_Center,
                        chosen ? PascalTheme_Text() : value ? PascalTheme_Good() : PascalTheme_Dim(),
                        asks ? d == kPascalDevice_Controller ? "Press a button" : "Press a key"
                        : value ? PascalControls_NameOf((PascalDevice)d, value) : "-");
    Spot(cell, line, kCell, kRow, (PascalMenuTarget){kPascalMenuPlace_Rows, i, d + 1, false});
  }
}

static void AchievementRow(PascalPaint *p, const PascalMenuView *v, int i, float x, float line, float w) {
  const PascalAchievement *a = PascalMenu_AchievementAt(v->group, i);
  const bool here = v->place == kPascalMenuPlace_Rows && i == v->row;
  const uint32_t ink = here ? PascalTheme_Text() : PascalTheme_Dim();
  char points[16];
  if (here) PascalUi_Cursor(p, x + 12, line, w - 40, kRow);
  Spot(x + 12, line, w - 40, kRow, (PascalMenuTarget){kPascalMenuPlace_Rows, i, 0, false});
  PascalUi_Cup(p, x + 24, line + 10, 36, a->unlocked ? PascalTheme_Gold() : (PascalTheme_Dim() & 0xFFFFFF) | 0x70000000);
  PascalPaint_TextFit(p, kPascalFace_Text, kText, x + 76, line + 9, w - 330, kPascalAlign_Left,
                      a->unlocked || here ? PascalTheme_Text() : PascalTheme_Dim(), a->title);
  snprintf(points, sizeof(points), "%d", a->points);
  PascalPaint_Text(p, kPascalFace_Strong, kText, x + w - 48, line + 9, kPascalAlign_Right,
                   a->unlocked ? PascalTheme_Gold() : ink, points);
  if (*a->progress) PascalPaint_Text(p, kPascalFace_Text, 26, x + w - 130, line + 12, kPascalAlign_Right, ink,
                                     a->progress);
}

/* What the row belongs to, or NULL for an option. */
static const char *HeadingOf(PascalGroup group, int row) {
  const PascalAchievement *a = PascalMenu_AchievementAt(group, row);
  const PascalAction action = PascalMenu_ActionAt(group, row);
  return a ? a->group : action == kPascalAction_None ? NULL : PascalControls_Heading(action);
}

/* The heading of the first row that is shown stays at the top. */
static void LongList(PascalPaint *p, const PascalMenuView *v, float x, float y, float w, float h) {
  static int first;
  struct { int row; const char *heading; } lines[kMostLines];
  const char *heading = NULL;
  int count = 0, cursor = 0;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  for (int i = 0; i < PascalMenu_Rows(v->group) && count + 1 < kMostLines; i++) {
    const char *next = HeadingOf(v->group, i);
    if (next && (!heading || strcmp(next, heading))) heading = next, lines[count].row = -1, lines[count++].heading = heading;
    if (i == v->row) cursor = count;
    lines[count].row = i, lines[count++].heading = heading;
  }
  if (first > cursor - 1) first = cursor - 1;
  if (first < cursor - kLines + 1) first = cursor - kLines + 1;
  if (first > count - kLines) first = count - kLines;
  if (first < 0) first = 0;
  for (int i = first; i < first + kLines && i < count; i++) {
    const float line = y + 12 + (float)(i - first) * kRow;
    const bool option = lines[i].row >= 0 && PascalOptions_At(v->group, lines[i].row);
    if (lines[i].row < 0 || (i == first && !option)) HeadingRow(p, v->group, lines[i].heading, x, line, w);
    else if (!option && v->group == kPascalGroup_Achievements) AchievementRow(p, v, lines[i].row, x, line, w);
    else if (!option) ActionRow(p, v, lines[i].row, x, line, w);
    else OptionRow(p, v, lines[i].row, x, line, w - 16);
  }
  /* The bar at the right; a click on it goes there. */
  const float track = kLines * kRow, bar = track * kLines / (float)count, part = track / kLines;
  PascalPaint_Fill(p, x + w - 22, y + 12, 8, track, (PascalTheme_Dim() & 0xFFFFFF) | 0x40000000);
  PascalPaint_Fill(p, x + w - 22, y + 12 + track * (float)first / (float)count, 8, bar, PascalTheme_Gold());
  for (int i = 0; i < kLines; i++)
    Spot(x + w - 28, y + 12 + (float)i * part, 28, part,
         (PascalMenuTarget){kPascalMenuPlace_Rows, i * (PascalMenu_Rows(v->group) - 1) / (kLines - 1), 0, false});
}

/* What the player can do about the key or button under the cursor, or did. */
static void AboutAction(PascalPaint *p, const PascalMenuView *v, float x, float y, float w) {
  const bool button = v->device == kPascalDevice_Controller, asks = PascalControls_Asks();
  char text[200];
  if (PascalControls_Note()) y += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x, y, w, PascalTheme_Gold(),
                                                        PascalControls_Note(), -1, true) + 12;
  if (asks && button && !PascalMenuPad_IsThere())
    snprintf(text, sizeof(text), "Connect a controller first. Any key cancels.");
  else if (asks && button) snprintf(text, sizeof(text), "Press the button you want%s. Any key cancels.",
                               PascalControls_IsGame(v->action) ? "" : ", or hold Select and press one");
  else if (asks) snprintf(text, sizeof(text), "Press the key you want%s.%s", PascalControls_IsGame(v->action) ? ""
                          : ", or hold Ctrl, Alt or Shift and press one", v->action == kPascalAction_Settings ? ""
                          : " Esc cancels.");
  else {
    const bool pad = PascalMenuPad_IsThere();
    const int first = PascalControls_First(v->action, v->device);
    snprintf(text, sizeof(text), "%s: Change", PascalControls_OnPage(kPascalAction_Confirm));
    if (PascalControls_Get(v->action, v->device) && v->action != kPascalAction_Settings)
      snprintf(text + strlen(text), sizeof(text) - strlen(text), "    %s: Remove",
               pad ? PascalControls_Say(kPascalAction_X) : "Delete");
    if (PascalControls_IsChanged(v->action, v->device))
      snprintf(text + strlen(text), sizeof(text) - strlen(text), "    Default: %s",
               first ? PascalControls_NameOf(v->device, first) : "none");
  }
  PascalPaint_Paragraph(p, kPascalFace_Text, asks ? 28 : 26, x, y, w, asks ? PascalTheme_Text() : PascalTheme_Dim(),
                        text, -1, true);
}

/* What the button under the cursor does, instead of an option. */
static void AboutButton(PascalPaint *p, const PascalMenuView *v, float x, float y, float w, float h) {
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  PascalPaint_Text(p, kPascalFace_Strong, 32, x + 26, y + 16, kPascalAlign_Left, PascalTheme_Gold(),
                   v->names[v->button]);
  PascalPaint_Paragraph(p, kPascalFace_Text, 28, x + 26, y + 64, w - 52, PascalTheme_Text(), v->about, -1, true);
}

/* ---- Achievements ---- */

static float Field(PascalPaint *p, const char *label, const char *text, bool here, float x, float y, float w) {
  PascalPaint_Text(p, kPascalFace_Text, 26, x, y, kPascalAlign_Left, PascalTheme_Dim(), label);
  PascalUi_Box(p, here ? kPascalBox_Chosen : kPascalBox_Button, x, y + 36, w, 56, PascalTheme_Edge());
  const float end = PascalPaint_TextFit(p, kPascalFace_Text, kText, x + 18, y + 46, w - 48, kPascalAlign_Left,
                                        PascalTheme_Text(), text);
  if (here) PascalPaint_Fill(p, x + 22 + end, y + 46, 3, 36, PascalTheme_Text());
  return 108;
}

static void SignIn(PascalPaint *p, float x, float y, float w) {
  enum { kMostDots = 40 };
  const bool password = PascalSignIn_Field() == kPascalSignIn_Password;
  const int length = PascalSignIn_PasswordLength();
  char dots[kMostDots + 1] = "";
  for (int i = 0; i < length && i < kMostDots; i++) dots[i] = '*', dots[i + 1] = 0;
  y += Field(p, "RetroAchievements user name", PascalSignIn_Name(), !password, x, y, w);
  y += Field(p, "Password", dots, password, x, y, w);
  PascalPaint_Paragraph(p, kPascalFace_Text, 26, x, y + 4, w, PascalTheme_Dim(), password
                        ? "Enter: Sign in    Esc: Cancel" : "Enter: Next    Esc: Cancel", -1, true);
}

static void AboutAchievement(PascalPaint *p, const PascalAchievement *a, float x, float y, float w) {
  char text[96];
  y += PascalPaint_Paragraph(p, kPascalFace_Strong, 32, x, y, w, PascalTheme_Gold(), a->title, -1, true) + 6;
  y += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x, y, w, PascalTheme_Text(), a->about, -1, true) + 12;
  snprintf(text, sizeof(text), "%d points    %s%s%s", a->points, a->unlocked ? "Unlocked" : "Locked",
           *a->progress ? "    " : "", a->progress);
  PascalPaint_Text(p, kPascalFace_Text, 28, x, y, kPascalAlign_Left, a->unlocked ? PascalTheme_Good()
                   : PascalTheme_Dim(), text);
}

static void Credit(PascalPaint *p, float x, float bottom, float w) {
  PascalPaint_TextFit(p, kPascalFace_Text, 24, x, bottom - 44, w, kPascalAlign_Left, PascalTheme_Dim(),
                      "RetroAchievements support powered by RetroAchievements (retroachievements.org)");
}

static void Details(PascalPaint *p, const PascalMenuView *v, const PascalPreview *preview, float x, float y, float w,
                    float h) {
  /* From the tabs or the buttons nothing in the list is chosen yet, or it is the row that was left. */
  const PascalAction action = PascalMenu_ActionAt(v->group, v->row);
  const PascalOption *o = action == kPascalAction_None ? PascalOptions_At(v->group, v->row) : NULL;
  const PascalAchievement *achievement = PascalMenu_AchievementAt(v->group, v->row);
  const char *blocked = o ? PascalOption_Blocked(o) : NULL;
  const float top = y;
  PascalUi_Box(p, kPascalBox_Inset, x, y, w, h, PascalTheme_Edge());
  if (preview->pixels && v->group != kPascalGroup_Achievements) { /* nothing there changes the picture */
    const float pw = (float)preview->width / p->scale, ph = (float)preview->height / p->scale;
    PascalPaint_Sprite(p, preview->pixels, preview->width, preview->width, preview->height, x + (w - pw) / 2,
                       y + 12 + (kPascalPreviewHeight - ph) / 2, pw, ph, 1);
    y += kPascalPreviewHeight + 12;
  }
  y += 16;
  if (v->group == kPascalGroup_Achievements) Credit(p, x + 26, top + h, w - 52);
  if (achievement) {
    AboutAchievement(p, achievement, x + 26, y, w - 52);
    return;
  }
  PascalPaint_Text(p, kPascalFace_Strong, 32, x + 26, y, kPascalAlign_Left, PascalTheme_Gold(),
                   o ? PascalOption_Label(o) : PascalControls_Label(action));
  if (blocked) PascalPaint_Text(p, kPascalFace_Text, 28, x + w - 26, y + 3, kPascalAlign_Right, PascalTheme_Bad(),
                                blocked);
  y += 48;
  if (PascalSignIn_Field()) {
    SignIn(p, x + 26, y, w - 52);
    return;
  }
  if (!PascalControls_Asks()) /* what to press now takes its place */
    y += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x + 26, y, w - 52, PascalTheme_Text(), v->question ? v->question
                               : o ? PascalOption_Help(o) : PascalControls_Help(action), -1, true) + 12;
  if (v->action != kPascalAction_None) AboutAction(p, v, x + 26, y, w - 52);
  if (v->group == kPascalGroup_Achievements && !v->question)
    PascalPaint_Paragraph(p, kPascalFace_Text, 28, x + 26, y, w - 52, PascalTheme_Gold(), PascalAchievements_Status(),
                          -1, true);
}

static void Settings(PascalPaint *p, const PascalMenuView *v, const PascalPreview *preview) {
  char text[128];
  float title;
  Header(p, PascalTheme_Gold(), v->sandbox ? "Settings: Demo Sandbox" : "Settings", &title);
  const PascalPreset now = PascalPreset_Now();
  const int changes = PascalPreset_Changes();
  float right = s_left + kWidth - 48;
  if (now == kPascalPreset_Custom) {
    if (changes) snprintf(text, sizeof(text), " (from %s, %d changed)", PascalPreset_Name(PascalPreset_Base()),
                          changes);
    else snprintf(text, sizeof(text), " (from %s)", PascalPreset_Name(PascalPreset_Base()));
    right -= PascalPaint_Text(p, kPascalFace_Text, kText, right, s_top + 38, kPascalAlign_Right, PascalTheme_Dim(),
                              text);
  }
  right -= PascalPaint_Text(p, kPascalFace_Text, kText, right, s_top + 38, kPascalAlign_Right,
                            now == kPascalPreset_Custom ? PascalTheme_Gold() : PascalTheme_Text(),
                            PascalPreset_Name(now)) + 12;
  PascalPaint_Text(p, kPascalFace_Text, kText, right, s_top + 38, kPascalAlign_Right, PascalTheme_Dim(), "Preset:");
  enum { kTab = (kWidth - 72) / kPascalGroupCount };
  for (int i = 0; i < kPascalGroupCount; i++) {
    const float x = s_left + 40 + (float)i * kTab;
    const bool here = i == (int)v->group;
    Button(p, x, s_top + 142, kTab - 8, here, here && v->place == kPascalMenuPlace_Groups,
           PascalOptions_GroupName((PascalGroup)i));
    Spot(x, s_top + 142, kTab - 8, 60, (PascalMenuTarget){kPascalMenuPlace_Groups, i, 0, false});
  }
  if (PascalMenu_Rows(v->group) > PascalOptions_Count(v->group)) LongList(p, v, s_left + 40, s_top + 232, 960, 706);
  else Rows(p, v, s_left + 40, s_top + 232, 960, 706);
  if (v->about) AboutButton(p, v, s_left + 1036, s_top + 232, 844, 706);
  else Details(p, v, preview, s_left + 1036, s_top + 232, 844, 706);
  static const float kX[] = {40, 320, 600, 880}, kW[] = {250, 250, 250, 250};
  Buttons(p, v, kX, kW, s_top + 968);
  PascalPaint_TextFit(p, kPascalFace_Text, 24, s_left + kWidth - 48, s_top + 984, kWidth - 48 - 1140,
                      kPascalAlign_Right, PascalTheme_Dim(), Keys(text, sizeof(text), true, true));
}

/* ---- The presets ---- */

static void Card(PascalPaint *p, const PascalMenuView *v, PascalPreset r, float x, float y) {
  enum { kWide = 432, kTall = 700, kBar = 68 };
  const bool here = r == v->card;
  PascalUi_Box(p, here ? kPascalBox_Window : kPascalBox_Inset, x, y, kWide, kTall, PascalTheme_Edge());
  if (here && v->place == kPascalMenuPlace_Cards) PascalUi_Cursor(p, x + 10, y + 10, kWide - 20, kBar);
  PascalPaint_Text(p, kPascalFace_Strong, 40, x + 26, y + 18, kPascalAlign_Left, here ? PascalTheme_Gold()
                   : PascalTheme_Text(), PascalPreset_Name(r));
  if (v->begun && r == PascalPreset_Now())
    PascalPaint_Text(p, kPascalFace_Text, 24, x + kWide - 28, y + 30, kPascalAlign_Right,
                     PascalTheme_RowInk(here, PascalTheme_Dim()), "now");
  PascalPaint_Sprite(p, PascalUi_CardPicture(r), kPascalCardWidth, kPascalCardWidth, kPascalCardHeight, x + 20, y + 92,
                     2 * kPascalCardWidth, 2 * kPascalCardHeight, 1);
  float line = y + 330;
  line += PascalPaint_Paragraph(p, kPascalFace_Text, kText, x + 22, line, kWide - 40, PascalTheme_Gold(),
                                PascalPreset_About(r), -1, true) + 16;
  for (int i = 0; PascalPreset_Point(r, i, v->chosen); i++) {
    const bool missing = r == kPascalPreset_Original && i;
    PascalPaint_Fill(p, x + 24, line + 15, 9, 9, missing ? PascalTheme_Dim() : PascalTheme_Good());
    line += PascalPaint_Paragraph(p, kPascalFace_Text, 28, x + 48, line, kWide - 64, PascalTheme_Text(),
                                  PascalPreset_Point(r, i, v->chosen), -1, true) + 6;
  }
  Spot(x, y, kWide, kTall, (PascalMenuTarget){kPascalMenuPlace_Cards, r, 0, false});
}

static void Presets(PascalPaint *p, const PascalMenuView *v) {
  char text[160];
  float title;
  Header(p, PascalTheme_Text(), "How do you want to play?", &title);
  snprintf(text, sizeof(text), "You can change every setting at any time: %s opens the settings.",
           PascalSecond_ShowsButtons() ? "the Settings button"
           : PascalControls_Say(kPascalAction_Settings));
  const float right = s_left + kWidth - 48;
  PascalPaint_TextFit(p, kPascalFace_Text, 28, right, s_top + 40, right - title - 40, kPascalAlign_Right,
                      PascalTheme_Dim(), text);

  const PascalOption *language = PascalOptions_At(kPascalGroup_Language, 0);
  const PascalMenuTarget row = {kPascalMenuPlace_Language, 0, 0, false};
  const float x = s_left + 60, y = s_top + 136;
  const bool here = v->place == kPascalMenuPlace_Language;
  PascalUi_Box(p, kPascalBox_Inset, x, y, 1800, 62, PascalTheme_Edge());
  if (here) PascalUi_Cursor(p, x + 5, y + 5, 1790, 52);
  Spot(x, y, 1800, 62, row);
  const float label = PascalPaint_Text(p, kPascalFace_Text, kText, x + 26, y + 12, kPascalAlign_Left,
                                       PascalTheme_Text(), PascalOption_Label(language));
  if (!PascalSecond_ShowsButtons())
    PascalPaint_Text(p, kPascalFace_Text, 26, x + 26 + label + 40, y + 15, kPascalAlign_Left,
                     PascalTheme_RowInk(here, PascalTheme_Dim()),
                     PascalControls_Fill("Press {Language} to switch at any time"));
  Value(p, language, false, x + 1780, y + 12, 600, true, here ? PascalTheme_Text() : PascalTheme_Good(), row);

  for (int i = 0; i < kPascalPresetCount; i++)
    Card(p, v, (PascalPreset)i, s_left + 60 + (float)i * 456, s_top + 228);

  const int changes = v->begun && v->card != kPascalPreset_Custom ? PascalPreset_Changes() : 0;
  if (changes == 1) snprintf(text, sizeof(text), "This replaces the setting you changed.");
  else if (changes) snprintf(text, sizeof(text), "This replaces the %d settings you changed.", changes);
  else snprintf(text, sizeof(text), "%s", v->begun
                ? "The first three keep encounters, prices and enemy strength as they were in 1992."
                : "Just looking around? The demo sandbox starts from a ready-made save.");
  PascalPaint_TextFit(p, kPascalFace_Text, 28, x, s_top + 966, v->begun ? 1030 : 920, kPascalAlign_Left,
                      changes ? PascalTheme_Gold() : PascalTheme_Dim(), text);
  PascalPaint_Text(p, kPascalFace_Text, 24, x, s_top + 1018, kPascalAlign_Left, PascalTheme_Dim(),
                   Keys(text, sizeof(text), false, v->begun));
  static const float kTwo[] = {1130, 1490}, kTwoWide[] = {330, 370};
  static const float kThree[] = {1010, 1290, 1590}, kThreeWide[] = {250, 270, 270};
  if (v->buttons > 2) Buttons(p, v, kThree, kThreeWide, s_top + 972);
  else Buttons(p, v, kTwo, kTwoWide, s_top + 972);
}

void PascalUi_Options(PascalPaint *p, const PascalPreview *preview) {
  PascalMenuView v;
  PascalMenu_View(&v);
  s_left = (p->width - kWidth) / 2, s_top = (p->height - kHeight) / 2;
  s_page.width = p->width, s_page.height = p->height, s_page.count = 0;
  if (v.presets) Presets(p, &v);
  else Settings(p, &v, preview);
}
