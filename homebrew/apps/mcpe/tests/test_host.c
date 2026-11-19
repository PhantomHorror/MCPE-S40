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
const uint8_t FONT_MASK[256][8] = {['P'] = {0xf0, 0x88, 0x88, 0xf0, 0x80, 0x80, 0x80, 0x00}};
const uint8_t FONT_W[256] = {4};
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

int main(void) {
    fx_init();
    tiles_init();
    vid_init();
    check_presentation();
    check_menu_input();
    check_qwerty_device();
    check_mining();
    check_render_and_lighting();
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
