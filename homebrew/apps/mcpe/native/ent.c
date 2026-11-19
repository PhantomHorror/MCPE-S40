/* SPDX-License-Identifier: MIT */
#include "mc.h"
fx g_yaw, g_pitch;
int g_creative, g_peaceful, g_thirdperson;
int g_health = 20, g_air = 300, g_armor[4], g_armordmg[4];
int g_flying, g_sneak, g_onfire;
fx g_fall;
static int invuln, hurtT, deathT;
static fx bob, next_step;
static uint32_t last_jump;

Ent* ent_spawn(int type, fx x, fx y, fx z) {
    for (int i = 1; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (e->type)
            continue;
        memset(e, 0, sizeof(*e));
        e->type = type;
        e->x = e->ox = x;
        e->y = e->oy = y;
        e->z = e->oz = z;
        e->bw = FX(0.6);
        e->bh = FX(1.8);
        e->hp = 10;
        if (type == E_ITEM) {
            e->bw = e->bh = FX(0.25);
            e->vx = (RND() - FX(0.5)) / 5;
            e->vy = FX(0.2);
            e->vz = (RND() - FX(0.5)) / 5;
            e->timer = 10;
        }
        if (type == E_PIG) {
            e->bw = FX(0.9);
            e->bh = FX(0.9);
            e->hp = 10;
        }
        if (type == E_COW || type == E_SHEEP) {
            e->bw = FX(0.9);
            e->bh = FX(1.3);
            e->hp = type == E_SHEEP ? 8 : 10;
        }
        if (type == E_CHICKEN) {
            e->bw = FX(0.3);
            e->bh = FX(0.7);
            e->hp = 4;
        }
        if (type == E_ZOMBIE || type == E_PIGZOMBIE) {
            e->hp = 12;
            e->bw = FX(0.6);
            e->bh = FX(1.8);
        }
        if (type == E_SKELETON)
            e->hp = 10;
        if (type == E_CREEPER)
            e->hp = 16;
        if (type == E_SPIDER) {
            e->bw = FX(1.4);
            e->bh = FX(0.9);
            e->hp = 8;
        }
        if (type == E_ARROW) {
            e->bw = e->bh = FX(0.5);
        }
        if (type == E_TNT) {
            e->bw = e->bh = FX(0.98);
            e->fuse = 80;
            e->vy = FX(0.2);
        }
        if (type == E_FALLING) {
            e->bw = e->bh = FX(0.98);
        }
        if (type == E_THROWN) {
            e->bw = e->bh = FX(0.25);
        }
        e->yaw = RND() * 360;
        e->oyaw = e->yaw;
        return e;
    }
    return 0;
}
/* collision */
int collect_boxes(fx x0, fx y0, fx z0, fx x1, fx y1, fx z1, fx* out, int max) {
    int n = 0;
    int ix0 = FXINT(x0), ix1 = FXINT(x1), iy0 = FXINT(y0) - 1, iy1 = FXINT(y1), iz0 = FXINT(z0),
        iz1 = FXINT(z1);
    for (int x = ix0; x <= ix1; x++)
        for (int z = iz0; z <= iz1; z++)
            for (int y = iy0; y <= iy1; y++) {
                if ((x & ~255) || (z & ~255)) {
                    if (y >= 0 && y < WH && n < max) {
                        fx* p = out + n * 6;
                        p[0] = FXI(x);
                        p[1] = FXI(y);
                        p[2] = FXI(z);
                        p[3] = p[0] + FX(1);
                        p[4] = p[1] + FX(1);
                        p[5] = p[2] + FX(1);
                        n++;
                    }
                    continue;
                }
                int id = wget(x, y, z);
                if (!id)
                    continue;
                fx bb[18];
                int nb = tile_boxes(id, wdata(x, y, z), x, y, z, bb);
                for (int b = 0; b < nb && n < max; b++) {
                    memcpy(out + n * 6, bb + b * 6, 6 * sizeof(fx));
                    n++;
                }
            }
    return n;
}
static fx clipY(fx* p, fx x0, fx y0, fx z0, fx x1, fx y1, fx z1, fx d) {
    if (x1 <= p[0] || x0 >= p[3] || z1 <= p[2] || z0 >= p[5])
        return d;
    if (d > 0 && y1 <= p[1]) {
        fx m = p[1] - y1;
        if (m < d)
            d = m;
    } else if (d < 0 && y0 >= p[4]) {
        fx m = p[4] - y0;
        if (m > d)
            d = m;
    }
    return d;
}
static fx clipX(fx* p, fx x0, fx y0, fx z0, fx x1, fx y1, fx z1, fx d) {
    if (y1 <= p[1] || y0 >= p[4] || z1 <= p[2] || z0 >= p[5])
        return d;
    if (d > 0 && x1 <= p[0]) {
        fx m = p[0] - x1;
        if (m < d)
            d = m;
    } else if (d < 0 && x0 >= p[3]) {
        fx m = p[3] - x0;
        if (m > d)
            d = m;
    }
    return d;
}
static fx clipZ(fx* p, fx x0, fx y0, fx z0, fx x1, fx y1, fx z1, fx d) {
    if (x1 <= p[0] || x0 >= p[3] || y1 <= p[1] || y0 >= p[4])
        return d;
    if (d > 0 && z1 <= p[2]) {
        fx m = p[2] - z1;
        if (m < d)
            d = m;
    } else if (d < 0 && z0 >= p[5]) {
        fx m = p[5] - z0;
        if (m > d)
            d = m;
    }
    return d;
}
static fx boxes[6 * 64];
static int nbox;
void ent_move(Ent* e, fx dx, fx dy, fx dz) {
    fx hw = e->bw / 2;
    fx x0 = e->x - hw, y0 = e->y, z0 = e->z - hw, x1 = e->x + hw, y1 = e->y + e->bh, z1 = e->z + hw;
    nbox = collect_boxes(MIN(x0, x0 + dx), MIN(y0, y0 + dy), MIN(z0, z0 + dz), MAX(x1, x1 + dx),
                         MAX(y1, y1 + dy), MAX(z1, z1 + dz), boxes, 64);
    fx odx = dx, ody = dy, odz = dz;
    for (int i = 0; i < nbox; i++)
        dy = clipY(boxes + i * 6, x0, y0, z0, x1, y1, z1, dy);
    y0 += dy;
    y1 += dy;
    for (int i = 0; i < nbox; i++)
        dx = clipX(boxes + i * 6, x0, y0, z0, x1, y1, z1, dx);
    x0 += dx;
    x1 += dx;
    for (int i = 0; i < nbox; i++)
        dz = clipZ(boxes + i * 6, x0, y0, z0, x1, y1, z1, dz);
    z0 += dz;
    z1 += dz;
    /* step up */
    if (e->onground && (odx != dx || odz != dz)) {
        fx sx0 = e->x - hw, sy0 = e->y, sz0 = e->z - hw, sx1 = e->x + hw, sy1 = e->y + e->bh,
           sz1 = e->z + hw;
        fx sdx = odx, sdy = FX(0.5), sdz = odz;
        int nb = collect_boxes(MIN(sx0, sx0 + sdx), sy0, MIN(sz0, sz0 + sdz), MAX(sx1, sx1 + sdx),
                               sy1 + sdy, MAX(sz1, sz1 + sdz), boxes, 64);
        for (int i = 0; i < nb; i++)
            sdy = clipY(boxes + i * 6, sx0, sy0, sz0, sx1, sy1, sz1, sdy);
        sy0 += sdy;
        sy1 += sdy;
        for (int i = 0; i < nb; i++)
            sdx = clipX(boxes + i * 6, sx0, sy0, sz0, sx1, sy1, sz1, sdx);
        sx0 += sdx;
        sx1 += sdx;
        for (int i = 0; i < nb; i++)
            sdz = clipZ(boxes + i * 6, sx0, sy0, sz0, sx1, sy1, sz1, sdz);
        sz0 += sdz;
        sz1 += sdz;
        fx down = -FX(0.5);
        for (int i = 0; i < nb; i++)
            down = clipY(boxes + i * 6, sx0, sy0, sz0, sx1, sy1, sz1, down);
        if (fsq(sdx) + fsq(sdz) > fsq(dx) + fsq(dz)) {
            dx = sdx;
            dz = sdz;
            dy = sy0 + down - e->y;
            x0 = sx0;
            x1 = sx1;
            z0 = sz0;
            z1 = sz1;
            y0 = sy0 + down;
        }
    }
    e->onground = (ody != dy && ody < 0);
    e->horizontal_collision = (odx != dx || odz != dz);
    e->x = (x0 + x1) / 2;
    e->y = y0;
    e->z = (z0 + z1) / 2;
    if (e->onground) {
        if (g_fall > 0 && e == P) {
            int dmg = FXINT(g_fall - FX(3) + FX(0.999));
            if (dmg > 0 && !g_creative)
                player_hurt(dmg, 0);
            g_fall = 0;
        }
    } else if (dy < 0 && e == P)
        g_fall -= dy;
    if (odx != dx)
        e->vx = 0;
    if (ody != dy)
        e->vy = 0;
    if (odz != dz)
        e->vz = 0;
}
int ent_free(Ent* e, fx dx, fx dy, fx dz) {
    fx hw = e->bw / 2;
    fx x0 = e->x - hw + dx, y0 = e->y + dy, z0 = e->z - hw + dz, x1 = e->x + hw + dx,
       y1 = e->y + e->bh + dy, z1 = e->z + hw + dz;
    int n = collect_boxes(x0, y0, z0, x1, y1, z1, boxes, 64);
    for (int i = 0; i < n; i++) {
        fx* p = boxes + i * 6;
        if (x1 > p[0] && x0 < p[3] && y1 > p[1] && y0 < p[4] && z1 > p[2] && z0 < p[5])
            return 0;
    }
    /* Entity.isFree also rejects liquid cells; this is required by the swim-up
     * check, which tests whether the player can move clear of the water. */
    for (int x = FXINT(x0); x <= FXINT(x1); x++)
        for (int y = FXINT(y0); y <= FXINT(y1); y++)
            for (int z = FXINT(z0); z <= FXINT(z1); z++) {
                int id = wget(x, y, z);
                if (iswater(id) || id == LAVA || id == STILLLAVA)
                    return 0;
            }
    return 1;
}
static int inwater(Ent* e) {
    fx hw = e->bw / 2;
    fx miny = e->y + FX(0.4), maxy = e->y + e->bh - FX(0.4);
    int x0 = FXINT(e->x - hw), x1 = FXINT(e->x + hw);
    int y0 = FXINT(miny), y1 = FXINT(maxy + FX(1));
    int z0 = FXINT(e->z - hw), z1 = FXINT(e->z + hw);
    for (int x = x0; x <= x1; x++)
        for (int z = z0; z <= z1; z++)
            for (int y = y0; y < y1; y++) {
                int id = wget(x, y, z);
                if (id != WATER && id != STILLWATER)
                    continue;
                int depth = wdata(x, y, z);
                fx surface = FXI(y + 1) - FXI(depth < 8 ? depth + 1 : 0) / 9;
                if (miny < FXI(y + 1) && maxy > surface)
                    return 1;
            }
    return 0;
}
static int inlava(Ent* e) {
    fx hw = e->bw / 2;
    int x0 = FXINT(e->x - hw + FX(0.1)), x1 = FXINT(e->x + hw - FX(0.1));
    int y0 = FXINT(e->y + FX(0.4)), y1 = FXINT(e->y + e->bh - FX(0.4) + FX(1));
    int z0 = FXINT(e->z - hw + FX(0.1)), z1 = FXINT(e->z + hw - FX(0.1));
    for (int x = x0; x <= x1; x++)
        for (int z = z0; z <= z1; z++)
            for (int y = y0; y < y1; y++) {
                int id = wget(x, y, z);
                if (id == LAVA || id == STILLLAVA)
                    return 1;
            }
    return 0;
}

void player_init(int creative) {
    P = &L.ents[0];
    memset(P, 0, sizeof(*P));
    P->type = 1;
    P->bw = FX(0.6);
    P->bh = FX(1.8);
    g_creative = creative;
    g_health = 20;
    g_air = 300;
    g_flying = 0;
    g_fall = 0;
    g_sneak = g_onfire = invuln = hurtT = deathT = 0;
    last_jump = 0;
    bob = next_step = 0;
    memset(g_armor, 0, sizeof(g_armor));
    memset(g_armordmg, 0, sizeof(g_armordmg));
    g_mining = g_has_hit = 0;
    g_breakprog = 0;
    inv_init(creative);
    player_respawn();
}
void player_respawn(void) {
    g_health = 20;
    deathT = 0;
    g_fall = 0;
    g_onfire = 0;
    P->x = P->ox = FXI(L.spawnX) + FX(0.5);
    P->z = P->oz = FXI(L.spawnZ) + FX(0.5);
    P->y = P->oy = FXI(wtop(L.spawnX, L.spawnZ));
    P->vx = P->vy = P->vz = 0;
    while (P->y < FXI(WH) && !ent_free(P, 0, 0, 0))
        P->y += FX(1);
    P->oy = P->y;
}
void player_hurt(int dmg, Ent* src) {
    if (g_creative || g_health <= 0)
        return;
    if (g_peaceful && src && (src->type >= E_ZOMBIE && src->type <= E_PIGZOMBIE))
        return;
    if (invuln > 10) {
        if (dmg <= invuln)
            return;
        dmg -= invuln;
    }
    /* armor absorb */
    int av = 0;
    for (int i = 0; i < 4; i++)
        av += item_armordef(g_armor[i]);
    int v = dmg * (25 - av);
    g_health -= v / 25;
    for (int i = 0; i < 4; i++)
        if (g_armor[i]) {
            g_armordmg[i] += MAX(1, dmg / 4);
            if (g_armordmg[i] > I_maxdmg[g_armor[i]]) {
                g_armor[i] = 0;
                g_armordmg[i] = 0;
            }
        }
    invuln = 20;
    hurtT = 10;
    snd_play("hurt", 80);
    if (src) {
        fx dx = src->x - P->x, dz = src->z - P->z;
        fx d = flength(dx, 0, dz) + 1;
        P->vx -= fmul(fdiv(dx, d), FX(0.4));
        P->vz -= fmul(fdiv(dz, d), FX(0.4));
        P->vy = FX(0.4);
    }
    if (g_health <= 0) {
        g_health = 0;
        deathT = 1;
        snd_play("hurt", 100);
        ui_open(SCR_DEATH);
    }
}
void ent_hurt(Ent* e, int dmg, Ent* src) {
    if (e == P) {
        player_hurt(dmg, src);
        return;
    }
    if (e->type == E_ITEM) {
        e->removed = 1;
        return;
    }
    e->hp -= dmg;
    e->hurt = 10;
    if (src) {
        fx dx = src->x - e->x, dz = src->z - e->z;
        fx d = flength(dx, 0, dz) + 1;
        e->vx -= fmul(fdiv(dx, d), FX(0.4));
        e->vz -= fmul(fdiv(dz, d), FX(0.4));
        e->vy = FX(0.4);
    }
    if (e->type >= E_PIG && e->type <= E_CHICKEN) {
        e->timer = 60;
        e->target = 1; /* Animal.hurt starts fleeing */
    } else if (e->type >= E_ZOMBIE && e->type <= E_PIGZOMBIE &&
               (src == P || (src && src->type == E_ARROW && src->dir && src->target > 0))) {
        e->target = 1; /* Monster.hurt retaliates against the local player */
    }
    if (e->hp <= 0) {
        e->death = 1;
        /* loot */
        int loot = 0, n = 0;
        if (e->type == E_PIG) {
            loot = 319;
            n = RNDI(3);
        } else if (e->type == E_COW) {
            loot = 363;
            n = 1 + RNDI(3);
        } else if (e->type == E_CHICKEN) {
            loot = 365;
            n = 1;
        } else if (e->type == E_SHEEP) {
            loot = WOOL;
            n = 1;
        } else if (e->type == E_ZOMBIE) {
            loot = 288;
            n = RNDI(2);
        } else if (e->type == E_SKELETON) {
            loot = 262;
            n = RNDI(3);
        } else if (e->type == E_CREEPER) {
            loot = 289;
            n = RNDI(3);
        } else if (e->type == E_SPIDER) {
            loot = 287;
            n = RNDI(3);
        } else if (e->type == E_PIGZOMBIE) {
            loot = 266;
            n = RNDI(2);
        }
        for (int i = 0; i < n; i++) {
            Ent* it = ent_spawn(E_ITEM, e->x, e->y, e->z);
            if (it) {
                it->item = loot;
                it->count = 1;
            }
        }
        e->removed = 1;
    }
}
static int mob_can_see_player(const Ent* e) {
    if (!P)
        return 0;
    fx x0 = e->x, y0 = e->y + fmul(e->bh, FX(0.85)), z0 = e->z;
    fx dx = P->x - x0, dy = P->y + FX(1.62) - y0, dz = P->z - z0;
    int steps = FXINT(flength(dx, dy, dz) * 4);
    if (steps > 128)
        steps = 128;
    for (int i = 1; i < steps; i++) {
        fx t = (fx)(((int64_t)i << 16) / steps);
        int id = wget(FXINT(x0 + fmul(dx, t)), FXINT(y0 + fmul(dy, t)),
                      FXINT(z0 + fmul(dz, t)));
        if (id > 0 && T_solid[id])
            return 0;
    }
    return 1;
}

/* Target steering follows MC's yaw convention: yaw 0 faces +Z, so its
 * forward vector is (-sin(yaw), cos(yaw)). The previous code used a vector
 * rotated 90 degrees from its own target heading, making hostiles circle the
 * player while knockback carried them away. */
static void mob_forward(Ent* e, fx speed) {
    e->vx -= fmul(fsin(e->yaw), speed);
    e->vz += fmul(fcos(e->yaw), speed);
}
static void mob_ai(Ent* e) {
    int hostile = e->type >= E_ZOMBIE && e->type <= E_PIGZOMBIE;
    int passive = e->type >= E_PIG && e->type <= E_CHICKEN;
    fx dx = P->x - e->x, dz = P->z - e->z;
    fx dist = flength(dx, 0, dz);
    e->walkO = e->walk;
    e->walkSpeedO = e->walkSpeed;
    if (e->hurt > 0)
        e->hurt--;
    if (e->attack_time > 0)
        e->attack_time--;

    int visible = hostile && g_health > 0 && !g_peaceful && dist < FX(16) && mob_can_see_player(e);
    if (hostile && g_health > 0 && !g_peaceful) {
        if (!e->target && dist < FX(16) && visible)
            e->target = 1;
        if (dist > FX(32))
            e->target = 0;
    } else if (hostile && (g_health <= 0 || g_peaceful))
        e->target = 0;

    if (hostile && e->target && g_health > 0 && !g_peaceful) {
        e->yaw = fatan2(dz, dx) - FX(90);
        int hold = (e->type == E_SKELETON && dist < FX(10)) ||
                   (e->type == E_CREEPER && dist < FX(3));
        if (!hold && dist > FX(2))
            mob_forward(e, FX(0.02));

        if (e->type == E_CREEPER) {
            if (visible && dist < FX(3)) {
                if (++e->fuse >= 30) {
                    world_explode(e->x, e->y, e->z, FX(2.4), e - L.ents);
                    e->removed = 1;
                }
            } else if (e->fuse > 0)
                e->fuse--;
        } else if (e->type == E_SKELETON) {
            if (visible && dist < FX(10) && e->attack_time <= 0) {
                e->attack_time = 60;
                Ent* a = ent_spawn(E_ARROW, e->x, e->y + FX(1.4), e->z);
                if (a) {
                    fx dy = P->y + FX(1) - a->y;
                    fx d = flength(dx, dy, dz) + 1;
                    a->vx = fmul(fdiv(dx, d), FX(1.5));
                    a->vy = fmul(fdiv(dy, d), FX(1.5)) + FX(0.1);
                    a->vz = fmul(fdiv(dz, d), FX(1.5));
                    a->dir = 1;
                    a->target = -1; /* arrow shot by a hostile, not the local player */
                    a->owner = (int)(e - L.ents) + 1;
                }
            }
        } else if (visible && dist < FX(2) && e->y < P->y + P->bh &&
                   e->y + e->bh > P->y && e->attack_time <= 0) {
            e->attack_time = e->type == E_PIGZOMBIE ? 40 : 20;
            int damage = e->type == E_PIGZOMBIE ? 5 : (e->type == E_ZOMBIE ? 4 : 2);
            player_hurt(damage, e);
        }
    } else if (passive && e->target && e->timer > 0) {
        /* Animal.hurt starts a timed flee; monsters do not share that path. */
        e->timer--;
        if (e->timer > 0) {
            e->yaw = fatan2(-dz, -dx) - FX(90);
            mob_forward(e, FX(0.03));
        } else
            e->target = 0;
    } else {
        if (e->timer > 0)
            e->timer--;
        else if (RNDI(40) == 0) {
            e->yaw = RND() * 360;
            e->timer = 20 + RNDI(40);
        }
        if (e->timer > 0)
            mob_forward(e, passive ? FX(0.01) : FX(0.006));
    }

    /* The original MC movement vector is also used for obstacle probing. */
    if (e->onground) {
        fx nx = -fmul(fsin(e->yaw), FX(0.4)), nz = fmul(fcos(e->yaw), FX(0.4));
        if (!ent_free(e, nx, 0, nz) && ent_free(e, nx, FX(1.1), nz))
            e->vy = FX(0.42);
    }
}
void ents_tick(void) {
    for (int i = 1; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (!e->type)
            continue;
        e->ox = e->x;
        e->oy = e->y;
        e->oz = e->z;
        e->oyaw = e->yaw;
        e->age++;
        if (e->type == E_ITEM) {
            if (e->timer > 0)
                e->timer--;
            e->vy -= FX(0.04);
            ent_move(e, e->vx, e->vy, e->vz);
            e->vx = e->vx * 98 / 100;
            e->vz = e->vz * 98 / 100;
            e->vy = e->vy * 98 / 100;
            if (e->onground) {
                e->vx = e->vx * 6 / 10;
                e->vz = e->vz * 6 / 10;
            }
            if (e->age >= 6000)
                e->removed = 1;
            /* pickup */
            if (e->timer <= 0 && g_health > 0) {
                fx dx = e->x - P->x, dz = e->z - P->z;
                if (dx > -FX(1.5) && dx < FX(1.5) && dz > -FX(1.5) && dz < FX(1.5) &&
                    e->y > P->y - FX(1) && e->y < P->y + FX(2)) {
                    int left = inv_add(e->item, e->count, e->aux);
                    if (left == 0) {
                        snd_play("pop", 60);
                        e->removed = 1;
                    } else
                        e->count = left;
                }
            }
        } else if (e->type == E_ARROW || e->type == E_THROWN) {
            e->vy -= FX(0.05);
            fx nx = e->x + e->vx, ny = e->y + e->vy, nz = e->z + e->vz;
            int bx = FXINT(nx), by = FXINT(ny), bz = FXINT(nz);
            int t = wget(bx, by, bz);
            if (t && T_solid[t]) {
                e->removed = 1;
                snd_play_at("bowhit", e->x, e->y, e->z, 80);
            } else { /* hit entities */
                for (int j = 0; j < MAXE; j++) {
                    Ent* o = &L.ents[j];
                    if (!o->type || o == e || o->removed ||
                        (e->owner > 0 && j == e->owner - 1))
                        continue;
                    if (o->type == E_ITEM || o->type == E_ARROW)
                        continue;
                    fx dx = o->x - e->x, dy = o->y + o->bh / 2 - e->y, dz = o->z - e->z;
                    if (fsq(dx) + fsq(dy) + fsq(dz) < fsq(FX(0.8))) {
                        ent_hurt(o, e->dir ? 4 : 0, e);
                        if (e->dir)
                            e->removed = 1;
                        break;
                    }
                }
                e->x = nx;
                e->y = ny;
                e->z = nz;
                e->vx = e->vx * 99 / 100;
                e->vz = e->vz * 99 / 100;
                e->vy = e->vy * 99 / 100;
                e->yaw = fatan2(e->vz, e->vx) - FX(90);
                if (e->age > 1200)
                    e->removed = 1;
            }
        } else if (e->type == E_TNT) {
            e->vy -= FX(0.04);
            ent_move(e, e->vx, e->vy, e->vz);
            e->vx = e->vx * 98 / 100;
            e->vz = e->vz * 98 / 100;
            if ((e->fuse & 7) == 0)
                spawn_smoke(e->x, e->y + FX(1), e->z);
            if (--e->fuse <= 0) {
                world_explode(e->x, e->y + FX(0.5), e->z, FX(3.1), -1);
                e->removed = 1;
            }
        } else if (e->type == E_FALLING) {
            e->vy -= FX(0.04);
            ent_move(e, e->vx, e->vy, e->vz);
            if (e->age == 1) {
                int bx = FXINT(e->x), by = FXINT(e->y + FX(0.5)), bz = FXINT(e->z);
                if (wget(bx, by, bz) == e->item)
                    wset(bx, by, bz, 0, 0);
                else
                    e->removed = 1;
            }
            if (e->onground) {
                int bx = FXINT(e->x), by = FXINT(e->y + FX(0.5)), bz = FXINT(e->z);
                if (wget(bx, by, bz) == 0)
                    wset(bx, by, bz, e->item, e->aux);
                else {
                    Ent* it = ent_spawn(E_ITEM, e->x, e->y, e->z);
                    if (it) {
                        it->item = e->item;
                        it->count = 1;
                        it->aux = e->aux;
                    }
                }
                e->removed = 1;
            }
            if (e->age > 100)
                e->removed = 1;
        } else {
            /* mob */
            mob_ai(e);
            e->inwater = inwater(e);
            if (e->inwater) {
                e->vy += FX(0.02);
                e->vx = e->vx * 8 / 10;
                e->vz = e->vz * 8 / 10;
                e->vy = e->vy * 8 / 10;
            } else {
                e->vy -= FX(0.08);
                e->vy = e->vy * 98 / 100;
                e->vx = e->vx * 91 / 100;
                e->vz = e->vz * 91 / 100;
            }
            ent_move(e, e->vx, e->vy, e->vz);
            fx mx = e->x - e->ox, mz = e->z - e->oz;
            fx speed = MIN(FX(1), flength(mx, 0, mz) * 4);
            e->walkSpeed += fmul(speed - e->walkSpeed, FX(0.4));
            e->walk += e->walkSpeed;
            /* despawn far */
            fx dx = e->x - P->x, dz = e->z - P->z;
            if (fsq(dx) + fsq(dz) > fsq(FXI(96)) && e->type >= E_ZOMBIE)
                e->removed = 1;
            if (e->y < FX(-10))
                e->removed = 1;
        }
        if (e->removed) {
            e->type = 0;
        }
    }
    /* mob spawning (survival) */
    if (!g_creative && (L.time & 1) == 0) {
        int monsters = 0, animals = 0;
        for (int i = 1; i < MAXE; i++) {
            Ent* e = &L.ents[i];
            if (!e->type)
                continue;
            if (e->type >= E_ZOMBIE && e->type <= E_PIGZOMBIE)
                monsters++;
            else if (e->type >= E_PIG && e->type <= E_CHICKEN)
                animals++;
        }
        if (!g_peaceful && monsters < 20) {
            for (int tries = 0; tries < 8; tries++) {
                int x = FXINT(P->x) + RNDI(64) - 32, z = FXINT(P->z) + RNDI(64) - 32;
                if ((x & ~255) || (z & ~255))
                    continue;
                int y = wtop(x, z);
                if (y <= 0)
                    continue;
                int dx = x - FXINT(P->x), dz = z - FXINT(P->z);
                if (dx * dx + dz * dz < 24 * 24)
                    continue;
                if (wlight(x, y, z) <= RNDI(8) && T_solid[wget(x, y - 1, z)] &&
                    !T_solid[wget(x, y, z)]) {
                    int t = E_ZOMBIE + RNDI(4);
                    Ent* e = ent_spawn(t, FXI(x) + FX(0.5), FXI(y), FXI(z) + FX(0.5));
                    (void)e;
                    break;
                }
            }
        }
        if ((L.time % 400) < 2 && animals < 15) {
            for (int tries = 0; tries < 8; tries++) {
                int x = FXINT(P->x) + RNDI(64) - 32, z = FXINT(P->z) + RNDI(64) - 32;
                if ((x & ~255) || (z & ~255))
                    continue;
                int y = wtop(x, z);
                if (wget(x, y - 1, z) == GRASS && wlight(x, y, z) > 8) {
                    int t = E_PIG + RNDI(4);
                    ent_spawn(t, FXI(x) + FX(0.5), FXI(y), FXI(z) + FX(0.5));
                    break;
                }
            }
        }
    }
}
void player_tick(void) {
    P->ox = P->x;
    P->oy = P->y;
    P->oz = P->z;
    if (g_health <= 0) {
        deathT++;
        return;
    }
    if (invuln > 0)
        invuln--;
    if (hurtT > 0)
        hurtT--;
    if (g_flying)
        g_sneak = 0; /* saved sneak state never turns into a flight slow-down */
    P->inwater = inwater(P);
    int lava = inlava(P);
    if (lava && !g_creative) {
        player_hurt(4, 0);
        g_onfire = 300;
    }
    if (g_onfire > 0) {
        g_onfire--;
        if ((g_onfire % 20) == 0 && !g_creative)
            player_hurt(1, 0);
    }
    if (P->inwater) {
        g_fall = 0;
        g_onfire = 0;
    }
    /* underwater air */
    int head = wget(FXINT(P->x), FXINT(P->y + FX(1.62)), FXINT(P->z));
    if (head == WATER || head == STILLWATER) {
        if (--g_air <= 0) {
            g_air = 0;
            if ((L.time % 20) == 0)
                player_hurt(2, 0);
        }
    } else
        g_air = 300;
    /* input movement */
    uint32_t h = g_input.held;
    fx fwd = (h & (1 << A_FWD) ? FX(1) : 0) - (h & (1 << A_BACK) ? FX(1) : 0);
    fx str = (h & (1 << A_RIGHT) ? FX(1) : 0) - (h & (1 << A_LEFT) ? FX(1) : 0);
    if (g_sneak && !g_flying) {
        fwd = fmul(fwd, FX(0.3));
        str = fmul(str, FX(0.3));
    }
    /* turning */
    fx sens = FX(2) + g_opt_sens * FX(0.06);
    if (h & (1 << A_TURNL))
        P->yaw -= sens;
    if (h & (1 << A_TURNR))
        P->yaw += sens;
    P->yaw %= FX(360);
    if (h & (1 << A_LOOKUP))
        P->pitch -= sens * (g_opt_inverty ? -1 : 1);
    if (h & (1 << A_LOOKDOWN))
        P->pitch += sens * (g_opt_inverty ? -1 : 1);
    P->pitch = fclamp(P->pitch, FX(-90), FX(90));
    g_yaw = P->yaw;
    g_pitch = P->pitch;
    /* jump / fly */
    int jump = (g_input.pressed & (1 << A_JUMP)) || (h & (1 << A_JUMP));
    if (g_creative) {
        if (g_input.pressed & (1 << A_JUMP)) {
            uint32_t now = s40_uptime_ms();
            if (last_jump && now - last_jump < 300) {
                g_flying = !g_flying;
                if (g_flying) {
                    P->vy = 0;
                    g_sneak = 0;
                }
            }
            last_jump = now;
        }
        if (g_flying) {
            if (h & (1 << A_JUMP))
                P->vy += FX(0.15);
            if (h & (1 << A_SNEAK))
                P->vy -= FX(0.15);
        }
    }
    if (!g_flying) {
        if (jump && P->onground && !P->inwater)
            P->vy = FX(0.42);
        else if (jump && P->inwater)
            P->vy += FX(0.04);
    }
    /* accelerate */
    fx sy = fsin(P->yaw), cy = fcos(P->yaw);
    fx accel = g_flying ? FX(0.05) : (P->onground ? FX(0.1) : FX(0.02));
    if (P->inwater || lava)
        accel = FX(0.02);
    fx mx = fmul(str, cy) + fmul(fwd, sy), mz = fmul(fwd, cy) - fmul(str, sy);
    fx ml = flength(mx, 0, mz);
    if (ml > FX(1)) {
        mx = fdiv(mx, ml);
        mz = fdiv(mz, ml);
    }
    P->vx += fmul(mx, accel);
    P->vz += fmul(mz, accel);
    /* ladder */
    int lad = wget(FXINT(P->x), FXINT(P->y), FXINT(P->z)) == LADDER;
    if (lad) {
        P->vx = fclamp(P->vx, FX(-0.15), FX(0.15));
        P->vz = fclamp(P->vz, FX(-0.15), FX(0.15));
        g_fall = 0;
        if (P->vy < FX(-0.15))
            P->vy = FX(-0.15);
        if (g_sneak && P->vy < 0)
            P->vy = 0;
    }
    /* Launch before the collision sweep, just like a manual jump. Applying
     * gravity before the first upward movement loses enough height to miss
     * a full block. Slabs already step up in ent_move. */
    if (g_opt_autojump && P->onground && !g_sneak && !g_flying && !P->inwater && !lad &&
        (mx || mz)) {
        fx nx = fmul(mx, FX(0.4)), nz = fmul(mz, FX(0.4));
        if (!ent_free(P, nx, FX(0.5), nz) && ent_free(P, nx, FX(1), nz) && ent_free(P, 0, FX(1), 0))
            P->vy = FX(0.42);
    }
    ent_move(P, P->vx, P->vy, P->vz);
    if (lad && P->vx == 0 && P->vz == 0)
        P->vy = FX(0.2);
    if (g_flying) {
        P->vy = P->vy * 6 / 10;
        P->vx = P->vx * 91 / 100;
        P->vz = P->vz * 91 / 100;
        if (P->onground && !jump)
            g_flying = 0;
    } else if (P->inwater) {
        P->vx = P->vx * 8 / 10;
        P->vz = P->vz * 8 / 10;
        P->vy = P->vy * 8 / 10;
        P->vy -= FX(0.02);
        if (P->horizontal_collision && ent_free(P, P->vx, P->vy + FX(0.6), P->vz))
            P->vy = FX(0.3);
    } else if (lava) {
        P->vx = P->vx / 2;
        P->vz = P->vz / 2;
        P->vy = P->vy / 2;
        P->vy -= FX(0.02);
        if (P->horizontal_collision && ent_free(P, P->vx, P->vy + FX(0.6), P->vz))
            P->vy = FX(0.3);
    } else {
        P->vy -= FX(0.08);
        P->vy = P->vy * 98 / 100;
        fx fr = FX(0.91);
        if (P->onground) {
            int t = wget(FXINT(P->x), FXINT(P->y - FX(0.5)), FXINT(P->z));
            if (t)
                fr = T_frict[t] * 91 / 100;
        }
        P->vx = fmul(P->vx, fr);
        P->vz = fmul(P->vz, fr);
    }
    /* sneak edge guard */
    if (g_sneak && P->onground) { /* simple: prevent walking off (skip for brevity) */
    }
    /* step sounds */
    fx dx = P->x - P->ox, dz = P->z - P->oz;
    fx dist = flength(dx, 0, dz);
    bob += dist;
    if (P->onground && dist > FX(0.05)) {
        if (bob > next_step) {
            next_step = bob + FX(1.6);
            int t = wget(FXINT(P->x), FXINT(P->y - FX(0.2)), FXINT(P->z));
            if (t)
                snd_play(tile_stepsnd(t), 30);
        }
    }
    if (P->y < FX(-64))
        player_hurt(100, 0);
    /* cactus damage */
    int bx = FXINT(P->x), by = FXINT(P->y), bz = FXINT(P->z);
    if (wget(bx, by, bz) == CACTUS || wget(bx, by + 1, bz) == CACTUS)
        player_hurt(1, 0);
}
void ent_interact(Ent* e) {
    if (e->type == E_SHEEP && sel_id() == 359) { /* shear */
        for (int i = 0; i < 1 + RNDI(3); i++) {
            Ent* it = ent_spawn(E_ITEM, e->x, e->y + FX(1), e->z);
            if (it) {
                it->item = WOOL;
                it->count = 1;
                it->aux = 0;
            }
        }
        inv_damage_sel(1);
    }
}
