#pragma once
#include <stddef.h>
#include <stdint.h>

/* The battery save on the disk. The one from before is kept beside it, with ".bak" behind its name. A file that could
 * not be read is never written over: before the next save it goes out of the way, to ".unread". */

/* Fills `bytes` from the file, or from its backup if the file is there but cannot be read. Else they stay as they are. */
void PascalSaveFile_Read(const char *path, uint8_t *bytes, size_t size);
/* Writes only what is not in the file yet. 0 if that failed; then the files are as they were, or can be told by their names. */
int PascalSaveFile_Write(const char *path, const uint8_t *bytes, size_t size);
/* What the player has to know about the file that was read last, or NULL. */
const char *PascalSaveFile_Trouble(void);
