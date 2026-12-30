#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The fan translations that a player may bring as patch files for the cartridge.
 * A patch is applied to a copy of the ROM in memory. The game never runs from
 * that copy: only its English is read. Either patch works without the other. */
typedef enum PascalPatch { kPascalPatch_AeonGenesis, kPascalPatch_Orden, kPascalPatchCount } PascalPatch;

/* The patched copy, or NULL if the player has not chosen that patch. */
const uint8_t *PascalPatch_Image(PascalPatch patch);
/* The player's own ROM, laid out the same way. */
const uint8_t *PascalPatch_Stock(void);

/* A byte of a copy, by the address the console sees. */
static inline uint8_t PascalPatch_Byte(const uint8_t *image, uint32_t address) {
  const uint32_t bank = (address >> 16) & 0x3F;
  if (!image || (image == PascalPatch_Stock() && bank >= 0x30)) return 0;
  return image[bank * 0x8000u + (address & 0x7FFFu)];
}
