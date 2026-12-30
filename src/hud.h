#ifndef WILDLANDS_HUD_H
#define WILDLANDS_HUD_H

#include <stdbool.h>

#include "assets.h"
#include "inventory.h"
#include "player.h"
#include "settings.h"
#include "sky.h"
#include "weather.h"
#include "world.h"

/* Draws the in-game HUD. gameplay_active is false while the pause menu is open.
 * toast may be NULL or an empty string. */
void hud_draw(const Player *p, const Inventory *inv, const Assets *assets, bool gameplay_active, int fps,
              const char *toast, const Settings *settings, const Sky *sky,
              const Weather *wx, const World *world);

#endif
