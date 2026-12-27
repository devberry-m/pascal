#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Talking demons into joining. Everything here only reads, may be called on any frame, and is worked out from the
 * game's own script and rules. */

typedef enum PascalTalkAnswer {
  kPascalTalk_Unknown,     /* no such demon */
  kPascalTalk_CanJoin,
  /* What stands in the way, from the most to the least lasting. */
  kPascalTalk_NeverJoins,  /* no way of talking ever wins this kind */
  kPascalTalk_WrongSide,   /* law and chaos do not mix */
  kPascalTalk_LevelTooLow, /* the hero's */
  kPascalTalk_AlreadyHere, /* one of its kind is in the stock: it leaves, sometimes with a gift */
  kPascalTalk_NoRoom,      /* the computer is full */
  kPascalTalk_AreaUsed,    /* a Nuzlocke run: another one has joined here before */
  kPascalTalk_FullMoon,    /* it does not listen tonight */
  kPascalTalk_HeroUnwell,  /* the hero cannot speak */
  kPascalTalk_NotInThisFight, /* a fight of the story, or two kinds of enemies at once */
  kPascalTalk_Angered,     /* no more talk until the fight is over */
} PascalTalkAnswer;

typedef struct PascalTalk {
  PascalTalkAnswer answer;       /* the most lasting obstacle, or kPascalTalk_CanJoin */
  uint32_t obstacles;            /* all of them: bit n stands for the answer n */
  int needed_level;              /* the lowest hero level that will do */
  int least_alignment, most_alignment; /* of the hero, both ends included. See game/alignment.h. */
  int room;                      /* free places in the computer */
  char text[64];                 /* one short line for the player */
} PascalTalk;

/* Whether a demon would join now. The last two obstacles only count for the enemy that is being fought. */
PascalTalk PascalTalk_Judge(int demon);
/* The same for the enemies in front of the party. Unknown while there is no fight, NeverJoins for bosses. */
PascalTalk PascalTalk_JudgeEnemy(void);

/* What a reply does. Percentages, rounded. The three outcomes below and going on add up to 100. */
typedef struct PascalReply {
  int joins;     /* it joins at once */
  int attacks;   /* it turns on the party, or calls others. The fight goes on. */
  int ends;      /* the talk is over without harm: it leaves, or nothing comes of it */
  int mood;      /* change in what wins it over, in tenths of a point, on average. Payment is worth 20 to 100. */
  int chance;    /* it joins in the end, if the best replies follow. -1 while that is being worked out. */
  bool best;     /* no other reply has a better chance. False for all if none has any. */
  const char *hint; /* two or three words, never NULL */
} PascalReply;

enum { PASCAL_REPLIES = 8 };

/* The odds of the talk as it stands: from the fight's own menu, for a talk begun now, and while the demon waits for
 * an answer, for each reply from the top. The chances take the hero's figures, money and bag into account. */
typedef struct PascalTalkOdds {
  bool ready;    /* the chances below are worked out. It takes a few calls; go on asking once a frame. */
  int chance;    /* percent that it joins in this one talk, if all replies are the best ones */
  int count;     /* replies, 0 in the menu */
  PascalReply replies[PASCAL_REPLIES];
} PascalTalkOdds;

/* False when there is nothing to choose, or the demon cannot join anyway (see PascalTalk_JudgeEnemy). */
bool PascalTalk_Odds(PascalTalkOdds *out);
