/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "mc.h"
#ifndef MCPE_BENCH_ARM
#include <time.h>
#endif

/* QEMU versatilepb SYS_24MHz, with -icount shift=3 (8 ns per instruction).
 * Read the 32-bit counter around each frame so wraparound is harmless. */
#ifdef MCPE_BENCH_ARM
typedef uint32_t Stamp;
static Stamp stamp(void) { return *(volatile const uint32_t*)0x1000005c; }
static unsigned units(Stamp delta) { return (uint64_t)delta * 125 / 24; }
#define UNIT "instructions"
#else
typedef uint64_t Stamp;
static Stamp stamp(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
static unsigned units(Stamp delta) { return delta / 1000; }
#define UNIT "us"
#endif

static void render(void) {
    ren_frame();
    hud_render();
    vid_present();
}

static void sample(const char* name, int count, int yaw, int pitch, int z_offset, int travel) {
    uint64_t sum = 0, render_sum = 0, present_sum = 0;
    unsigned peak = 0;
    for (int i = 0; i < count; ++i) {
        /* Drive a fixed camera path irrespective of machine speed. */
        fx z = FXI(L.spawnZ + z_offset) + FX(0.5) + (travel ? i * FX(0.25) : 0);
        P->ox = P->x = FXI(L.spawnX) + FX(0.5);
        P->oz = P->z = z;
        P->oy = P->y = FXI(wtop(L.spawnX, FXINT(z)));
        P->yaw = FXI(yaw + i * 2);
        P->pitch = FXI(pitch);
        Stamp start = stamp();
        player_tick();
        world_tick();
        ents_tick();
        game_tick();
        ren_particles();
        Stamp simulation = stamp();
        ren_frame();
        hud_render();
        Stamp drawing = stamp();
        vid_present();
        Stamp end = stamp();
        unsigned frame = units(end - start);
        sum += frame;
        render_sum += units(drawing - simulation);
        present_sum += units(end - drawing);
        if (frame > peak)
            peak = frame;
    }
    printf("%-15s mean %lu  max %u  render+HUD %lu  convert %lu %s/frame\n",
           name, (unsigned long)(sum / count), peak, (unsigned long)(render_sum / count),
           (unsigned long)(present_sum / count), UNIT);
    fflush(stdout);
}

int main(void) {
    fx_init();
    tiles_init();
    vid_init();
#ifdef MCPE_BENCH_WIDTH
    vid_set_width(MCPE_BENCH_WIDTH);
#endif
    Stamp start = stamp();
    gen_world(42, 0, "bench");
    printf("World generation: %u %s\n", units(stamp() - start), UNIT);
    player_init(0);
    printf("Seed 42, spawn %d %d %d, %dx%d, distance %d\n",
           L.spawnX, L.spawnY, L.spawnZ, RW, RH, g_renderdist);
    sample("world entry", 12, 0, 0, 0, 0);
    for (int i = 0; i < 180; ++i)
        render();
    sample("spawn turn", 36, -36, 0, 0, 0);
    sample("near ground", 36, 8, 34, 5, 0);
    sample("chunk crossing", 36, -28, 6, 12, 1);
    return 0;
}
