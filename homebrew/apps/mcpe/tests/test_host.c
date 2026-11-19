/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>

#include "../native/mc.h"
void check_save_format(const char* root);
void check_qwerty_device(void);
void check_mining(void);
void check_menu_input(void);
/* provide a tiny assets_data stub so tests link without real assets */
const char GAME_VERSION[] = "test";
const uint16_t TEX_TITLE[256 * 64] = {0};
const uint16_t TEX_TERRAIN[256 * 256] = {0}, TEX_ITEMS[256 * 256] = {0}, TEX_ICONS[256 * 48] = {0},
                                 TEX_PART[256 * 256] = {0}, TEX_CLOUD[64 * 64] = {0},
                                 TEX_CHAR[64 * 32] = {0}, TEX_PIG[64 * 32] = {0},
                                 TEX_COW[64 * 32] = {0}, TEX_SHEEP[64 * 32] = {0},
                                 TEX_CHICKEN[64 * 32] = {0}, TEX_ZOMBIE[64 * 32] = {0},
                                 TEX_SKELETON[64 * 32] = {0}, TEX_CREEPER[64 * 32] = {0},
                                 TEX_SPIDER[64 * 32] = {0}, TEX_PIGZOMBIE[64 * 32] = {0};
const unsigned TEX_TERRAIN_w = 256, TEX_TERRAIN_h = 256, TEX_ITEMS_w = 256, TEX_ITEMS_h = 256,
               TEX_ICONS_w = 256, TEX_ICONS_h = 48, TEX_PART_w = 256, TEX_PART_h = 256,
               TEX_CLOUD_w = 64, TEX_CLOUD_h = 64;
const uint8_t FONT_MASK[256][8] = {
        ['P'] = {0xf0, 0x88, 0x88, 0xf0, 0x80, 0x80, 0x80, 0x00},
        ['4'] = {0x80, 0x80, 0x80, 0x80, 0x00, 0x80, 0x80, 0x00},
        ['2'] = {0x80, 0x80, 0x00, 0x80, 0x80, 0x80, 0x00, 0x00}};
const uint8_t FONT_W[256] = {[0] = 4, ['4'] = 4, ['2'] = 4};
const SndDef SOUNDS[] = {{"click", 0, 0}};
const unsigned SOUND_COUNT = 1;
static void check_presentation(void) {
    const uint32_t* panel = s40_display_open();
    for (int width = 120; width <= 240; width += 60) {
        vid_set_width(width);
        for (int i = 0; i < RW * RH; i++)
            FB[i] = (uint16_t)(i * 37u);
        vid_present();
        for (int y = 0; y < DISPLAY_H; y++)
            for (int x = 0; x < DISPLAY_W; x++) {
                int sy = y * RH / DISPLAY_H;
                int sx = x * RW / DISPLAY_W;
                uint16_t c = FB[sy * RW + sx];
                unsigned r = c >> 11, g = (c >> 5) & 63, b = c & 31;
                uint32_t argb = 0xff000000 | ((r * 8 + r / 4) << 16) | ((g * 4 + g / 16) << 8) |
                                (b * 8 + b / 4);
                assert(panel[y * DISPLAY_W + x] == argb);
            }
        /* A font texel must occupy exactly 2x2 panel pixels at every 3D resolution. */
        vid_clear(0);
        text(3, 5, "P", 0xffff);
        vid_present();
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                int ink = FONT_MASK['P'][y / 2] & (0x80 >> (x / 2));
                assert(panel[(10 + y) * DISPLAY_W + 6 + x] == (ink ? 0xffffffff : 0xff000000));
            }
    }
    vid_set_width(180);
}

static void check_render_and_lighting(void) {
    world_reset();
    /* Look straight down at an opaque floor straddling four chunk boundaries.
     * Mining at the corner exposes a block a level below the merged face. */
    for (int x = 119; x < 137; x++)
        for (int z = 119; z < 137; z++) {
            wset_raw(x, 62, z, STONE, 0);
            wset_raw(x, 63, z, STONE, 0);
        }
    wset_raw(125, 66, 128, TORCH, 0);
    wset_raw(122, 68, 122, LEAVES, 0);
    world_relight_all();
    assert(L.height[122 + 122 * WS] == 69);
    assert(wsky(122, 68, 122) == 14);
    assert(wblk(125, 66, 128) == 14 && wblk(126, 66, 128) == 13);
    L.spawnX = L.spawnZ = 128;
    player_init(0);
    P->pitch = FX(90);
    for (int i = 0; i < 40; i++)
        ren_frame();
    for (int width = 120; width <= 240; width += 60) {
        vid_set_width(width);
        ren_frame();
        for (int y = RH / 4; y < 3 * RH / 4; ++y)
            for (int x = RW / 4; x < 3 * RW / 4; ++x)
                assert(ZB[y * RW + x] >= 408 && ZB[y * RW + x] <= 420);
    }
    wset_raw(128, 63, 128, AIR, 0);
    ren_frame();
    assert(ZB[(RH / 2) * RW + RW / 2] >= 663 && ZB[(RH / 2) * RW + RW / 2] <= 677);
    vid_set_width(180);
}

static void check_auto_jump(int wall, int enabled, int ceiling) {
    world_reset();
    for (int z = 126; z < 148; z++)
        for (int x = 127; x < 130; x++) {
            wset_raw(x, 63, z, STONE, 0);
            if (z >= 130)
                for (int dy = 0; dy < wall; dy++)
                    wset_raw(x, 64 + dy, z, STONE, 0);
            if (ceiling)
                wset_raw(x, 66, z, STONE, 0);
        }
    L.spawnX = L.spawnZ = 128;
    player_init(0);
    P->y = FX(64);
    g_opt_autojump = enabled;
    input_init();
    s40_event press = {S40_EVENT_KEYBOARD, S40_KEY_DOWN, '2'};
    s40_input_handle(&g_input, &press);
    fx peak = P->y;
    for (int i = 0; i < 38; ++i) {
        player_tick();
        peak = MAX(peak, P->y);
    }
    if (wall == 1 && enabled && !ceiling) {
        assert(P->z > FX(132) && P->y == FX(65) && P->onground);
    } else {
        assert(P->z < FX(130) && peak == FX(64));
    }
    s40_input_release_all(&g_input);
    g_opt_autojump = 1;
}

static void check_terrain_coverage(void) {
    world_reset();
    /* Different materials split the merged ground into long edges meeting
     * shorter edges. Every camera ray still hits opaque ground within range. */
    for (int x = 118; x < 140; x++)
        for (int z = 118; z < 140; z++) {
            wset_raw(x, 63, z, (x + 3 * z) % 7 < 2 ? DIRT : STONE, 0);
            if (z > 131 && (x % 5))
                wset_raw(x, 64, z, STONE, 0);
        }
    L.spawnX = L.spawnZ = 128;
    player_init(0);
    for (int i = 0; i < 64; i++)
        ren_frame();
    for (int width = 120; width <= 240; width += 60) {
        vid_set_width(width);
        for (int k = 0; k < 23; k++) {
            P->yaw = FXI(k * 17);
            P->pitch = FXI(58 + k % 20);
            P->x = P->ox = FX(128.04) + k * FX(0.019);
            ren_frame();
            for (int i = 0; i < RW * RH; i++)
                assert(ZB[i] != 0xffff);
        }
    }
    vid_set_width(180);
}

static void check_view_through_wall(void) {
    world_reset();
    /* The back wall is in another section. Removing one block must reveal it
     * even when most of the screen tiles around the opening are occluded. */
    for (int x = 121; x < 136; x++)
        for (int y = 61; y < 70; y++) {
            wset_raw(x, y, 140, STONE, 0);
            wset_raw(x, y, 149, DIRT, 0);
        }
    L.spawnX = L.spawnZ = 128;
    player_init(0);
    P->x = P->ox = P->z = P->oz = FX(128.5);
    P->y = P->oy = FX(64);
    P->yaw = P->pitch = 0;
    for (int i = 0; i < 64; i++)
        ren_frame();
    for (int width = 120; width <= 240; width += 60) {
        vid_set_width(width);
        int center = RH / 2 * RW + RW / 2;
        wset_raw(128, 65, 140, AIR, 0);
        ren_frame();
        assert(abs((int)ZB[center] - 20 * 256 - 128) < 16);
        assert(abs((int)ZB[center + RW / 12] - 11 * 256 - 128) < 16);
        wset_raw(128, 65, 140, STONE, 0);
        ren_frame();
        assert(abs((int)ZB[center] - 11 * 256 - 128) < 16);
    }
    vid_set_width(180);
}

static void setup_flat_world(int min_x, int max_x, int min_z, int max_z) {
    world_reset();
    for (int z = min_z; z <= max_z; z++)
        for (int x = min_x; x <= max_x; x++)
            wset_raw(x, 63, z, STONE, 0);
    L.spawnX = L.spawnZ = 128;
    world_relight_all();
    player_init(0);
    P->x = P->ox = FX(128.5);
    P->y = P->oy = FX(64);
    P->z = P->oz = FX(128.5);
    P->onground = 1;
    P->vx = P->vy = P->vz = 0;
    g_peaceful = 0;
    memset(&g_input, 0, sizeof(g_input));
}

static int count_white_pixels(void) {
    int count = 0;
    for (int i = 0; i < RW * RH; i++)
        count += FB[i] == 0xFFFF;
    return count;
}

static void check_inventory_count_render(void) {
    world_reset();
    player_init(0);
    inv[0] = (Slot){STONE, 42, 0};
    ui_open(SCR_INV);
    vid_clear(0);
    ui_render();
    int with_count = count_white_pixels();
    inv[0].count = 1;
    vid_clear(0);
    ui_render();
    int without_count = count_white_pixels();
    assert(with_count > without_count);
    ui_open(SCR_NONE);
}

static void check_creative_catalog(void) {
    assert(creative_item_count() == 103);
    int id = -1, aux = -1;
    assert(creative_item_at(0, &id, &aux) && id == COBBLE && aux == 0);
    assert(creative_item_at(2, &id, &aux) && id == STONEBRICK && aux == 1);
    assert(creative_item_at(103, &id, &aux) == 0);
    for (int i = 0; i < creative_item_count(); i++) {
        assert(creative_item_at(i, &id, &aux));
        assert(id > 0 && id < ITEM_N && aux >= 0 && aux <= 15);
        if (!(id < 256 ? T_exists[id] : I_exists[id])) {
            fprintf(stderr, "creative catalog entry %d has unregistered native id %d aux %d\n", i, id,
                    aux);
            assert(0);
        }
    }
    int has_wool_7 = 0, has_log_2 = 0, has_sandstone_2 = 0;
    for (int i = 0; i < creative_item_count(); i++) {
        creative_item_at(i, &id, &aux);
        has_wool_7 |= id == WOOL && aux == 7;
        has_log_2 |= id == LOG && aux == 2;
        has_sandstone_2 |= id == SANDSTONE && aux == 2;
    }
    assert(has_wool_7 && has_log_2 && has_sandstone_2);
    assert(I_exists[362] && I_place[362] == MELONSTEM && item_icon(362, 0) == 62);

    player_init(1);
    const int defaults[] = {STONE, COBBLE, BRICK, TORCH, DIRT, PLANK};
    for (int i = 0; i < HOT_N - 1; i++) {
        assert(hotlink[i] == i);
        assert(inv[i].id == defaults[i] && inv[i].count == 1);
    }
    inv_select_creative(SANDSTONE, 2);
    assert(hotsel == 0 && inv[hotlink[0]].id == SANDSTONE && inv[hotlink[0]].aux == 2);
    inv_select_creative(WOOL, 7);
    assert(hotsel == 0 && inv[hotlink[0]].id == WOOL && inv[hotlink[0]].aux == 7);
    int wool_7_slots = 0;
    for (int i = 0; i < HOT_N - 1; i++)
        wool_7_slots += inv[hotlink[i]].id == WOOL && inv[hotlink[i]].aux == 7;
    assert(wool_7_slots == 1);

    /* The UI must expose every row, keep the last entry visible, and route its
     * selection into the same first-slot creative hotbar operation. */
    player_init(1);
    ui_open(SCR_INV);
    for (int i = 0; i < 11; i++)
        ui_key('8', S40_KEY_DOWN);
    for (int i = 0; i < 3; i++)
        ui_key('6', S40_KEY_DOWN);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_DOWN);
    assert(g_screen == SCR_INV && inv[hotlink[0]].id == 323 && inv[hotlink[0]].aux == 0);
    ui_open(SCR_NONE);
}

static void check_hostile_ai(void) {
    setup_flat_world(96, 160, 96, 160);
    Ent* mob = ent_spawn(E_ZOMBIE, FX(122.5), FX(64), FX(128.5));
    assert(mob);
    mob->yaw = 0;
    mob->onground = 1;
    fx old_x = mob->x;
    ents_tick();
    assert(mob->target && mob->x > old_x); /* target is due +X; no perpendicular flee */

    /* A hit establishes retaliation even outside the ordinary 16-block aggro
     * radius. Clear the deliberate knockback to isolate the next AI decision. */
    setup_flat_world(96, 160, 96, 160);
    mob = ent_spawn(E_ZOMBIE, FX(110.5), FX(64), FX(128.5));
    assert(mob);
    mob->onground = 1;
    ent_hurt(mob, 2, P);
    assert(mob->target == 1);
    mob->vx = mob->vy = mob->vz = 0;
    old_x = mob->x;
    ents_tick();
    assert(mob->x > old_x);

    setup_flat_world(96, 160, 96, 160);
    mob = ent_spawn(E_ZOMBIE, FX(129.5), FX(64), FX(128.5));
    assert(mob);
    mob->onground = 1;
    ents_tick();
    assert(g_health == 16 && mob->attack_time > 0);

    /* Skeleton arrows spawn inside their shooter; they must not immediately
     * collide with and damage the skeleton that fired them. */
    setup_flat_world(96, 160, 96, 160);
    mob = ent_spawn(E_SKELETON, FX(130.5), FX(64), FX(128.5));
    assert(mob);
    mob->onground = 1;
    ents_tick();
    assert(mob->hp == 10);
}

static void check_creative_flight_sneak(void) {
    setup_flat_world(120, 136, 120, 136);
    player_init(1);
    P->x = P->ox = FX(128.5);
    P->y = P->oy = FX(80);
    P->z = P->oz = FX(128.5);
    P->onground = 0;
    P->yaw = 0;
    g_flying = 1;
    g_sneak = 1;
    g_input.held = 1u << A_FWD;
    player_tick();
    assert(!g_sneak);
    assert(P->z > FX(128.52)); /* full flight acceleration, not sneak-scaled */
}

static void check_water_detection_and_exit(void) {
    setup_flat_world(120, 136, 120, 136);
    wset_raw(129, 64, 128, WATER, 0);
    world_relight_all();
    player_init(0);
    P->x = P->ox = FX(128.9); /* center sample would miss water at x=129 */
    P->y = P->oy = FX(64.5);
    P->z = P->oz = FX(128.5);
    player_tick();
    assert(P->inwater);

    setup_flat_world(120, 136, 120, 136);
    wset_raw(128, 64, 129, WATER, 0);
    for (int y = 64; y < 68; y++)
        wset_raw(128, y, 130, STONE, 0);
    world_relight_all();
    player_init(0);
    P->x = P->ox = FX(128.5);
    P->y = P->oy = FX(64.5);
    P->z = P->oz = FX(129.6);
    P->onground = 0;
    P->vz = FX(0.3);
    g_input.held = 1u << A_FWD;
    player_tick();
    assert(P->inwater && P->horizontal_collision);
    assert(P->vy == FX(0.3)); /* swim-up impulse when the raised box is clear */
}

static int count_depth_pixels(void) {
    int count = 0;
    for (int i = 0; i < RW * RH; i++)
        count += ZB[i] != 0xFFFF;
    return count;
}

static void check_mob_models_render(void) {
    setup_flat_world(116, 142, 116, 148);
    P->yaw = 0;
    P->pitch = FX(8);
    for (int frame = 0; frame < 48; frame++)
        ren_frame();
    int before = count_depth_pixels();
    const int types[] = {E_PIG, E_COW, E_SHEEP, E_CHICKEN, E_SPIDER,
                         E_CREEPER, E_ZOMBIE, E_SKELETON, E_PIGZOMBIE};
    const int xs[] = {124, 126, 128, 130, 132, 124, 127, 130, 133};
    const int zs[] = {129, 129, 129, 129, 129, 137, 137, 137, 137};
    for (unsigned i = 0; i < sizeof(types) / sizeof(*types); i++) {
        Ent* e = ent_spawn(types[i], FXI(xs[i]) + FX(0.5), FX(64), FXI(zs[i]) + FX(0.5));
        assert(e);
        e->yaw = e->oyaw = 0;
        e->walk = FX(1.4);
        e->walkO = FX(1.2);
        e->walkSpeed = e->walkSpeedO = FX(0.8);
        e->age = 7;
    }
    ren_frame();
    assert(count_depth_pixels() > before);
}

static void check_incremental_relighting(void) {
    world_reset();
    wset_raw(128, 64, 128, TORCH, 0);
    wset_raw(134, 64, 128, TORCH, 0);
    world_relight_all();
    assert(wblk(129, 64, 128) > 0);
    wset(128, 64, 128, AIR, 0);
    assert(wblk(129, 64, 128) > 0); /* the indexed second lamp remains active */
    wset(134, 64, 128, AIR, 0);
    assert(wblk(129, 64, 128) == 0);

    /* Bulk section replacement after relighting must replace the index too. */
    uint8_t section[1024] = {0};
    section[0] = TORCH; /* section for x=128, y=64, z=128 */
    int s = (((128 >> 4) | ((128 >> 4) << 4)) << 5) | (64 >> 2);
    world_set_section(&L.blocks, s, section);
    world_relight_at(128, 64, 128);
    assert(wblk(129, 64, 128) > 0);
    wset(128, 64, 128, AIR, 0);
    assert(wblk(129, 64, 128) == 0);

    /* An ordinary post-relight block placement/removal updates the index once. */
    wset(132, 64, 128, TORCH, 0);
    assert(wblk(133, 64, 128) > 0);
    wset(132, 64, 128, AIR, 0);
    assert(wblk(133, 64, 128) == 0);
}

int main(void) {
    fx_init();
    tiles_init();
    vid_init();
    check_presentation();
    check_menu_input();
    check_inventory_count_render();
    check_qwerty_device();
    check_creative_catalog();
    check_hostile_ai();
    check_creative_flight_sneak();
    check_water_detection_and_exit();
    check_incremental_relighting();
    check_mining();
    check_render_and_lighting();
    check_mob_models_render();
    check_auto_jump(1, 1, 0);
    check_auto_jump(2, 1, 0);
    check_auto_jump(1, 1, 1);
    check_auto_jump(1, 0, 0);
    check_terrain_coverage();
    check_view_through_wall();
    assert(mkdir("C:", 0777) == 0);
    assert(mkdir("C:/predefgallery", 0777) == 0);
    store_setroot();
    assert(store_can_create());
    const char* phone_worlds = "C:/predefgallery/mcpe6300/worlds";
    check_save_format(phone_worlds);
    assert(fsqrt(FX(16)) == FX(4));
    assert(fsin(FX(90)) == FX(1));
    assert(fcos(FX(180)) == -FX(1));

    gen_world(42, 1, "test");
    int spawn_x = L.spawnX, spawn_z = L.spawnZ;
    int height = wtop(spawn_x, spawn_z);
    int cave_air = 0, beach_sand = 0, spruce = 0;
    for (int x = 0; x < WS; x += 3)
        for (int z = 0; z < WS; z += 3) {
            for (int y = 12; y < 38; y += 3)
                cave_air += wget(x, y, z) == AIR;
            beach_sand += wget(x, 64, z) == SAND;
            int canopy = wtop(x, z) - 1;
            spruce += wget(x, canopy, z) == LEAVES && wdata(x, canopy, z) == 1;
        }
    assert(cave_air > 40 && beach_sand > 0 && spruce > 0);
    gen_world(42, 1, "test");
    assert(L.spawnX == spawn_x && L.spawnZ == spawn_z && wtop(spawn_x, spawn_z) == height);
    player_init(1);
    P->y += FXI(3);
    for (int i = 0; i < 80; i++)
        player_tick();
    assert(P->onground && FXINT(P->y) == height);
    P->pitch = FX(90);
    assert(raycast(FX(5)));
    int x = g_hitx, y = g_hity, z = g_hitz;
    int original = wget(x, y, z);
    assert(original != AIR);
    game_press_mine();
    game_tick_mine();
    game_release_mine();
    assert(wget(x, y, z) == AIR);
    P->y += FXI(2);
    game_press_use();
    assert(wget(x, y, z) == STONE);

    g_creative = 0;
    L.gametype = 0;
    inv_init(0);
    inv_add(LOG, 1, 0);
    recipe_craft(&RECIPES[0]);
    int planks = 0, logs = 0;
    for (int i = 0; i < INV_N; i++) {
        if (inv[i].id == PLANK)
            planks += inv[i].count;
        if (inv[i].id == LOG)
            logs += inv[i].count;
    }
    assert(planks == 4 && logs == 0);
    P->yaw = FX(76);
    P->pitch = FX(19);
    fx old_y = P->y;
    g_armor[0] = 298;
    g_armordmg[0] = 3;
    hotlink[2] = hotlink[hotsel];
    hotsel = 2;
    /* A failed save-and-quit must keep the world available for another attempt. */
    assert(rename(phone_worlds, "worlds-unavailable") == 0);
    ui_open(SCR_PAUSE);
    ui_key(S40_KEYCODE_DOWN, 1);
    ui_key(S40_KEYCODE_DOWN, 1);
    ui_key(S40_KEYCODE_SELECT, 1);
    assert(g_screen == SCR_NONE && P->y == old_y);
    assert(rename("worlds-unavailable", phone_worlds) == 0);
    assert(store_save());
    world_reset();
    assert(store_load("test"));
    assert(P->y == old_y && P->yaw == FX(76) && P->pitch == FX(19));
    assert(wget(x, y, z) == STONE);
    assert(hotsel == 2 && g_armor[0] == 298 && g_armordmg[0] == 3);
    assert(sel_id() == PLANK && inv[hotlink[hotsel]].count == 4);
    /* An absent card must leave the running world and its destination intact. */
    assert(!store_copy_to_other() && !store_is_card() && !g_opt_card);
    /* Match the mounted native volumes: C: is internal and E: is the card.
     * In particular, do not create D: to accommodate an incorrect game path. */
    assert(mkdir("E:", 0777) == 0);
    assert(store_copy_to_other() && store_is_card());
    g_opt_card = 0;
    options_load();
    assert(g_opt_card == 1);
    world_reset();
    assert(store_load("test") && P->y == old_y && wget(x, y, z) == STONE);
    assert(store_copy_to_other() && !store_is_card() && strcmp(L.folder, "test"));
    store_delete(L.folder);
    store_delete("test");
    worlds_scan();
    assert(g_worldn == 0);
    g_opt_card = 1;
    store_setroot();
    worlds_scan();
    assert(g_worldn == 1 && !strcmp(g_worlds[0].folder, "test"));
    world_reset();
    puts("World generation, movement, mining, placement, crafting and save/reload passed.");
    return 0;
}
