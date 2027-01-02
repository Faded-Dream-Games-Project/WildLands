#ifndef WILDLANDS_HUD_H
#define WILDLANDS_HUD_H

#include <stdbool.h>

#include "assets.h"
#include "entity.h"
#include "inventory.h"
#include "player.h"
#include "settings.h"
#include "sky.h"
#include "survival.h"
#include "weather.h"
#include "world.h"

/* Draws the in-game HUD.
 * toast may be NULL or an empty string; critters may be NULL (the debug
 * overlay then shows no census). */
void hud_draw(const Player *p, const Inventory *inv, const Assets *assets, const Keybinds *keys,
              float tip_time, int fps, const char *toast, const Settings *settings, const Sky *sky,
              const Weather *wx, const World *world, const Survival *sv, const Critters *critters);

/* Survival HUD pieces (hud_survival.c). */
void hud_survival_draw(const Survival *sv, const Assets *assets, float scale, int x0, int y0, int width);
void hud_effects_draw(const Survival *sv, const Assets *assets, float scale);
void hud_damage_draw(const Survival *sv, float scale);

#endif
