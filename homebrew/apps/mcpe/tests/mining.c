/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "../native/mc.h"

void s40_test_time(uint32_t ms);

static void wall(int creative) {
    world_reset();
    L.spawnX = L.spawnZ = 128;
    player_init(creative);
    P->x = P->z = FX(128.5);
    P->y = FX(64);
    P->yaw = P->pitch = 0;
    for (int z = 129; z <= 132; z++)
        wset_raw(128, 65, z, creative ? STONE : LEAVES, 0);
}

void check_mining(void) {
    wall(1);
    s40_test_time(1000);
    /* A tap is effective even when released before the next game tick. */
    game_press_mine();
    game_release_mine();
    assert(wget(128, 65, 129) == AIR && wget(128, 65, 130) == STONE);
    s40_test_time(1100);
    game_tick_mine();
    assert(wget(128, 65, 130) == STONE);

    game_press_mine();
    assert(wget(128, 65, 130) == AIR);
    /* Catch-up ticks in one slow frame cannot multiply a held-key hit. */
    for (int i = 0; i < 8; i++)
        game_tick_mine();
    s40_test_time(1399);
    game_tick_mine();
    assert(wget(128, 65, 131) == STONE);
    s40_test_time(1400);
    game_tick_mine();
    assert(wget(128, 65, 131) == AIR && wget(128, 65, 132) == STONE);
    game_release_mine();

    /* Survival retains hardness/tool progress, with the same repeat delay. */
    wall(0);
    s40_test_time(UINT32_MAX - 100);
    game_press_mine();
    game_tick_mine();
    assert(wget(128, 65, 129) == LEAVES);
    for (int i = 0; i < 100 && wget(128, 65, 129) != AIR; i++)
        game_tick_mine();
    assert(wget(128, 65, 129) == AIR);
    s40_test_time(198); /* 299 ms later, across the uptime wrap. */
    game_tick_mine();
    assert(g_breakprog == 0 && wget(128, 65, 130) == LEAVES);
    s40_test_time(199);
    game_tick_mine();
    assert(g_breakprog > 0 && wget(128, 65, 130) == LEAVES);
    game_release_mine();
    s40_test_time(1000);
    /* Expire mining particles before the independent depth-buffer checks. */
    for (int i = 0; i < 20; i++)
        ren_particles();
    world_reset();
}
