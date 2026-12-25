#pragma once
#include <stddef.h>

/* Words about items and skills: one sentence from translations/en/descriptions.txt, and a line of facts from the ROM.
 * All of it is ASCII, but for the middle dot (U+00B7) between facts. */

/* NULL if there is none. The file is read once, on the first call. */
const char *PascalDescribe_Item(int item);
const char *PascalDescribe_Skill(int skill);

/* Such as "Sword · attack 38 · hit 12 · Str +2 · men only". Empty for unused numbers. Whole facts are left out at the
 * end if `size` is too small; 160 bytes hold them all. */
void PascalDescribe_ItemFacts(int item, char *out, size_t size);
void PascalDescribe_SkillFacts(int skill, char *out, size_t size);

/* 0 where shops do not trade in it. Either may be NULL. */
void PascalDescribe_Prices(int item, int *buy, int *sell);

/* "Fire", "Expel" and so on, and "poison", "sleep" and so on; "" for none. For panels that list these themselves. */
const char *PascalDescribe_Kind(int kind);
const char *PascalDescribe_Ailment(int ailment);
