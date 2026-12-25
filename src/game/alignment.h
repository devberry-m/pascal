#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The hero's alignment, and what a choice would do to it. Everything here only
 * reads the game's memory and may be called on any frame.
 *
 * The game counts points from 0, the far end of law, to 255, the far end of
 * chaos, and keeps a fraction as well: small deeds are worth a tenth of a
 * point. All changes are given in tenths, negative towards law. */

typedef enum PascalLeaning {
  kPascalLeaning_Law,
  kPascalLeaning_Neutral,
  kPascalLeaning_Chaos,
} PascalLeaning;

/* The points the game shows its own checks, 0..255. */
int PascalAlignment_Value(void);
/* The same with the fraction, 0..2559 tenths. */
int PascalAlignment_Tenths(void);
/* The side a value belongs to on the status screen, for equipment and for summoning. */
PascalLeaning PascalAlignment_Leaning(int value);
/* Points still to go until the next side towards law and towards chaos; 0 where there is none. */
void PascalAlignment_ToNextSide(int *toward_law, int *toward_chaos);
/* The story has fixed the hero's path: scenes, healers, talks and fusions no longer
 * move the alignment. Summoning, dismissing and fighting still do. */
bool PascalAlignment_Locked(void);
/* Writes a change such as "+5" or "-0.1". */
void PascalAlignment_Format(int tenths, char *out, int size);

enum { kPascalNobody = -1, kPascalNoItem = -1, kPascalDemon = 0x1000 };

typedef struct PascalChoiceEffect {
  int tenths;       /* change before the game asks again, opens a screen, starts a fight or gives control back */
  bool certain;     /* false when luck, or something that cannot be read, may decide otherwise */
  int least, most;  /* total this answer can still lead to, later questions and won fights included */
  bool cancel;      /* not a row of the list: what leaving it with the B button does */
  /* What else happens in the same stretch, whatever luck does: */
  bool battle;      /* it ends in a fight */
  bool locks;       /* it fixes the hero's path, see PascalAlignment_Locked */
  bool final;       /* it sets a mark in the story that no other answer sets and no scene takes back */
  int money;        /* gained, or negative when paid */
  int gains, loses; /* an item, or kPascalNoItem */
  int joins, leaves; /* 0..3 hero, heroine, law, chaos; kPascalDemon + id; or kPascalNobody */
} PascalChoiceEffect;

/* While the game waits for an answer to a question of its script: one entry for
 * each answer from the top (yes, no), and one more for leaving a list where that
 * is possible. Returns their number, or 0 when no such question is open. Talks with
 * demons count too: their answers never move the alignment. */
int PascalAlignment_Preview(PascalChoiceEffect *effects, int max);
/* The entry the cursor is on, or -1. */
int PascalAlignment_Cursor(void);

/* Fighting: what defeating the enemies now faced will do, for each of the two
 * groups (0 when nothing). Returns the sum. It is not 0 only when the hero has a
 * demon of the same kind, in the party or in the computer. */
int PascalAlignment_BattlePreview(int groups[2]);
/* Talking now: when talk is accepted and the first standing foe is of a kind the hero already has, opening the talk
 * pulls towards law, whatever is said. */
void PascalAlignment_TalkPreview(int groups[2]);

/* Choices outside the script. (The question that confirms a dismissal is also seen by PascalAlignment_Preview.) */
typedef enum PascalDeed {
  kPascalDeed_None,
  kPascalDeed_Healer,  /* in a healer's list: paying for any treatment, once for the whole visit */
  kPascalDeed_Summon,  /* in the list of demons to call: the one under the cursor */
  kPascalDeed_Dismiss, /* in the list of demons to send away for good: the one under the cursor */
} PascalDeed;
PascalDeed PascalAlignment_DeedPreview(int *tenths);
