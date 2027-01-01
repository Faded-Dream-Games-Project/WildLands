/* LAN entity replication over a real loopback connection: the host's tables
 * snapshot onto the wire and rebuild on the client, blends chase the targets,
 * vanished slots are released, and the strike/pickup/grant/fire/feed/
 * inventory/notice round trips carry their fields. */
#define _POSIX_C_SOURCE 200809L

#include "remote.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static bool wait_kind(Net *n, NetKind kind, NetEvent *out) {
    for (int spin = 0; spin < 200000000; spin++) {
        NetEvent e;
        while (net_poll(n, &e)) {
            if (e.kind == kind) {
                if (out) *out = e;
                return true;
            }
        }
    }
    return false;
}

int main(void) {
    static Ecs host_ecs, client_ecs;
    ecs_init(&host_ecs);
    ecs_init(&client_ecs);
    static Critters host_cs, client_cs;
    host_cs.ecs = &host_ecs, client_cs.ecs = &client_ecs;
    static ItemDrops host_drops, client_drops;
    host_drops.ecs = &host_ecs, client_drops.ecs = &client_ecs;
    static Projectiles host_shots, client_shots;
    host_shots.ecs = &host_ecs, client_shots.ecs = &client_ecs;

    setbuf(stdout, NULL);
    Net *host = net_host("127.0.0.1", 0);
    assert(host && net_port(host) > 0);
    Net *client = net_join("127.0.0.1", net_port(host), "Cid", "9.9.9");
    assert(client);
    NetEvent ev;
    assert(wait_kind(host, NET_HELLO, &ev) && !strcmp(ev.text, "Cid"));
    int cid = ev.from;
    assert(net_welcome(host, cid, 7, 3, -5, 7, .5f, NET_WELCOME_SEASONS));
    assert(wait_kind(client, NET_WELCOME, &ev) && ev.seed == 7 && ev.your_id == cid && ev.flags & NET_WELCOME_SEASONS);

    /* The host owns a tamed sheep, a plank drop and a burning arrow. The
     * world origin is (3, -5, 7): absolute = local + (48, -80, 112). */
    Critter *sheep = critters_place(&host_cs, CRE_SHEEP, (Vector3){ 8, 240, 8 });
    assert(sheep);
    int slot = (int)(sheep - host_cs.items);
    sheep->tamed = true;
    sheep->health = 7;
    assert(drops_stack(&host_drops, (Vector3){ 9, 240, 9 }, (ItemStack){ BLOCK_PLANKS, 3, 1, 2, 3 }));
    int drop_slot = -1;
    for (int i = 0; i < MAX_ITEM_DROPS; i++)
        if (host_drops.items[i].active) drop_slot = i;
    assert(drop_slot >= 0);
    assert(projectiles_fire(&host_shots, 8, 241, 8, 1, 0, 0, 26, 4, ARROW_FIRE));

    NetCritter nc[NET_MAX_STATE_CRITTERS];
    NetDrop nd[NET_MAX_STATE_DROPS];
    NetShot ns[NET_MAX_STATE_SHOTS];
    int cn, dn, sn;
    remote_snapshot(&host_cs, &host_drops, &host_shots, 3, -5, 7, nc, &cn, nd, &dn, ns, &sn);
    assert(cn == 1 && dn == 1 && sn == 1);
    assert(nc[0].slot == slot && nc[0].kind == CRE_SHEEP && (nc[0].flags & NET_CRIT_TAMED));
    assert(fabsf(nc[0].health - 7) < .05f);
    assert(nc[0].pos.x == 56 && nc[0].pos.y == 160 && nc[0].pos.z == 120); /* absolute blocks */
    assert(nd[0].item == BLOCK_PLANKS && nd[0].count == 3 && nd[0].mods == 2 && nd[0].tag == 3);
    assert(ns[0].kind == ARROW_FIRE);

    assert(net_send_state(host, nc, cn, nd, dn, ns, sn));
    assert(wait_kind(client, NET_STATE, &ev));
    assert(ev.critter_count == 1 && ev.drop_count == 1 && ev.shot_count == 1);
    assert(fabsf(ev.critters[0].health - 7) < .05f && ev.critters[0].flags & NET_CRIT_TAMED);
    RemoteBlend rb;
    remote_blend_init(&rb);
    remote_apply(&client_cs, &client_drops, &client_shots, &rb, ev.critters, ev.critter_count, ev.drops,
                 ev.drop_count, ev.shots, ev.shot_count, 3, -5, 7);
    assert(client_cs.items[slot].active && client_cs.items[slot].kind == CRE_SHEEP);
    assert(client_cs.items[slot].tamed && fabsf(client_cs.items[slot].health - 7) < .05f);
    assert(client_cs.items[slot].pos.x == 8 && client_cs.items[slot].pos.y == 240);
    assert(client_drops.items[drop_slot].active && client_drops.items[drop_slot].id == BLOCK_PLANKS);
    assert(client_shots.items[ev.shots[0].slot].active && client_shots.items[ev.shots[0].slot].kind == ARROW_FIRE);

    /* The sheep walks on the host; the client's copy chases it but never
     * overtakes the snapshot target. */
    int eslot = ecs_slot(sheep->entity);
    host_ecs.transform[eslot].pos.x += 4;
    sheep->pos = host_ecs.transform[eslot].pos;
    sheep->speed = 2;
    remote_snapshot(&host_cs, &host_drops, &host_shots, 3, -5, 7, nc, &cn, nd, &dn, ns, &sn);
    assert(net_send_state(host, nc, cn, nd, dn, ns, sn) && wait_kind(client, NET_STATE, &ev));
    remote_apply(&client_cs, &client_drops, &client_shots, &rb, ev.critters, ev.critter_count, ev.drops,
                 ev.drop_count, ev.shots, ev.shot_count, 3, -5, 7);
    for (int i = 0; i < 60; i++) remote_blend(&client_cs, &client_drops, &client_shots, &rb, 1 / 60.f);
    float x = client_cs.items[slot].pos.x;
    assert(x > 8 && x < 12); /* moved towards 12, not past it */

    /* A vanished host slot is released on the client. */
    sheep->active = false;
    ecs_destroy(&host_ecs, sheep->entity);
    sheep->entity = ECS_NONE;
    remote_snapshot(&host_cs, &host_drops, &host_shots, 3, -5, 7, nc, &cn, nd, &dn, ns, &sn);
    assert(cn == 0 && net_send_state(host, nc, cn, nd, dn, ns, sn) && wait_kind(client, NET_STATE, &ev));
    remote_apply(&client_cs, &client_drops, &client_shots, &rb, ev.critters, ev.critter_count, ev.drops,
                 ev.drop_count, ev.shots, ev.shot_count, 3, -5, 7);
    assert(!client_cs.items[slot].active && client_cs.items[slot].entity == ECS_NONE);

    /* The strike command round trips: fields survive, and an ack reports the
     * death the host decided. */
    Critter *wolf = critters_place(&host_cs, CRE_WOLF, (Vector3){ 8, 240, 8 });
    assert(wolf);
    int wslot = (int)(wolf - host_cs.items);
    assert(net_send_strike(client, wslot, 5, true, 4, .3f, AIL_FIRE));
    assert(wait_kind(host, NET_STRIKE, &ev));
    assert(ev.from == cid && ev.slot == wslot && fabsf(ev.damage - 5) < .01f && ev.critical &&
           fabsf(ev.knockback - 4) < .01f && fabsf(ev.stun - .3f) < .01f && ev.ailment == AIL_FIRE);
    bool died = critter_hurt(wolf, ev.damage, ev.critical, ev.knockback, ev.stun, ev.ailment, (Vector3){ 8, 240, 10 });
    assert(!died && wolf->health > 0);
    assert(net_send_ack(host, cid, wslot, ev.damage, ev.critical, died));
    assert(wait_kind(client, NET_ACK, &ev) && !ev.died && ev.slot == wslot);
    assert(critter_hurt(wolf, 500, false, 0, 0, AIL_NONE, wolf->pos));
    assert(net_send_ack(host, cid, wslot, 500, false, true) && wait_kind(client, NET_ACK, &ev) && ev.died);

    /* Pickup request, grant, fire, feed, inventory sync and notice. */
    assert(net_send_pickup(client, drop_slot) && wait_kind(host, NET_PICKUP, &ev) && ev.slot == drop_slot);
    NetItem granted = { host_drops.items[drop_slot].id, host_drops.items[drop_slot].count,
                        host_drops.items[drop_slot].wear, host_drops.items[drop_slot].mods,
                        host_drops.items[drop_slot].tag };
    drops_remove(&host_drops, &host_drops.items[drop_slot]);
    assert(net_send_grant(host, cid, &granted) && wait_kind(client, NET_GRANT, &ev));
    assert(ev.items[0].id == BLOCK_PLANKS && ev.items[0].count == 3 && ev.items[0].mods == 2 && ev.items[0].tag == 3);

    assert(net_send_fire(client, (Vector3){ 1, 2, 3 }, (Vector3){ 0, 0, 1 }, ARROW_FROST, 26, 4));
    assert(wait_kind(host, NET_FIRE, &ev));
    assert(ev.pos.x == 1 && ev.pos.y == 2 && ev.pos.z == 3 && ev.dir.z == 1 && ev.id == ARROW_FROST);
    assert(fabsf(ev.yaw - 26) < .01f && fabsf(ev.damage - 4) < .01f); /* yaw carries the speed */

    assert(net_send_feed(client, wslot, ITEM_MEAT) && wait_kind(host, NET_FEED, &ev));
    assert(ev.slot == wslot && ev.items[0].id == ITEM_MEAT);

    NetItem items[NET_INV_SLOTS] = { 0 };
    items[0] = (NetItem){ BLOCK_TORCH, 4, 0, 0, 0 };
    items[9] = (NetItem){ BLOCK_PLANKS, 16, 0, 0, 0 };
    assert(net_send_inventory_up(client, items, NET_INV_SLOTS) && wait_kind(host, NET_INV, &ev));
    assert(ev.item_count == NET_INV_SLOTS && ev.items[0].id == BLOCK_TORCH && ev.items[9].count == 16);
    assert(net_send_inventory(host, cid, items, NET_INV_SLOTS) && wait_kind(client, NET_INV, &ev));
    assert(ev.items[9].id == BLOCK_PLANKS);

    assert(net_send_notice(host, "Raiders are coming") && wait_kind(client, NET_NOTICE, &ev));
    assert(!strcmp(ev.text, "Raiders are coming"));

    /* The host's clock and weather reach every client; a teleport moves one. */
    assert(net_send_world(host, .75f, 6));
    assert(wait_kind(client, NET_WORLD, &ev) && fabsf(ev.time01 - .75f) < .001f && ev.weather == 6);
    assert(net_send_teleport(host, cid, (Vector3){ 11, 240, 12 }));
    assert(wait_kind(client, NET_TELEPORT, &ev) && ev.pos.x == 11 && ev.pos.y == 240 && ev.pos.z == 12);

    /* A client drops an item at its feet; the host spawns it in the world. */
    assert(net_send_drop_cmd(client, &(NetItem){ BLOCK_TORCH, 2, 0, 1, 2 }, (Vector3){ 4, 240, 6 }));
    assert(wait_kind(host, NET_DROP_CMD, &ev) && ev.items[0].id == BLOCK_TORCH && ev.items[0].count == 2);
    assert(ev.items[0].mods == 1 && ev.items[0].tag == 2 && ev.pos.x == 4 && ev.pos.z == 6);

    net_close(client);
    net_close(host);
    puts("Remote replication tests passed");
    return 0;
}
