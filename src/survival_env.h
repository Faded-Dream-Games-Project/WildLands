#ifndef WILDLANDS_SURVIVAL_ENV_H
#define WILDLANDS_SURVIVAL_ENV_H

#include "raylib.h"
#include "survival.h"

/* Fills an environment from the world. `last` remembers the previous feet
 * position for movement; reset it when the player teleports. */
struct World;
struct Sky;
struct Weather;
void survival_probe(SurvivalEnv *env, const struct World *w, Vector3 feet, bool on_ground, bool sprinting,
                    bool flying, bool creative, ItemId held, const struct Sky *sky, const struct Weather *wx,
                    Vector3 *last);
/* True when a bed at `bed` still exists with two free cells above it. */
bool survival_bed_intact(const struct World *w, Coord bed);

#endif
