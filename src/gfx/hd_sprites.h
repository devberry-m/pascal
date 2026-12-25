#pragma once
#include <stdint.h>

/* Replaces hardware sprites that have a picture in hd/sprites/<hash>.png. The
 * hash covers the sprite's pixels and its palette, and the picture must be
 * `scale` times the sprite's size. `field` is the original picture, `pixels`
 * the same picture enlarged by `scale`.
 *
 * With PASCAL_DUMP_SPRITES set to a folder, every sprite seen is written there
 * as <hash>.png at its original size. Those files are the game's own graphics:
 * keep them out of the repository. */
void PascalHdSprites_Draw(uint32_t *pixels, const uint32_t *field, int width, int height,
                          int scale);
