/* SPDX-License-Identifier: MIT */
#include "mc.h"
Slot inv[INV_N];
int hotlink[HOT_N];
int hotsel;
int g_mining, g_breakx, g_breaky, g_breakz, g_breakface;
fx g_breakprog;
int g_hitx, g_hity, g_hitz, g_hitface, g_has_hit;
fx g_hitbounds[6];
static int breakticks;
/* Use elapsed time, not simulation ticks: a slow frame can catch up several
 * ticks while the same key press is held. It must not remove a row of blocks. */
enum { MINE_REPEAT_MS = 300 };
static uint32_t last_break_ms;
static int mine_cooldown;
static char msgs[4][40];
static int msgage[4];

void msg(const char* s) {
    for (int i = 3; i > 0; i--) {
        strcpy(msgs[i], msgs[i - 1]);
        msgage[i] = msgage[i - 1];
    }
    strncpy(msgs[0], s, 39);
    msgage[0] = 200;
}
void hud_msgs(void) {
    for (int i = 0; i < 4; i++)
        if (msgage[i] > 0) {
            msgage[i]--;
            int a = msgage[i] > 40 ? 255 : msgage[i] * 6;
            if (a > 64)
                text(2, UI_H - 58 - i * 9, msgs[i], 0xFFFF);
        }
}

/* InventoryScreen.CREATIVE from MCPE 0.6.1: each pair is an item id and
 * metadata value. Keep the source order because it is the catalog order shown
 * to the player, not a generated range (many entries are metadata variants). */
static const uint16_t creative_catalog[][2] = {
        {COBBLE, 0}, {STONEBRICK, 0}, {STONEBRICK, 1}, {STONEBRICK, 2}, {MOSSY, 0},
        {PLANK, 0}, {BRICK, 0}, {STONE, 0}, {DIRT, 0}, {GRASS, 0}, {CLAY, 0},
        {SANDSTONE, 0}, {SANDSTONE, 1}, {SANDSTONE, 2}, {SAND, 0}, {GRAVEL, 0},
        {LOG, 0}, {LOG, 1}, {LOG, 2}, {NETHERBRICK, 0}, {NETHERRACK, 0},
        {STONESTAIR, 0}, {WOODSTAIR, 0}, {BRICKSTAIR, 0}, {SANDSTAIR, 0},
        {STONEBRICKSTAIR, 0}, {NETHERSTAIR, 0}, {QUARTZSTAIR, 0},
        {SLAB, 0}, {SLAB, 3}, {SLAB, 2}, {SLAB, 4}, {SLAB, 1}, {SLAB, 5},
        {QUARTZ, 0}, {QUARTZ, 2}, {QUARTZ, 1},
        {COALORE, 0}, {IRONORE, 0}, {GOLDORE, 0}, {DIAMONDORE, 0}, {LAPISORE, 0},
        {REDSTONEORE, 0}, {GOLDBLK, 0}, {IRONBLK, 0}, {DIAMONDBLK, 0},
        {LAPISBLK, 0}, {OBSIDIAN, 0}, {SNOW, 0}, {GLASS, 0}, {GLOWSTONE, 0},
        {NETHERREACTOR, 0},
        {WOOL, 0}, {WOOL, 7}, {WOOL, 6}, {WOOL, 5}, {WOOL, 4}, {WOOL, 3}, {WOOL, 2},
        {WOOL, 1}, {WOOL, 15}, {WOOL, 14}, {WOOL, 13}, {WOOL, 12}, {WOOL, 11},
        {WOOL, 10}, {WOOL, 9}, {WOOL, 8},
        {LADDER, 0}, {TORCH, 0}, {GLASSPANE, 0}, {324, 0}, {TRAPDOOR, 0},
        {FENCE, 0}, {FENCEGATE, 0}, {355, 0}, {BOOKSHELF, 0}, {321, 0},
        {WORKBENCH, 0}, {STONECUTTER, 0}, {CHEST, 0}, {FURNACE, 0}, {TNT, 0},
        {FLOWER, 0}, {ROSE, 0}, {BROWNMUSH, 0}, {REDMUSH, 0}, {CACTUS, 0},
        {MELON, 0}, {338, 0}, {SAPLING, 0}, {SAPLING, 1}, {SAPLING, 2},
        {LEAVES, 0}, {LEAVES, 1}, {LEAVES, 2},
        {295, 0}, {362, 0}, {351, 15}, {292, 0}, {267, 0}, {261, 0}, {323, 0},
};

int creative_item_count(void) {
    return (int)(sizeof(creative_catalog) / sizeof(creative_catalog[0]));
}
int creative_item_at(int index, int* id, int* aux) {
    if (index < 0 || index >= creative_item_count())
        return 0;
    if (id)
        *id = creative_catalog[index][0];
    if (aux)
        *aux = creative_catalog[index][1];
    return 1;
}
void inv_select_creative(int id, int aux) {
    if (!g_creative || id <= 0 || id >= ITEM_N)
        return;
    Slot hot[HOT_N - 1];
    int at = HOT_N - 1;
    for (int i = 0; i < HOT_N - 1; i++) {
        if (hotlink[i] < 0 || hotlink[i] >= INV_N)
            hotlink[i] = i;
        hot[i] = inv[hotlink[i]];
        if (hot[i].id == id && hot[i].aux == aux)
            at = i;
    }
    if (at == 0) {
        hotsel = 0;
        return;
    }
    if (at == HOT_N - 1)
        at = HOT_N - 2;
    for (int i = at; i > 0; i--)
        hot[i] = hot[i - 1];
    hot[0] = (Slot){id, 1, aux};
    for (int i = 0; i < HOT_N - 1; i++)
        inv[hotlink[i]] = hot[i];
    hotsel = 0;
}
void inv_init(int creative) {
    memset(inv, 0, sizeof(inv));
    for (int i = 0; i < HOT_N; i++)
        hotlink[i] = -1;
    hotsel = 0;
    if (creative) { /* default creative hotbar from 0.6.1, limited to the 6 visible S40 slots */
        static const int def[] = {STONE, COBBLE, BRICK, TORCH, DIRT, PLANK};
        for (int i = 0; i < HOT_N - 1; i++) {
            inv[i].id = def[i];
            inv[i].count = 1;
            hotlink[i] = i;
        }
    }
}
int sel_id(void) {
    if (g_creative)
        return hotlink[hotsel] >= 0 ? inv[hotlink[hotsel]].id : 0;
    return hotlink[hotsel] >= 0 ? inv[hotlink[hotsel]].id : 0;
}
int sel_aux(void) { return hotlink[hotsel] >= 0 ? inv[hotlink[hotsel]].aux : 0; }
int sel_count(void) { return hotlink[hotsel] >= 0 ? inv[hotlink[hotsel]].count : 0; }
int inv_add(int id, int n, int aux) {
    if (g_creative)
        return 0;
    int max = I_stack[id] ? I_stack[id] : 64;
    for (int i = 0; i < INV_N && n > 0; i++)
        if (inv[i].id == id && inv[i].aux == aux && inv[i].count < max) {
            int k = MIN(n, max - inv[i].count);
            inv[i].count += k;
            n -= k;
        }
    for (int i = 0; i < INV_N && n > 0; i++)
        if (inv[i].id == 0) {
            int k = MIN(n, max);
            inv[i].id = id;
            inv[i].aux = aux;
            inv[i].count = k;
            n -= k;
            for (int h = 0; h < HOT_N - 1; h++)
                if (hotlink[h] < 0) {
                    hotlink[h] = i;
                    break;
                }
        }
    return n;
}
void inv_use_sel(void) {
    if (g_creative)
        return;
    int s = hotlink[hotsel];
    if (s < 0)
        return;
    if (--inv[s].count <= 0) {
        inv[s].id = 0;
        inv[s].count = 0;
        inv[s].aux = 0;
    }
}
void inv_damage_sel(int n) {
    if (g_creative)
        return;
    int s = hotlink[hotsel];
    if (s < 0)
        return;
    if (inv[s].id < 256 || !I_maxdmg[inv[s].id])
        return;
    inv[s].aux += n;
    if (inv[s].aux > I_maxdmg[inv[s].id]) {
        inv[s].id = 0;
        inv[s].count = 0;
        inv[s].aux = 0;
    }
}

/* raycast DDA */
int raycast(fx reach) {
    fx ox = P->x, oy = P->y + FX(1.62), oz = P->z;
    fx cp = fcos(P->pitch), dx = fmul(fsin(P->yaw), cp), dy = -fsin(P->pitch),
       dz = fmul(fcos(P->yaw), cp);
    fx ex = ox + fmul(dx, reach), ey = oy + fmul(dy, reach), ez = oz + fmul(dz, reach);
    int x = FXINT(ox), y = FXINT(oy), z = FXINT(oz);
    int tx = FXINT(ex), ty = FXINT(ey), tz = FXINT(ez);
    for (int iter = 0; iter < 200; iter++) {
        if (x == tx && y == ty && z == tz)
            break;
        fx xc = 999, yc = 999, zc = 999;
        if (tx > x)
            xc = FXI(x + 1);
        if (tx < x)
            xc = FXI(x);
        if (ty > y)
            yc = FXI(y + 1);
        if (ty < y)
            yc = FXI(y);
        if (tz > z)
            zc = FXI(z + 1);
        if (tz < z)
            zc = FXI(z);
        fx xd = ex - ox, yd = ey - oy, zd = ez - oz;
        fx xdd = xc != 999 ? fdiv(xc - ox, xd) : FX(999);
        fx ydd = yc != 999 ? fdiv(yc - oy, yd) : FX(999);
        fx zdd = zc != 999 ? fdiv(zc - oz, zd) : FX(999);
        int face;
        if (xdd < ydd && xdd < zdd) {
            face = tx > x ? 4 : 5;
            ox = xc;
            oy += fmul(yd, xdd);
            oz += fmul(zd, xdd);
        } else if (ydd < zdd) {
            face = ty > y ? 0 : 1;
            ox += fmul(xd, ydd);
            oy = yc;
            oz += fmul(zd, ydd);
        } else {
            face = tz > z ? 2 : 3;
            ox += fmul(xd, zdd);
            oy += fmul(yd, zdd);
            oz = zc;
        }
        x = FXINT(ox);
        if (face == 5)
            x--;
        y = FXINT(oy);
        if (face == 1)
            y--;
        z = FXINT(oz);
        if (face == 3)
            z--;
        int id = wget(x, y, z);
        if (id <= 0)
            continue;
        if (id == WATER || id == STILLWATER || id == LAVA || id == STILLLAVA)
            continue;
        /* test shape boxes */
        fx bb[18];
        int nb = tile_boxes(id, wdata(x, y, z), x, y, z, bb);
        if (!nb) {
            bb[0] = FXI(x);
            bb[1] = FXI(y);
            bb[2] = FXI(z);
            bb[3] = bb[0] + FX(1);
            bb[4] = bb[1] + FX(1);
            bb[5] = bb[2] + FX(1);
            nb = 1;
        }
        fx closest = FX(1) + 1;
        int best_box = -1, best_face = face;
        for (int b = 0; b < nb; b++) {
            fx* p = bb + b * 6;
            /* slab ray test from current ox..ex */
            fx tmin = FX(-1000), tmax = FX(1000);
            int hit = 1, entry_face = face;
            fx o[3] = {ox, oy, oz}, d[3] = {ex - ox, ey - oy, ez - oz}, lo[3] = {p[0], p[1], p[2]},
               hi[3] = {p[3], p[4], p[5]};
            for (int a = 0; a < 3; a++) {
                if (d[a] > -FX(0.0001) && d[a] < FX(0.0001)) {
                    if (o[a] < lo[a] || o[a] > hi[a]) {
                        hit = 0;
                        break;
                    }
                    continue;
                }
                fx t1 = fdiv(lo[a] - o[a], d[a]), t2 = fdiv(hi[a] - o[a], d[a]);
                if (t1 > t2) {
                    fx t = t1;
                    t1 = t2;
                    t2 = t;
                }
                if (t1 > tmin) {
                    tmin = t1;
                    static const int low_face[] = {4, 0, 2};
                    entry_face = low_face[a] + (d[a] < 0);
                }
                if (t2 < tmax)
                    tmax = t2;
                if (tmin > tmax) {
                    hit = 0;
                    break;
                }
            }
            if (hit && tmax >= 0 && MAX(tmin, 0) < closest) {
                closest = MAX(tmin, 0);
                best_box = b;
                best_face = tmin > 0 ? entry_face : face;
            }
        }
        if (best_box >= 0) {
            g_hitx = x;
            g_hity = y;
            g_hitz = z;
            g_hitface = best_face;
            memcpy(g_hitbounds, bb + best_box * 6, sizeof(g_hitbounds));
            g_has_hit = 1;
            return 1;
        }
    }
    g_has_hit = 0;
    return 0;
}
static int canplace(int id, int x, int y, int z) {
    int t = wget(x, y, z);
    if (!(t == 0 || t == WATER || t == STILLWATER || t == LAVA || t == STILLLAVA || T_replace[t]))
        return 0;
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return 0;
    /* entity obstruction for solid */
    if (T_solid[id]) {
        fx bx = FXI(x), by = FXI(y), bz = FXI(z);
        for (int i = 0; i < MAXE; i++) {
            Ent* e = &L.ents[i];
            if (!e->type || (i != 0 && e->type == E_ITEM))
                continue;
            fx hw = e->bw / 2;
            if (e->x + hw > bx && e->x - hw < bx + FX(1) && e->y + e->bh > by &&
                e->y < by + FX(1) && e->z + hw > bz && e->z - hw < bz + FX(1))
                return 0;
        }
    }
    if (id == TORCH) {
        int b = wget(x, y - 1, z);
        return tile_solidblock(b) || tile_solidblock(wget(x - 1, y, z)) ||
               tile_solidblock(wget(x + 1, y, z)) || tile_solidblock(wget(x, y, z - 1)) ||
               tile_solidblock(wget(x, y, z + 1));
    }
    if (id == SAPLING || id == FLOWER || id == ROSE || id == CROPS || id == MELONSTEM) {
        int b = wget(x, y - 1, z);
        return id == CROPS || id == MELONSTEM ? b == FARMLAND
                                              : (b == GRASS || b == DIRT || b == FARMLAND);
    }
    if (id == REEDS) {
        int b = wget(x, y - 1, z);
        return b == REEDS || b == GRASS || b == DIRT || b == SAND;
    }
    if (id == CACTUS) {
        int b = wget(x, y - 1, z);
        return b == CACTUS || b == SAND;
    }
    if (id == SNOWLAYER)
        return T_opaque[wget(x, y - 1, z)];
    return 1;
}
static void place_block(int id, int aux, int x, int y, int z, int face) {
    int data = aux;
    if (id == SLAB) {
        data = (aux & 7) | ((face == 0 || (face != 1 && 0)) ? 8 : 0);
    }
    if (T_shape[id] == SH_STAIR) {
        int dir = (FXINT(P->yaw) * 4 / 360 + (P->yaw < 0 ? -1 : 1)) & 3;
        static const int m[4] = {2, 1, 3, 0};
        data = m[dir] | ((face == 0) ? 4 : 0);
    }
    if (id == TORCH) {
        data = 0;
        if (face == 1 && tile_solidblock(wget(x, y - 1, z)))
            data = 0;
        else if (tile_solidblock(wget(x - 1, y, z)))
            data = 1;
        else if (tile_solidblock(wget(x + 1, y, z)))
            data = 2;
        else if (tile_solidblock(wget(x, y, z - 1)))
            data = 3;
        else if (tile_solidblock(wget(x, y, z + 1)))
            data = 4;
    }
    if (id == FURNACE || id == CHEST) {
        int dir = (FXINT(P->yaw + FX(180)) * 4 / 360) & 3;
        static const int m[4] = {2, 5, 3, 4};
        data = m[dir];
    }
    if (id == LOG || id == LEAVES || id == WOOL || id == SANDSTONE || id == STONEBRICK ||
        id == QUARTZ)
        data = aux;
    if (id == WOODDOOR || id == IRONDOOR) {
        if (face != 1 || !tile_solidblock(wget(x, y - 1, z)))
            return;
        int dir = (FXINT(P->yaw + FX(180)) * 4 / 360) & 3;
        wset(x, y, z, id, dir);
        wset(x, y + 1, z, id, 8);
        inv_use_sel();
        return;
    }
    if (id == LADDER) {
        if (face == 2)
            data = 2;
        else if (face == 3)
            data = 3;
        else if (face == 4)
            data = 4;
        else if (face == 5)
            data = 5;
        else
            return;
    }
    if (!canplace(id, x, y, z))
        return;
    /* slab merge */
    if (id == SLAB && wget(x, y, z) == SLAB) {
        int td = wdata(x, y, z);
        if ((td & 7) == (aux & 7)) {
            wset(x, y, z, DSLAB, aux & 7);
            inv_use_sel();
            return;
        }
    }
    wset(x, y, z, id, data);
    snd_play(tile_stepsnd(id), 60);
    inv_use_sel();
}
void game_press_use(void) {
    if (g_health <= 0)
        return;
    raycast(FX(5));
    /* interact mob first */
    /* open block UIs */
    if (g_has_hit) {
        int id = wget(g_hitx, g_hity, g_hitz);
        if (id == WORKBENCH || id == STONECUTTER) {
            ui_open(SCR_CRAFT);
            return;
        }
        if (id == CHEST || id == FURNACE || id == FURNACELIT) {
            for (int i = 0; i < MAXTE; i++)
                if (L.tes[i].type && L.tes[i].x == g_hitx && L.tes[i].y == g_hity &&
                    L.tes[i].z == g_hitz) {
                    extern TE* g_open_te;
                    g_open_te = &L.tes[i];
                    ui_open(id == CHEST ? SCR_CHEST : SCR_FURNACE);
                    return;
                }
        }
        if (id == WOODDOOR) {
            int d = wdata(g_hitx, g_hity, g_hitz);
            int lower = d ^ 4;
            if (d & 8)
                wset(g_hitx, g_hity - 1, g_hitz, id, wdata(g_hitx, g_hity - 1, g_hitz) ^ 4);
            else
                wset(g_hitx, g_hity, g_hitz, id, lower);
            snd_play(RNDI(2) ? "door_open" : "door_close", 70);
            return;
        }
        if (id == TRAPDOOR) {
            wset(g_hitx, g_hity, g_hitz, id, wdata(g_hitx, g_hity, g_hitz) ^ 4);
            snd_play("door_open", 70);
            return;
        }
        if (id == FENCEGATE) {
            wset(g_hitx, g_hity, g_hitz, id, wdata(g_hitx, g_hity, g_hitz) ^ 4);
            snd_play("door_open", 70);
            return;
        }
        if (id == TNT && sel_id() == 259) {
            ent_spawn(E_TNT, FXI(g_hitx) + FX(0.5), FXI(g_hity), FXI(g_hitz) + FX(0.5));
            wset(g_hitx, g_hity, g_hitz, 0, 0);
            snd_play("fuse", 80);
            inv_damage_sel(1);
            return;
        }
    }
    int item = sel_id();
    /* food */
    if (item >= 256 && I_food[item] && g_health < 20) {
        g_health = MIN(20, g_health + I_food[item]);
        snd_play("eat", 60);
        inv_use_sel();
        return;
    }
    /* place */
    if (item > 0 && g_has_hit) {
        int x = g_hitx, y = g_hity, z = g_hitz, f = g_hitface;
        int target = wget(x, y, z);
        if (target == SNOWLAYER)
            f = 0;
        else {
            x += (f == 4 ? -1 : f == 5 ? 1 : 0);
            y += (f == 0 ? -1 : f == 1 ? 1 : 0);
            z += (f == 2 ? -1 : f == 3 ? 1 : 0);
        }
        int place = item < 256 ? item : I_place[item];
        if (place > 0) {
            place_block(place, sel_aux(), x, y, z, f);
            return;
        }
        if (item == 295 || item == 362) {
            if (target == FARMLAND && wget(x, y + 1, z) == 0) {
                wset(x, y + 1, z, item == 295 ? CROPS : MELONSTEM, 0);
                inv_use_sel();
            }
            return;
        }
    }
}
void game_press_mine(void) {
    if (g_health <= 0)
        return;
    g_mining = 1;
    mine_cooldown = 0;
    breakticks = 0;
    g_breakprog = 0;
    raycast(FX(5));
    if (g_has_hit) {
        g_breakx = g_hitx;
        g_breaky = g_hity;
        g_breakz = g_hitz;
        g_breakface = g_hitface;
    }
    /* attack mob in front */
    fx cp = fcos(P->pitch), dx = fmul(fsin(P->yaw), cp), dy = -fsin(P->pitch),
       dz = fmul(fcos(P->yaw), cp);
    Ent* best = 0;
    fx bd = FX(4);
    for (int i = 1; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (!e->type || e->type == E_ITEM || e->type == E_ARROW)
            continue;
        fx ex = e->x - P->x, ey = e->y + e->bh / 2 - (P->y + FX(1.62)), ez = e->z - P->z;
        fx t = fmul(ex, dx) + fmul(ey, dy) + fmul(ez, dz);
        if (t < 0 || t > bd)
            continue;
        fx px = ex - fmul(dx, t), py = ey - fmul(dy, t), pz = ez - fmul(dz, t);
        if (fsq(px) + fsq(py) + fsq(pz) < fsq(FX(0.8))) {
            best = e;
            bd = t;
        }
    }
    if (best) {
        ent_hurt(best, item_attack(sel_id()), P);
        if (sel_id() >= 256 && I_tool[sel_id()])
            inv_damage_sel(I_tool[sel_id()] == 4 ? 1 : 2);
        extern void ren_swing(void);
        ren_swing();
        g_mining = 0;
    }
    /* Deliver the first creative hit even if press and release arrive in the
     * same event batch, before the next simulation tick. */
    if (g_mining && g_creative)
        game_tick_mine();
}
void game_release_mine(void) {
    g_mining = 0;
    g_breakprog = 0;
}
void game_tick_mine(void) {
    if (!g_mining || g_health <= 0)
        return;
    if (mine_cooldown && (uint32_t)(s40_uptime_ms() - last_break_ms) < MINE_REPEAT_MS)
        return;
    mine_cooldown = 0;
    raycast(FX(5));
    if (!g_has_hit) {
        g_breakprog = 0;
        return;
    }
    if (g_hitx != g_breakx || g_hity != g_breaky || g_hitz != g_breakz) {
        g_breakx = g_hitx;
        g_breaky = g_hity;
        g_breakz = g_hitz;
        g_breakface = g_hitface;
        g_breakprog = 0;
        breakticks = 0;
    }
    int id = wget(g_breakx, g_breaky, g_breakz);
    if (!id)
        return;
    extern void ren_swing(void);
    if ((breakticks & 3) == 0)
        ren_swing();
    if (g_creative) {
        spawn_break_particles(g_breakx, g_breaky, g_breakz, id,
                              wdata(g_breakx, g_breaky, g_breakz));
        snd_play(tile_stepsnd(id), 60);
        wset(g_breakx, g_breaky, g_breakz, 0, 0);
        g_breakprog = 0;
        last_break_ms = s40_uptime_ms();
        mine_cooldown = 1;
        return;
    }
    int item = sel_id();
    fx hard = T_hard[id];
    if (hard < 0)
        return;
    fx prog;
    if (hard == 0)
        prog = FX(1);
    else if (item_canharvest(item, id))
        prog = fdiv(item_speed(item, id), hard) / 30;
    else
        prog = fdiv(FX(1), hard) / 100;
    g_breakprog += prog;
    if ((++breakticks & 3) == 1)
        snd_play(tile_stepsnd(id), 25);
    if (g_breakprog >= FX(1)) {
        int could = item_canharvest(item, id);
        int data = wdata(g_breakx, g_breaky, g_breakz);
        spawn_break_particles(g_breakx, g_breaky, g_breakz, id, data);
        snd_play(tile_stepsnd(id), 60);
        wset(g_breakx, g_breaky, g_breakz, 0, 0);
        if (item >= 256 && I_tool[item])
            inv_damage_sel(I_tool[item] == 4 ? 2 : 1);
        if (could) {
            int n = tile_dropcount(id, data);
            for (int i = 0; i < n; i++) {
                int d = tile_drop(id, data);
                if (d <= 0)
                    continue;
                Ent* e = ent_spawn(E_ITEM, FXI(g_breakx) + FX(0.5), FXI(g_breaky) + FX(0.5),
                                   FXI(g_breakz) + FX(0.5));
                if (e) {
                    e->item = d;
                    e->count = 1;
                    e->aux = tile_dropaux(id, data);
                }
            }
            if (id == CROPS && data == 7) {
                Ent* e = ent_spawn(E_ITEM, FXI(g_breakx) + FX(0.5), FXI(g_breaky) + FX(0.5),
                                   FXI(g_breakz) + FX(0.5));
                if (e) {
                    e->item = 295;
                    e->count = 1 + RNDI(3);
                }
            }
        }
        g_breakprog = 0;
        last_break_ms = s40_uptime_ms();
        mine_cooldown = 1;
    }
}
void game_tick(void) {
    if (!g_mining)
        raycast(FX(5));
    game_tick_mine();
    /* crack particles */
    if (g_mining && g_breakprog > 0 && (L.time & 1) == 0) {
        int id = wget(g_breakx, g_breaky, g_breakz);
        if (id)
            spawn_break_particles(g_breakx, g_breaky, g_breakz, id,
                                  wdata(g_breakx, g_breaky, g_breakz));
    }
}
/* ---- crafting ---- */
#define R(out, cnt, aux, st, n, ...) {out, cnt, aux, st, __VA_ARGS__, n}
const Recipe RECIPES[] = {
        R(PLANK, 4, 0, 0, 1, {{LOG, -1, 1}}),
        R(280, 4, 0, 0, 1, {{PLANK, -1, 2}}),
        R(WORKBENCH, 1, 0, 0, 1, {{PLANK, -1, 4}}),
        R(FURNACE, 1, 0, 1, 1, {{COBBLE, -1, 8}}),
        R(CHEST, 1, 0, 1, 1, {{PLANK, -1, 8}}),
        R(TORCH, 4, 0, 0, 2, {{263, -1, 1}, {280, -1, 1}}),
        R(SLAB, 6, 3, 0, 1, {{COBBLE, -1, 3}}),
        R(SLAB, 6, 0, 0, 1, {{STONE, -1, 3}}),
        R(SLAB, 6, 2, 0, 1, {{PLANK, -1, 3}}),
        R(SLAB, 6, 1, 0, 1, {{SANDSTONE, -1, 3}}),
        R(SLAB, 6, 4, 0, 1, {{BRICK, -1, 3}}),
        R(SLAB, 6, 5, 0, 1, {{STONEBRICK, -1, 3}}),
        R(WOODSTAIR, 4, 0, 1, 1, {{PLANK, -1, 6}}),
        R(STONESTAIR, 4, 0, 1, 1, {{COBBLE, -1, 6}}),
        R(BRICKSTAIR, 4, 0, 1, 1, {{BRICK, -1, 6}}),
        R(FENCE, 2, 0, 0, 1, {{280, -1, 6}}),
        R(FENCEGATE, 1, 0, 0, 2, {{280, -1, 4}, {PLANK, -1, 2}}),
        R(LADDER, 2, 0, 1, 1, {{280, -1, 7}}),
        R(WOODDOOR, 1, 0, 1, 1, {{PLANK, -1, 6}}),
        R(IRONDOOR, 1, 0, 1, 1, {{265, -1, 6}}),
        R(TRAPDOOR, 2, 0, 1, 1, {{PLANK, -1, 6}}),
        R(GLASSPANE, 16, 0, 1, 1, {{GLASS, -1, 6}}),
        R(BOOKSHELF, 1, 0, 1, 2, {{PLANK, -1, 6}, {340, -1, 3}}),
        R(SANDSTONE, 1, 0, 0, 1, {{SAND, -1, 4}}),
        R(STONEBRICK, 4, 0, 0, 1, {{STONE, -1, 4}}),
        R(BRICK, 1, 0, 0, 1, {{336, -1, 4}}),
        R(CLAY, 1, 0, 0, 1, {{337, -1, 4}}),
        R(SNOW, 1, 0, 0, 1, {{332, -1, 4}}),
        R(GLOWSTONE, 1, 0, 0, 1, {{348, -1, 4}}),
        R(WOOL, 1, 0, 0, 1, {{287, -1, 4}}),
        R(TNT, 1, 0, 1, 2, {{289, -1, 5}, {SAND, -1, 4}}),
        R(GOLDBLK, 1, 0, 1, 1, {{266, -1, 9}}),
        R(IRONBLK, 1, 0, 1, 1, {{265, -1, 9}}),
        R(DIAMONDBLK, 1, 0, 1, 1, {{264, -1, 9}}),
        R(LAPISBLK, 1, 0, 1, 1, {{351, 4, 9}}),
        R(266, 9, 0, 0, 1, {{GOLDBLK, -1, 1}}),
        R(265, 9, 0, 0, 1, {{IRONBLK, -1, 1}}),
        R(264, 9, 0, 0, 1, {{DIAMONDBLK, -1, 1}}),
        R(297, 1, 0, 1, 1, {{296, -1, 3}}),
        R(281, 4, 0, 0, 1, {{PLANK, -1, 3}}),
        R(282, 1, 0, 0, 3, {{BROWNMUSH, -1, 1}, {REDMUSH, -1, 1}, {281, -1, 1}}),
        R(339, 3, 0, 0, 1, {{338, -1, 3}}),
        R(340, 1, 0, 0, 1, {{339, -1, 3}}),
        R(353, 1, 0, 0, 1, {{338, -1, 1}}),
        R(261, 1, 0, 1, 2, {{287, -1, 3}, {280, -1, 3}}),
        R(262, 4, 0, 1, 3, {{318, -1, 1}, {280, -1, 1}, {288, -1, 1}}),
        R(359, 1, 0, 0, 1, {{265, -1, 2}}),
        R(259, 1, 0, 0, 2, {{265, -1, 1}, {318, -1, 1}}),
        /* tools: wood stone iron diamond gold */
        R(270, 1, 0, 1, 2, {{PLANK, -1, 3}, {280, -1, 2}}),
        R(274, 1, 0, 1, 2, {{COBBLE, -1, 3}, {280, -1, 2}}),
        R(257, 1, 0, 1, 2, {{265, -1, 3}, {280, -1, 2}}),
        R(278, 1, 0, 1, 2, {{264, -1, 3}, {280, -1, 2}}),
        R(285, 1, 0, 1, 2, {{266, -1, 3}, {280, -1, 2}}),
        R(269, 1, 0, 1, 2, {{PLANK, -1, 1}, {280, -1, 2}}),
        R(273, 1, 0, 1, 2, {{COBBLE, -1, 1}, {280, -1, 2}}),
        R(256, 1, 0, 1, 2, {{265, -1, 1}, {280, -1, 2}}),
        R(277, 1, 0, 1, 2, {{264, -1, 1}, {280, -1, 2}}),
        R(284, 1, 0, 1, 2, {{266, -1, 1}, {280, -1, 2}}),
        R(271, 1, 0, 1, 2, {{PLANK, -1, 2}, {280, -1, 2}}),
        R(275, 1, 0, 1, 2, {{COBBLE, -1, 2}, {280, -1, 2}}),
        R(258, 1, 0, 1, 2, {{265, -1, 2}, {280, -1, 2}}),
        R(279, 1, 0, 1, 2, {{264, -1, 2}, {280, -1, 2}}),
        R(286, 1, 0, 1, 2, {{266, -1, 2}, {280, -1, 2}}),
        R(268, 1, 0, 0, 2, {{PLANK, -1, 2}, {280, -1, 1}}),
        R(272, 1, 0, 0, 2, {{COBBLE, -1, 2}, {280, -1, 1}}),
        R(267, 1, 0, 0, 2, {{265, -1, 2}, {280, -1, 1}}),
        R(276, 1, 0, 0, 2, {{264, -1, 2}, {280, -1, 1}}),
        R(283, 1, 0, 0, 2, {{266, -1, 2}, {280, -1, 1}}),
        R(290, 1, 0, 1, 2, {{PLANK, -1, 2}, {280, -1, 2}}),
        R(291, 1, 0, 1, 2, {{COBBLE, -1, 2}, {280, -1, 2}}),
        R(292, 1, 0, 1, 2, {{265, -1, 2}, {280, -1, 2}}),
        R(293, 1, 0, 1, 2, {{264, -1, 2}, {280, -1, 2}}),
        R(294, 1, 0, 1, 2, {{266, -1, 2}, {280, -1, 2}}),
        /* armor iron/diamond/gold/leather */
        R(306, 1, 0, 1, 1, {{265, -1, 5}}),
        R(307, 1, 0, 1, 1, {{265, -1, 8}}),
        R(308, 1, 0, 1, 1, {{265, -1, 7}}),
        R(309, 1, 0, 1, 1, {{265, -1, 4}}),
        R(310, 1, 0, 1, 1, {{264, -1, 5}}),
        R(311, 1, 0, 1, 1, {{264, -1, 8}}),
        R(312, 1, 0, 1, 1, {{264, -1, 7}}),
        R(313, 1, 0, 1, 1, {{264, -1, 4}}),
        R(298, 1, 0, 1, 1, {{334, -1, 5}}),
        R(299, 1, 0, 1, 1, {{334, -1, 8}}),
        R(300, 1, 0, 1, 1, {{334, -1, 7}}),
        R(301, 1, 0, 1, 1, {{334, -1, 4}}),
};
const int RECIPE_N = sizeof(RECIPES) / sizeof(RECIPES[0]);
static int countof(int id, int aux) {
    int n = 0;
    for (int i = 0; i < INV_N; i++)
        if (inv[i].id == id && (aux < 0 || inv[i].aux == aux))
            n += inv[i].count;
    return n;
}
int recipe_can(const Recipe* r) {
    if (g_creative)
        return 1;
    for (int k = 0; k < r->ning; k++)
        if (countof(r->ing[k][0], r->ing[k][1]) < r->ing[k][2])
            return 0;
    return 1;
}
void recipe_craft(const Recipe* r) {
    if (!recipe_can(r))
        return;
    if (!g_creative)
        for (int k = 0; k < r->ning; k++) {
            int need = r->ing[k][2];
            for (int i = 0; i < INV_N && need > 0; i++)
                if (inv[i].id == r->ing[k][0] && (r->ing[k][1] < 0 || inv[i].aux == r->ing[k][1])) {
                    int take = MIN(need, inv[i].count);
                    inv[i].count -= take;
                    need -= take;
                    if (inv[i].count <= 0) {
                        inv[i].id = 0;
                        inv[i].aux = 0;
                    }
                }
        }
    inv_add(r->out, r->cnt, r->aux);
    snd_play("pop", 60);
}
int smelt_result(int id, int aux) {
    (void)aux;
    switch (id) {
        case IRONORE:
            return 265;
        case GOLDORE:
            return 266;
        case DIAMONDORE:
            return 264;
        case SAND:
            return GLASS;
        case 319:
            return 320;
        case 363:
            return 364;
        case 365:
            return 366;
        case COBBLE:
            return STONE;
        case 337:
            return 336;
        case CACTUS:
            return 351 | (2 << 16);
        case LOG:
            return 263 | (1 << 16);
        case NETHERRACK:
            return 405;
    }
    return 0;
}
int fuel_time(int id) {
    if (id > 0 && id < 256 && T_mat[id] == M_WOOD)
        return 300;
    if (id == 280)
        return 100;
    if (id == 263)
        return 1600;
    return 0;
}
