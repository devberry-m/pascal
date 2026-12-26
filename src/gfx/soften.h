/* Limits how fast what is shown may change color, for "Less flashing". */
#ifndef PASCAL_GFX_SOFTEN_H
#define PASCAL_GFX_SOFTEN_H

#include <stdint.h>

/* Each picture is compared with the one shown before it in the same place. */
typedef enum {
  kPascalSoften_Game, /* the original picture */
  kPascalSoften_View, /* the part of it that the wide screen enlarges */
  kPascalSoften_Wide, /* the finished wide screen */
  kPascalSoften_Count,
} PascalSoften;

/* Softens `pixels` in place; rows are `pitch` pixels apart. Does nothing while the setting is off. */
void PascalSoften_Apply(PascalSoften place, uint32_t *pixels, int width, int height, int pitch);
void PascalSoften_Forget(void);

#endif
