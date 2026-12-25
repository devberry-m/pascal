#pragma once

/* Reads UTF-8 text aloud when the Speech setting is on, cutting off whatever is
 * still being said. Passing the same text again does nothing, so a caller may
 * pass what is on screen every frame; pass "" in between to have it repeated. */
void PascalSpeech_Say(const char *utf8);
