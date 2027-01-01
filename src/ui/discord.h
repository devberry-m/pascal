#pragma once

/* The player's status on Discord, if they want one (DiscordStatus in pascal.ini). This only talks to the Discord
 * program on the same computer, through the socket or pipe it opens for games, and never to the internet. Without
 * PASCAL_DISCORD_APPLICATION, the number of an application registered with Discord, there is no such setting. */

struct PascalPresence;
/* Whenever it may have changed. Most calls do nothing. */
void PascalDiscord_Show(const struct PascalPresence *presence);
void PascalDiscord_Quit(void);
