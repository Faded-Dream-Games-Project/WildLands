#include "workshop.h"
#include "crafting.h"

#include "skills.h"

// Sample all inputs before publishing outputs. One wire segment costs one
// signal level and one tick, independent of chunk and placement order.
static bool directional(BlockId b) {
    return b == BLOCK_REPEATER || b == BLOCK_COMPARATOR || b == BLOCK_OBSERVER ||
           (b >= BLOCK_AND && b <= BLOCK_MEMORY && b != BLOCK_CLOCK);
}
int signal_at(Workshop *a, Coord p) {
    Voxel v = sample_at(a, p);
    if (!block_device(v.id)) return 0;
    Shape sh = block_info(v.id).shape;
    if (sh == SH_BUTTON || sh == SH_PLATE || directional(v.id)) return (v.state & ST_POWER) >> 4;
    switch (v.id) {
    case BLOCK_LEVER:
    case BLOCK_RUNE_DUST:
    case BLOCK_DAYLIGHT:
    case BLOCK_TRIPWIRE:
    case BLOCK_TARGET:
    case BLOCK_VIBRATION:
    case BLOCK_CLOCK:
    case BLOCK_GEAR:
    case BLOCK_SHAFT:
    case BLOCK_WATER_WHEEL:
    case BLOCK_WINDMILL:
    case BLOCK_DETECTOR: return (v.state & ST_POWER) >> 4;
    default: return 0;
    }
}
static Coord neighbor(Coord p, int i) {
    return i < 4 ? ahead(p, i) : point(p, 0, i == 4 ? 1 : -1, 0);
}
static int input(Workshop *a, Coord p, int i) {
    Coord n = neighbor(p, i);
    Voxel v = sample_at(a, n);
    if (directional(v.id) && !coord_equal(ahead(n, v.state), p)) return 0;
    return signal_at(a, n);
}
static int strongest(Workshop *a, Coord p) {
    int level = 0;
    for (int i = 0; i < 6; i++) {
        int q = input(a, p, i);
        if (q > level) level = q;
    }
    return level;
}
static bool touches(Workshop *a, Coord p, BlockId b) {
    for (int i = 0; i < 6; i++)
        if (sample_at(a, neighbor(p, i)).id == b) return true;
    return false;
}
static bool standing(Workshop *a, Coord p) {
    Coord c = player_cell(a);
    return c.x == p.x && c.z == p.z && (c.y == p.y || c.y == p.y + 1);
}
static bool occupied(Workshop *a, Coord p) {
    if (standing(a, p)) return true;
    Vector3 q = relative(a, p);
    if (a->critters)
        for (int i = 0; i < MAX_CRITTERS; i++) {
            Critter *c = &a->critters->items[i];
            if (c->active && fabsf(c->pos.x - q.x - .5f) < .6f && fabsf(c->pos.z - q.z - .5f) < .6f &&
                fabsf(c->pos.y - q.y) < .8f)
                return true;
        }
    return false;
}
static void lift(Workshop *a, Coord p) {
    if (!standing(a, p)) return;
    int sign = IsKeyDown(KEY_LEFT_SHIFT) ? -1 : 1;
    for (int i = 1; i <= 32; i++) {
        Coord q = point(p, 0, sign * i, 0);
        if (sample_at(a, q).id == BLOCK_ELEVATOR && resident(a, q) && !sample_at(a, point(q, 0, 1, 0)).id &&
            !sample_at(a, point(q, 0, 2, 0)).id) {
            a->player->pos.y = relative(a, q).y + 1;
            a->player->vel.y = 0;
            return;
        }
    }
    feedback(a, "Place another lift above or below. Shift + V descends.");
}
void machine_use(Workshop *a, Coord p) {
    Voxel v = sample_at(a, p);
    Shape sh = block_info(v.id).shape;
    if (block_door(v.id) || v.id == BLOCK_LEVER || block_vehicle(v.id)) {
        v.state ^= ST_OPEN;
        if (sh == SH_DOOR) {
            Coord q = point(p, 0, v.state & ST_UPPER ? -1 : 1, 0);
            Voxel pair = sample_at(a, q);
            if (pair.id == v.id) {
                pair.state = (pair.state & ~ST_OPEN) | (v.state & ST_OPEN);
                write_at(a, q, pair);
            }
        }
    } else if (sh == SH_BUTTON || v.id == BLOCK_TARGET)
        v.state = (v.state % ST_DATA) + 5 * ST_DATA;
    else if (v.id == BLOCK_NOTE) {
        a->note = 1 + (v.state / ST_DATA + 1) % 24;
        v.state = (v.state % ST_DATA) + (a->note - 1) * ST_DATA;
    } else if (v.id == BLOCK_ELEVATOR) {
        lift(a, p);
        return;
    } else
        return;
    write_at(a, p, v);
    a->event = p;
}
static bool move_block(Workshop *a, Coord from, Coord to, Voxel v) {
    if (!resident(a, to) || sample_at(a, to).id || !resident(a, from)) return false;
    int box = store_at(a, from, v.id, false);
    if (!write_at(a, to, v)) return false;
    if (!write_at(a, from, (Voxel){ 0 })) {
        write_at(a, to, (Voxel){ 0 });
        return false;
    }
    if (box >= 0) a->data->stores[box].key = to;
    return true;
}
static void piston(Workshop *a, Coord p, Voxel v, bool extend) {
    Coord q = ahead(p, v.state), r = ahead(q, v.state);
    Voxel b = sample_at(a, extend ? q : r);
    if (!b.id || b.id == BLOCK_BEDROCK || b.id == BLOCK_PORTAL || block_device(b.id) ||
        block_container(b.id) || !block_is_solid(b.id) || standing(a, extend ? r : q))
        return;
    move_block(a, extend ? q : r, extend ? r : q, b);
}
static Store *box_at(Workshop *a, Coord p, bool create) {
    BlockId id = sample_at(a, p).id;
    if (!block_container(id) || id == BLOCK_SAFE || id == BLOCK_TERMINAL || !resident(a, p)) return NULL;
    int k = store_at(a, p, id, create);
    return k < 0 ? NULL : &a->data->stores[k];
}
static bool accepts(Store *s, ItemId id) {
    if (s->type == BLOCK_FILTER && s->filter && id != s->filter) return false;
    if (s->type == BLOCK_FLUID_PIPE) return id == ITEM_WATER || id == ITEM_LAVA;
    if (s->type == BLOCK_GAS_PIPE) return id == ITEM_GAS;
    return true;
}
static bool insert(Store *s, ItemStack stack) {
    if (!s || !accepts(s, stack.id)) return false;
    int n = s->type == BLOCK_CRAFTER ? 9 : store_slots(s->type);
    for (int i = 0; i < n; i++) {
        ItemStack *dst = s->slot + i;
        if (!dst->id ||
            (stack_matches(&stack, dst) && dst->count + stack.count <= item_max_stack(stack.id))) {
            stack_merge(dst, &stack);
            return true;
        }
    }
    return false;
}
static void spend(ItemStack *s) {
    if (!--s->count) *s = stack_empty();
}
static void transfer(Store *from, Store *to) {
    if (!from || !to || from == to) return;
    for (int i = from->type == BLOCK_CRAFTER ? 9 : 0; i < store_slots(from->type); i++) {
        ItemStack *s = from->slot + i;
        if (!s->id) continue;
        ItemStack single = *s;
        single.count = 1;
        if (insert(to, single)) {
            spend(s);
            return;
        }
    }
}
static void collect(Workshop *a, Store *s, Coord p) {
    if (!a->drops || !s) return;
    Vector3 v = relative(a, p);
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        ItemDropEntity *e = a->drops->items + i;
        if (e->active && fabsf(e->pos.x - v.x - .5f) < .8f && fabsf(e->pos.z - v.z - .5f) < .8f &&
            e->pos.y >= v.y && e->pos.y < v.y + 2 &&
            insert(s, (ItemStack){ e->id, 1, e->wear, e->mods, e->tag })) {
            if (!--e->count) drops_remove(a->drops, e);
            return;
        }
    }
}
static void transport(Workshop *a, Coord p, Voxel v) {
    BlockId id = v.id;
    bool down = id == BLOCK_HOPPER || id == BLOCK_CHUTE;
    Coord dest = down ? point(p, 0, -1, 0) : ahead(p, v.state);
    Coord src = down ? point(p, 0, 1, 0) : ahead(p, v.state + 2);
    Store *s = box_at(a, p, true);
    if (!s) return;
    if (id == BLOCK_CRAFTER) {
        const Recipe *r = crafting_result(s->slot, 3, 3);
        if (r) {
            ItemStack out = stack_make(r->output, r->count);
            if (!s->slot[9].id || (stack_matches(s->slot + 9, &out) &&
                                   s->slot[9].count + out.count <= item_max_stack(out.id))) {
                crafting_consume(s->slot, 3, 3);
                stack_merge(s->slot + 9, &out);
            }
        }
    } else {
        if (down || id == BLOCK_BELT) collect(a, s, p);
        transfer(box_at(a, src, false), s);
    }
    transfer(s, box_at(a, dest, true));
}
static void eject(Workshop *a, Coord p, Voxel v) {
    Store *s = box_at(a, p, false);
    if (!s) return;
    Coord dest = ahead(p, v.state);
    if (!resident(a, dest)) return;
    Store *to = box_at(a, dest, true);
    if (to) {
        transfer(s, to);
        return;
    }
    if (sample_at(a, dest).id) return;
    for (int i = 0; i < STORE_SLOTS; i++) {
        ItemStack *stack = &s->slot[i];
        if (!stack->id) continue;
        if (v.id == BLOCK_DISPENSER && item_is_block(stack->id)) {
            if (block_info(stack->id).shape == SH_DOOR) continue;
            if (!standing(a, dest) && write_at(a, dest, (Voxel){ stack->id, v.state & 3 })) spend(stack);
        } else if (a->drops) {
            Vector3 at = relative(a, dest);
            at.x += .5f;
            at.y += .4f;
            at.z += .5f;
            ItemStack one = *stack;
            one.count = 1;
            if (drops_stack(a->drops, at, one)) spend(stack);
        }
        return;
    }
}
static void drive(Workshop *a, Coord p, Voxel v) {
    bool boat = v.id == BLOCK_BOAT || v.id == BLOCK_RAFT;
    Voxel rail = sample_at(a, point(p, 0, -1, 0));
    bool rider = a->riding && coord_equal(a->vehicle, p);
    if (v.id == BLOCK_HOPPER_CART) collect(a, box_at(a, p, true), p);
    if (rail.id == BLOCK_ACTIVATOR && (rail.state & ST_POWER)) {
        if (rider) a->riding = false;
        if (v.id == BLOCK_BLAST_CART) {
            for (int y = -1; y < 2; y++)
                for (int x = -1; x < 2; x++)
                    for (int z = -1; z < 2; z++) {
                        Coord t = point(p, x, y, z);
                        BlockId b = sample_at(a, t).id;
                        if (b && resident(a, t) && b != BLOCK_BEDROCK && b != BLOCK_PORTAL &&
                            store_empty(a, t, b))
                            write_at(a, t, (Voxel){ 0 });
                    }
        }
        return;
    }
    bool boost = rail.id == BLOCK_POWER_RAIL && (rail.state & ST_POWER);
    if (!boost && a->tick % 3) return;
    if (rider && boat) v.state |= ST_OPEN;
    if (v.id == BLOCK_FURNACE_CART && v.state / ST_DATA == 0) {
        Store *s = box_at(a, p, false);
        if (s && s->slot[0].id == ITEM_COAL) {
            spend(s->slot);
            v.state += 60 * ST_DATA;
        }
    }
    if (v.id == BLOCK_FURNACE_CART && v.state >= ST_DATA) {
        v.state -= ST_DATA;
        boost = true;
    }
    if (boost)
        v.state |= ST_OPEN;
    else if (rail.id == BLOCK_POWER_RAIL)
        v.state &= ~ST_OPEN;
    if (!(v.state & ST_OPEN)) {
        if (v.state != sample_at(a, p).state) write_at(a, p, v);
        return;
    }
    int d = boat && rider ? direction(a) : v.state & 3;
    int turns[] = { 0, 1, 3 };
    for (int i = 0; i < (boat ? 1 : 3); i++) {
        int dir = (d + turns[i]) & 3;
        Coord dest = ahead(p, dir);
        BlockId floor = sample_at(a, point(dest, 0, -1, 0)).id;
        if (boat ? !block_has_water(floor) : !block_rail(floor)) continue;
        if (rider && (sample_at(a, point(dest, 0, 1, 0)).id || sample_at(a, point(dest, 0, 2, 0)).id))
            continue;
        v.state = (v.state & ~ST_FACE) | dir;
        if (move_block(a, p, dest, v)) {
            if (rider) {
                a->vehicle = dest;
                Vector3 at = relative(a, dest);
                a->player->pos = (Vector3){ at.x + .5f, at.y + 1, at.z + .5f };
            }
            return;
        }
    }
    v.state &= ~ST_OPEN;
    write_at(a, p, v);
}
static int growth(Workshop *a, Coord p, Voxel v, float daylight) {
    int stage = v.state / ST_DATA;
    /* Green Thumb checks the crops more often, so they grow about a third faster. */
    if (stage >= 3 || a->tick % (skill_perk(a->progress, SKILL_FARMING, 0) ? 24 : 32)) return stage;
    bool wet = false, roof = false, pollen = false;
    for (int i = -2; i <= 2; i++)
        for (int j = -2; j <= 2; j++) {
            BlockId b = sample_at(a, point(p, i, -1, j)).id;
            wet |= b == BLOCK_IRRIGATION || block_has_water(b);
            b = sample_at(a, point(p, i, 0, j)).id;
            pollen |= block_is_flower(b) || block_info(b).shape == SH_CROP;
        }
    for (int i = 1; i <= 6; i++) roof |= block_is_transparent(sample_at(a, point(p, 0, i, 0)).id);
    if (v.id == BLOCK_BEEHIVE) return stage + (pollen && daylight > .25f);
    if ((daylight > .25f || roof || touches(a, p, BLOCK_TORCH)) && (wet || roof || a->tick % 128 == 0))
        stage++;
    return stage;
}
typedef struct Device {
    Coord p;
    Voxel before, next;
} Device;
static uint16_t evaluate(Workshop *a, Coord p, Voxel v, float sunlight) {
    int data = v.state / ST_DATA, flags = v.state & (ST_FACE | ST_UPPER | ST_WET | ST_OPEN), d = v.state & 3;
    BlockId b = v.id;
    Shape shape = block_info(b).shape;
    if (block_vehicle(b) || b == BLOCK_FARMLAND || b == BLOCK_IRRIGATION || b == BLOCK_RAIL) return v.state;
    if (shape == SH_CROP || b == BLOCK_BEEHIVE) return flags + ST_DATA * growth(a, p, v, sunlight);
    int power = strongest(a, p), out = power;
    bool rising = power && !(v.state & ST_EDGE);
    if (block_door(b)) {
        if (shape == SH_DOOR) {
            Coord pair = point(p, 0, flags & ST_UPPER ? -1 : 1, 0);
            if (sample_at(a, pair).id == b) power = out = power ? power : strongest(a, pair);
        }
        if (power)
            flags |= ST_OPEN;
        else if (v.state & ST_EDGE)
            flags &= ~ST_OPEN;
    } else if (shape == SH_BUTTON || b == BLOCK_TARGET) {
        out = data ? 15 : 0;
        if (data) data--;
    } else if (shape == SH_PLATE || b == BLOCK_TRIPWIRE)
        out = occupied(a, p) ? 15 : 0;
    else
        switch (b) {
        case BLOCK_LEVER: out = flags & ST_OPEN ? 15 : 0; break;
        case BLOCK_RUNE_DUST:
        case BLOCK_GEAR:
        case BLOCK_SHAFT: out = power ? power - 1 : 0; break;
        case BLOCK_REPEATER: out = input(a, p, (d + 2) & 3) ? 15 : 0; break;
        case BLOCK_COMPARATOR: {
            int rear = input(a, p, (d + 2) & 3);
            Store *s = box_at(a, ahead(p, d + 2), false);
            if (s) {
                int n = 0;
                for (int i = 0; i < store_slots(s->type); i++) n += !!s->slot[i].id;
                rear = (15 * n + store_slots(s->type) - 1) / store_slots(s->type);
            }
            out = rear >= input(a, p, (d + 1) & 3) && rear >= input(a, p, (d + 3) & 3) ? rear : 0;
            break;
        }
        case BLOCK_AND:
        case BLOCK_OR:
        case BLOCK_XOR:
        case BLOCK_NOT: {
            bool left = input(a, p, (d + 1) & 3), right = input(a, p, (d + 3) & 3);
            bool high = b == BLOCK_AND   ? left && right
                        : b == BLOCK_OR  ? left || right
                        : b == BLOCK_XOR ? left != right
                                         : !input(a, p, (d + 2) & 3);
            out = high ? 15 : 0;
            break;
        }
        case BLOCK_CLOCK: out = ((a->tick / 8) & 1) ? 15 : 0; break;
        case BLOCK_MEMORY:
            if (rising) flags ^= ST_OPEN;
            out = flags & ST_OPEN ? 15 : 0;
            break;
        case BLOCK_COUNTER:
            if (rising) data = (data + 1) % 16;
            out = data & 15;
            break;
        case BLOCK_OBSERVER: {
            Voxel watched = sample_at(a, ahead(p, d + 2));
            int code = (watched.id + watched.state * 13 + (watched.state >> 6)) & 63;
            out = data != code ? 15 : 0;
            data = code;
            break;
        }
        case BLOCK_VIBRATION: out = nearby(a->event, p, 6) ? 15 : 0; break;
        case BLOCK_DAYLIGHT: out = roundf(15 * sunlight); break;
        case BLOCK_WINDMILL: out = !sample_at(a, point(p, 0, 1, 0)).id ? 15 : 0; break;
        case BLOCK_WATER_WHEEL: out = touches(a, p, BLOCK_WATER) ? 15 : 0; break;
        case BLOCK_DETECTOR: out = block_vehicle(sample_at(a, point(p, 0, 1, 0)).id) ? 15 : 0; break;
        default: break;
        }
    return flags | (power ? ST_EDGE : 0) | (out << 4) | (data * ST_DATA);
}
static void actuate(Workshop *a, Coord p, Voxel v, Voxel old) {
    bool on = v.state & ST_POWER, rise = on && !(old.state & ST_POWER);
    if (block_vehicle(v.id)) {
        drive(a, p, v);
        return;
    }
    switch (v.id) {
    case BLOCK_PISTON:
    case BLOCK_STICKY_PISTON:
        if (rise || (!on && (old.state & ST_POWER) && v.id == BLOCK_STICKY_PISTON)) piston(a, p, v, on);
        break;
    case BLOCK_NOTE:
        if (rise) a->note = 1 + v.state / ST_DATA;
        break;
    case BLOCK_DROPPER:
    case BLOCK_DISPENSER:
        if (rise) eject(a, p, v);
        break;
    case BLOCK_ELEVATOR:
        if (rise) lift(a, p);
        break;
    case BLOCK_BEACON:
        if (a->survival && nearby(p, player_cell(a), 8)) survival_heal(a->survival, .4f);
        break;
    case BLOCK_SPAWNER:
        if (a->critters && a->tick % 160 == 0 && !sample_at(a, point(p, 0, 1, 0)).id) {
            for (int i = 0; i < MAX_CRITTERS; i++)
                if (!a->critters->items[i].active) {
                    Vector3 pos = relative(a, p);
                    pos.x += .5f;
                    pos.y++;
                    pos.z += .5f;
                    a->critters->items[i] =
                        (Critter){ .pos = pos, .active = true, .kind = i % 2, .speed = 1 };
                    break;
                }
        }
        break;
    default: break;
    }
    if (v.id == BLOCK_BELT && on && standing(a, p)) {
        Coord q = ahead(p, v.state);
        if (!sample_at(a, point(q, 0, 1, 0)).id && !sample_at(a, point(q, 0, 2, 0)).id &&
            (!sample_at(a, q).id || sample_at(a, q).id == BLOCK_BELT)) {
            a->player->pos.x += (q.x - p.x) * .22f;
            a->player->pos.z += (q.z - p.z) * .22f;
        }
    }
    if (a->tick % 4 == 0 && ((v.id == BLOCK_HOPPER && !on) || (v.id == BLOCK_BELT && on) ||
                             (v.id >= BLOCK_CHUTE && v.id <= BLOCK_CRAFTER)))
        transport(a, p, v);
}
void machine_tick(Workshop *a, float sunlight) {
    a->tick++;
    Coord center = player_cell(a);
    Device *list = NULL;
    int count = 0, cap = 0;
    for (int k = 0; k < a->world->chunk_count; k++) {
        Chunk *c = a->world->chunks[k];
        if (c->generating || !nearby(chunk_of(center.x, center.y, center.z), c->key, 3)) continue;
        ChunkBlocks *b = &c->blocks;
        bool active = b->direct != NULL;
        for (unsigned j = 0; !active && j < b->count; j++) active = block_device(b->palette[j]);
        if (!active) continue;
        for (int i = 0; i < CHUNK_VOLUME; i++) {
            BlockId id = chunk_get(b, i);
            if (!block_device(id)) continue;
            Coord p = { c->key.x * 16 + (i & 15), c->key.y * 16 + (i >> 8), c->key.z * 16 + ((i >> 4) & 15) };
            if (!nearby(center, p, 48)) continue;
            if (count == cap) {
                cap = cap ? cap * 2 : 64;
                Device *next = realloc(list, cap * sizeof *list);
                if (!next) {
                    free(list);
                    return;
                }
                list = next;
            }
            Voxel v = { id, b->states ? b->states[i] : 0 };
            list[count++] = (Device){ p, v, { id, evaluate(a, p, v, sunlight) } };
        }
    }
    for (int i = 0; i < count; i++) {
        Device t = list[i];
        if (t.next.state != t.before.state) write_at(a, t.p, t.next);
    }
    for (int i = 0; i < count; i++) {
        Device t = list[i];
        if (sample_at(a, t.p).id == t.next.id) actuate(a, t.p, t.next, t.before);
    }
    free(list);
    a->event = (Coord){ 0, WORLD_LIMIT, 0 };
}
