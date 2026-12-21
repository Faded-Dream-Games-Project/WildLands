#ifndef WILDLANDS_HUD_H
#define WILDLANDS_HUD_H

#include <stdbool.h>

#include "assets.h"
#include "player.h"

/* Draws the in-game HUD. gameplay_active is false while the pause menu is open.
 * toast may be NULL or an empty string. */
void hud_draw(const Player *p, const Assets *assets, bool gameplay_active, int fps, const char *toast);

#endif
