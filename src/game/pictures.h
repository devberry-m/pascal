#pragma once
#include <stdint.h>

/* Demons as they stand in battle, and the people of the party, put together from the ROM. Changes nothing and may be called on any frame. */

enum { kPascalPictureWidth = 64, kPascalPictureHeight = 80 }; /* the largest fill it; they stand at its lower edge */

/* ARGB, row by row, with alpha for what is see-through, or NULL if there is no such demon; from 0x100 on they are
 * the bosses. Many move while they wait:
 * `time` is in pictures, 60 a second. What the game shows for less than four of them is mixed as the eye would, since
 * enlarged it would only flicker. The next call changes the picture. */
const uint32_t *PascalPicture_Demon(int demon, uint32_t time);

/* The same for one of the four people, numbered as their records are, as the story has them look by now. */
const uint32_t *PascalPicture_Person(int person);
