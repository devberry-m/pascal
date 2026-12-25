#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Files the player chooses, on their own or in a zip archive. */

typedef struct PascalPlayerFile {
  uint8_t *data; /* NULL if there is none; to be freed */
  size_t size;
} PascalPlayerFile;

/* Nothing if it is missing or longer than the limit. */
PascalPlayerFile PascalPlayerFile_Read(const char *path, size_t limit);
/* The first file in the archive that `wanted` accepts. */
PascalPlayerFile PascalPlayerFile_Unzip(const PascalPlayerFile *zip, size_t limit,
                                        bool (*wanted)(const uint8_t *data, size_t size));

/* A number of up to four bytes, the lowest first. */
static inline uint32_t PascalPlayerFile_Little(const uint8_t *p, int bytes) {
  uint32_t value = 0;
  for (int i = 0; i < bytes; i++) value |= (uint32_t)p[i] << 8 * i;
  return value;
}

/* Notes why a file that the player has chosen is of no use, for the log and the settings menu. */
void PascalPlayerFile_Refuse(const char *whose, const char *why);
/* The first of these, such as "Orden file: not found", or NULL. */
const char *PascalPlayerFile_Refused(void);
