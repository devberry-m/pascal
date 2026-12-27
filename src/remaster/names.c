#include <ctype.h>
#include <string.h>

#include "config/runtime_config.h"
#include "remaster/ui.h"

const char *PascalUi_NameOf(PascalThing thing, int number) {
  const char *original = g_pascal_config.english ? NULL : PascalScript_OriginalNameOf(thing, number);
  return original ? original : PascalScript_NameOf(thing, number);
}

void PascalUi_PersonName(const uint8_t *name, char *out, size_t size) {
  if (g_pascal_config.english) PascalScript_Name(name, out, size);
  else PascalScript_OriginalName(name, out, size);
}

/* The game has no word for it among its races: the four people have none. */
const char *PascalUi_HumanName(void) {
  return g_pascal_config.english ? "Human" : "\xEE\x80\xBA\xEE\x81\x92\xEE\x84\xAD\xEE\x81\x92"; /* ni n ge n */
}

/* Pascal himself, who is no kind of his own in the lists of a fusion. */
const char *PascalUi_DogName(void) {
  return g_pascal_config.english ? "Pascal" : "\xEE\x89\xB6\xEE\x81\xA9\xEE\x81\xA2\xEE\x82\x85"; /* pa su ka ru */
}

/* As the game's own people say them. */
const char *PascalUi_SideName(PascalLeaning side) {
  static const char *const kEnglish[] = {"Law", "Neutral", "Chaos"};
  static const char *const kOriginal[] = {
    "\xEE\x82\x87\xEE\x81\x9F",                         /* ro u */
    "\xEE\x81\xB2\xEE\x82\x90\xEE\x81\x9A\xEE\x81\xB0\xEE\x82\x83\xEE\x82\x85", /* ni yu - to ra ru */
    "\xEE\x81\xA2\xEE\x81\xA1\xEE\x81\xA9",             /* ka o su */
  };
  return (g_pascal_config.english ? kEnglish : kOriginal)[side];
}

const char *PascalUi_WithSides(const char *text) {
  enum { kSides = 3, kLongest = 480, kAtOnce = 4 };
  static const char *const kWords[kSides] = {"Law", "Neutral", "Chaos"};
  static char out[kAtOnce][kLongest];
  static int turn;
  if (g_pascal_config.english || !text || (!strstr(text, "Law") && !strstr(text, "Neutral") && !strstr(text, "Chaos")))
    return text;
  char *to = out[turn = (turn + 1) % kAtOnce];
  size_t used = 0;
  for (const char *from = text; *from;) {
    const char *add = from;
    size_t taken = 1, length = 1;
    for (int i = 0; i < kSides && (from == text || !isalpha((unsigned char)from[-1])); i++) {
      const size_t word = strlen(kWords[i]);
      if (strncmp(from, kWords[i], word) || isalpha((unsigned char)from[word])) continue;
      add = PascalUi_SideName((PascalLeaning)i), length = strlen(add), taken = word;
    }
    if (used + length >= kLongest) break;
    memcpy(to + used, add, length);
    used += length, from += taken;
  }
  to[used] = 0;
  return to;
}
