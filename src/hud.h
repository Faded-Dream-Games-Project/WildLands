#ifndef WILDLANDS_HUD_H
#define WILDLANDS_HUD_H

#include <stdbool.h>

#include "assets.h"
#include "player.h"

void hud_draw(const Player *p, const Assets *assets, bool paused, int fps);

#endif
