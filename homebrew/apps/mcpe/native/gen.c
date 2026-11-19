/* SPDX-License-Identifier: MIT */
#include "mc.h"
/* Two-dimensional Perlin noise sampled on a Q16.16 lattice. */
typedef struct {
    uint8_t permutation[257];
    struct {
        int8_t x, z;
    } slopes[512];
    fx ox, oz;
} Noise;
static void noise_init(Noise* n, MT* r) {
    n->ox = mt_float(r) * 256;
    n->oz = mt_float(r) * 256;
    for (int i = 0; i < 256; i++)
        n->permutation[i] = i;
    for (int i = 0; i < 256; i++) {
        int j = mt_int(r, 256 - i) + i, t = n->permutation[i];
        n->permutation[i] = n->permutation[j];
        n->permutation[j] = t;
    }
    /* Duplicate the gradients so a lattice neighbor can wrap without a mask. */
    n->permutation[256] = n->permutation[0];
    for (int i = 0; i < 256; i++) {
        int h = n->permutation[i] & 7;
        int u = (h & 1) ? -1 : 1, v = (h & 2) ? -2 : 2;
        n->slopes[i].x = h < 4 ? u : v;
        n->slopes[i].z = h < 4 ? v : u;
        n->slopes[i + 256] = n->slopes[i];
    }
}
static fx fade(fx t) {
    return fmul(fmul(fmul(t, t), t), fmul(t, fmul(t, FX(6)) - FX(15)) + FX(10));
}
static fx grad2(const Noise* n, int i, fx x, fx z) {
    return n->slopes[i].x * x + n->slopes[i].z * z;
}
typedef struct {
    int cell;
    fx frac, weight;
} Axis;

static Axis noise_axis(fx position) {
    fx frac = position & 0xffff;
    Axis a = {FXINT(position) & 255, frac, fade(frac)};
    return a;
}

static void noise_field(const Noise* n, int x0, int z0, int octaves, fx scale, fx sums[256]) {
    memset(sums, 0, 256 * sizeof(*sums));
    for (int octave = 0; octave < octaves; octave++, scale *= 2) {
        /* A lattice coordinate and its fade depend on just one axis. Reuse
         * them across the 16 samples on the other axis of this chunk. */
        Axis zs[16];
        for (int z = 0; z < 16; z++)
            zs[z] = noise_axis(n->oz + (z0 + z) * scale);
        for (int x = 0; x < 16; x++) {
            Axis sx = noise_axis(n->ox + (x0 + x) * scale);
            int left = n->permutation[sx.cell], right = n->permutation[sx.cell + 1];
            for (int z = 0; z < 16; z++) {
                Axis sz = zs[z];
                int A = left + sz.cell, B = right + sz.cell;
                fx a = grad2(n, A, sx.frac, sz.frac);
                fx b = grad2(n, B, sx.frac - FX(1), sz.frac);
                fx c = grad2(n, A + 1, sx.frac, sz.frac - FX(1));
                fx d = grad2(n, B + 1, sx.frac - FX(1), sz.frac - FX(1));
                fx lo = a + fmul(sx.weight, b - a);
                fx hi = c + fmul(sx.weight, d - c);
                sums[x * 16 + z] += (lo + fmul(sz.weight, hi - lo)) >> octave;
            }
        }
    }
}

/* The octave weights 1, 1/2, ... sum to (2^count - 1) / 2^(count - 1).
 * Each field has a fixed count, which makes the division constant on ARM. */
static fx octave_mean(fx sum, int count) { return sum * (1 << (count - 1)) / ((1 << count) - 1); }

static Noise nHeight, nScale, nTemp, nDown, nDetail;
static MT rng;
static int biome_type(fx temperature, fx rainfall) {
    if (temperature < FX(0.25))
        return 3; /* taiga/snow */
    if (temperature > FX(0.75) && rainfall < FX(0.4))
        return 1; /* desert */
    if (rainfall > FX(0.6))
        return 2; /* forest */
    return 0;     /* plains */
}

static void chunk_columns(int x0, int z0, uint8_t heights[256], uint8_t biomes[256]) {
    fx a[256], b[256];
    noise_field(&nHeight, x0, z0, 5, FX(0.008), a);
    noise_field(&nScale, x0, z0, 3, FX(0.004), b);
    for (int i = 0; i < 256; i++) {
        fx base = octave_mean(a[i], 5), scale = octave_mean(b[i], 3);
        fx amplitude = FX(14) + fmul(scale + FX(0.5), FX(26));
        a[i] = 64 + FXINT(fmul(base, amplitude));
    }
    noise_field(&nDetail, x0, z0, 2, FX(0.05), b);
    for (int i = 0; i < 256; i++)
        heights[i] = iclamp(a[i] + FXINT(fmul(octave_mean(b[i], 2), FX(3))), 8, 120);

    noise_field(&nTemp, x0, z0, 3, FX(0.012), a);
    noise_field(&nDown, x0, z0, 3, FX(0.02), b);
    for (int i = 0; i < 256; i++)
        biomes[i] = biome_type(octave_mean(a[i], 3) + FX(0.5), octave_mean(b[i], 3) + FX(0.5));
}
void gen_tree(int x, int y, int z, int type) {
    int spruce = type == 1;
    int h = (spruce ? 6 : 4) + mt_int(&rng, 3);
    if (y + h + 1 >= WH)
        return;
    for (int yy = y + (spruce ? 2 : h - 3); yy <= y + h; yy++) {
        int below_tip = y + h - yy;
        int r = spruce ? MIN(2, (below_tip + 1) / 2) : (below_tip <= 1 ? 1 : 2);
        for (int xx = x - r; xx <= x + r; xx++)
            for (int zz = z - r; zz <= z + r; zz++) {
                if (r && abs(xx - x) == r && abs(zz - z) == r && (spruce || mt_int(&rng, 2) == 0))
                    continue;
                if (wget(xx, yy, zz) == 0)
                    wset_raw(xx, yy, zz, LEAVES, type == 1 ? 1 : (type == 2 ? 2 : 0));
            }
    }
    for (int i = 0; i < h; i++)
        wset_raw(x, y + i, z, LOG, type == 1 ? 1 : (type == 2 ? 2 : 0));
}
static void ore(int x, int y, int z, int id, int count) {
    fx dir = mt_float(&rng) * 180;
    fx dx = fmul(fsin(dir), FXI(count)) / 8, dz = fmul(fcos(dir), FXI(count)) / 8;
    fx x0 = FXI(x) + dx, x1 = FXI(x) - dx, z0 = FXI(z) + dz, z1 = FXI(z) - dz;
    int y0 = y + mt_int(&rng, 3) + 2, y1 = y + mt_int(&rng, 3) + 2;
    for (int d = 0; d <= count; d++) {
        fx t = FXI(d) / count;
        fx xx = x0 + fmul(x1 - x0, t), yy = FXI(y0) + fmul(FXI(y1 - y0), t),
           zz = z0 + fmul(z1 - z0, t);
        fx r = fmul(fsin(t * 180) + FX(1), mt_float(&rng) * count) / 16 + FX(1);
        for (int bx = FXINT(xx - r / 2); bx <= FXINT(xx + r / 2); bx++)
            for (int by = FXINT(yy - r / 2); by <= FXINT(yy + r / 2); by++)
                for (int bz = FXINT(zz - r / 2); bz <= FXINT(zz + r / 2); bz++) {
                    fx ox = FXI(bx) + FX(0.5) - xx, oy = FXI(by) + FX(0.5) - yy,
                       oz = FXI(bz) + FX(0.5) - zz;
                    if (fsq(ox) + fsq(oy) + fsq(oz) < fsq(r / 2) && wget(bx, by, bz) == STONE)
                        wset_raw(bx, by, bz, id, 0);
                }
    }
}
static int gen_chunk(int cx, int cz) {
    int lowest = WH, highest = 0;
    uint8_t heights[256], biomes[256];
    chunk_columns(cx * 16, cz * 16, heights, biomes);
    uint8_t values[1024];
    for (int x = 0; x < 16; x++)
        for (int z = 0; z < 16; z++) {
            int wx = cx * 16 + x, wz = cz * 16 + z, col = x * 16 + z;
            /* Caves need the original coast height before lighting rebuilds this map. */
            L.height[wz * WS + wx] = heights[col] + 1;
            lowest = MIN(lowest, heights[col]);
            highest = MAX(highest, heights[col]);
        }
    int chunk = cx | (cz << 4);
    L.dirty[chunk] = 1;
    for (int sy = 0; sy < 32; sy++) {
        int bottom = sy * 4;
        /* The world was reset before generation. Only the first five layers
         * consume randomness for bedrock. Preserve their traversal order. */
        if (bottom > MAX(63, highest))
            break;
        if (bottom >= 5 && bottom + 3 < lowest - 4) {
            L.blocks.uni[chunk * 32 + sy] = STONE;
            continue;
        }
        for (int col = 0; col < 256; col++)
            for (int k = 0; k < 4; k++) {
                int y = sy * 4 + k, h = heights[col], biome = biomes[col], id = AIR;
                int beach = h >= 60 && h <= 65 && biome != 3;
                int sub = biome == 1 || beach ? SAND : DIRT;
                if (y < 5 && y <= mt_int(&rng, 5))
                    id = BEDROCK;
                else if (y < h - 4)
                    id = STONE;
                else if (y < h)
                    id = sub;
                else if (y == h)
                    id = (biome == 1 || beach || h < 63) ? sub : GRASS;
                else if (y <= 63)
                    id = (y == 63 && biome == 3) ? ICE : STILLWATER;
                values[col * 4 + k] = id;
            }
        world_set_section(&L.blocks, chunk * 32 + sy, values);
    }
    return biomes[8 * 16 + 8];
}

/* Walk a short chain of overlapping chambers. The original height map
 * leaves a solid roof under lakes and beaches, even along chunk borders. */
static void carve_chamber(int x, int y, int z, int radius) {
    for (int dx = -radius; dx <= radius; dx++)
        for (int dz = -radius; dz <= radius; dz++) {
            int wx = x + dx, wz = z + dz;
            if ((unsigned)wx >= WS || (unsigned)wz >= WS)
                continue;
            int surface = L.height[wz * WS + wx] - 1;
            int roof = surface <= 65 ? surface - 4 : surface;
            int cross = radius * radius - dx * dx - dz * dz;
            for (int dy = -2; dy <= 2; dy++) {
                int wy = y + dy;
                if (wy < 5 || wy > roof || dy * dy * radius * radius > 4 * cross)
                    continue;
                int id = wget(wx, wy, wz);
                if (id == STONE || id == DIRT || id == GRASS || id == SAND)
                    wset_raw(wx, wy, wz, AIR, 0);
            }
        }
}

static void carve_caves(void) {
    for (int tunnel = 0; tunnel < 64; tunnel++) {
        int x = 4 + mt_int(&rng, WS - 8), z = 4 + mt_int(&rng, WS - 8);
        int surface = L.height[z * WS + x] - 1;
        int entrance = tunnel % 4 == 0 && surface > 66;
        fx px = FXI(x), pz = FXI(z);
        fx py = FXI(entrance ? surface : 8 + mt_int(&rng, MAX(1, surface - 12)));
        int heading = mt_int(&rng, 360), bend = 0, steps = 30 + mt_int(&rng, 42);
        fx slope = entrance ? -FX(0.48) : 0;
        for (int i = 0; i < steps; i++) {
            carve_chamber(FXINT(px), FXINT(py), FXINT(pz), (i % 21 < 7) ? 3 : 2);
            bend = iclamp(bend + mt_int(&rng, 7) - 3, -12, 12);
            heading = (heading + bend + 360) % 360;
            if (i > 10 || !entrance)
                slope = fclamp(slope + FX(0.07) * (mt_int(&rng, 5) - 2), -FX(0.5), FX(0.5));
            px += fcos(FXI(heading));
            pz += fsin(FXI(heading));
            py = fclamp(py + slope, FX(7), FX(110));
            if (px < FX(2) || px >= FXI(WS - 2) || pz < FX(2) || pz >= FXI(WS - 2))
                break;
        }
        if ((tunnel & 3) == 0)
            s40_pump();
    }
}
static void decorate(int cx, int cz, int biome) {
    int xo = cx * 16, zo = cz * 16;
    for (int i = 0; i < 20; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 128), zo + mt_int(&rng, 16), COALORE, 8);
    for (int i = 0; i < 10; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 64), zo + mt_int(&rng, 16), IRONORE, 6);
    for (int i = 0; i < 2; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 32), zo + mt_int(&rng, 16), GOLDORE, 6);
    for (int i = 0; i < 1; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 16), zo + mt_int(&rng, 16), DIAMONDORE, 5);
    for (int i = 0; i < 4; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 16), zo + mt_int(&rng, 16), REDSTONEORE, 5);
    for (int i = 0; i < 1; i++)
        ore(xo + mt_int(&rng, 16), mt_int(&rng, 16), zo + mt_int(&rng, 16), LAPISORE, 4);
    /* trees */
    int trees = biome == 2 ? 6 : (biome == 3 ? 4 : biome == 0);
    if (mt_int(&rng, 10) == 0)
        trees++;
    for (int i = 0; i < trees; i++) {
        int x = xo + mt_int(&rng, 16), z = zo + mt_int(&rng, 16);
        int y = wtop(x, z);
        if (wget(x, y - 1, z) == GRASS)
            gen_tree(x, y, z, biome == 3 ? 1 : (mt_int(&rng, 5) == 0 ? 2 : 0));
    }
    /* flowers / grass / reeds / cactus */
    for (int i = 0; i < 8; i++) {
        int x = xo + mt_int(&rng, 16), z = zo + mt_int(&rng, 16), y = wtop(x, z);
        if (wget(x, y - 1, z) == GRASS && wget(x, y, z) == 0) {
            int r = mt_int(&rng, 4);
            wset_raw(x, y, z, r == 0 ? FLOWER : (r == 1 ? ROSE : TALLGRASS), 0);
        }
    }
    if (biome == 1)
        for (int i = 0; i < 3; i++) {
            int x = xo + mt_int(&rng, 16), z = zo + mt_int(&rng, 16), y = wtop(x, z);
            if (wget(x, y - 1, z) == SAND) {
                int hh = 1 + mt_int(&rng, 3);
                for (int k = 0; k < hh; k++)
                    wset_raw(x, y + k, z, CACTUS, 0);
            }
        }
    for (int i = 0; i < 4; i++) {
        int x = xo + mt_int(&rng, 16), z = zo + mt_int(&rng, 16), y = wtop(x, z);
        int ground = wget(x, y - 1, z);
        if ((ground == GRASS || ground == SAND) && wget(x, y, z) == AIR &&
            (iswater(wget(x - 1, y - 1, z)) || iswater(wget(x + 1, y - 1, z)) ||
             iswater(wget(x, y - 1, z - 1)) || iswater(wget(x, y - 1, z + 1)))) {
            int hh = 2 + mt_int(&rng, 3);
            for (int k = 0; k < hh; k++)
                wset_raw(x, y + k, z, REEDS, 0);
        }
    }
    /* springs */
    for (int i = 0; i < 8; i++) {
        int x = xo + mt_int(&rng, 16), y = mt_int(&rng, 120), z = zo + mt_int(&rng, 16);
        if (wget(x, y, z) == STONE && wget(x, y + 1, z) == STONE) {
            int liquid = mt_int(&rng, 4) == 0 ? LAVA : WATER;
            wset_raw(x, y, z, liquid, 0);
            world_addtick(x, y, z, liquid, 5);
        }
    }
    /* snow */
    if (biome == 3)
        for (int x = xo; x < xo + 16; x++)
            for (int z = zo; z < zo + 16; z++) {
                int y = wtop(x, z);
                if (y > 0 && y < WH && wget(x, y, z) == 0 && T_solid[wget(x, y - 1, z)])
                    wset_raw(x, y, z, SNOWLAYER, 0);
            }
}
static void progress(const char* s, int pct) {
    vid_clear(rgb565(16, 16, 16));
    textc(UI_W / 2, UI_H / 2 - 16, "Generating world", 0xFFFF);
    textc(UI_W / 2, UI_H / 2, s, 0xFFFF);
    rect(UI_W / 2 - 50, UI_H / 2 + 14, 100, 3, rgb565(80, 80, 80));
    rect(UI_W / 2 - 50, UI_H / 2 + 14, pct, 3, rgb565(128, 255, 128));
    vid_present();
    s40_pump();
}
static int spawn_ground(int x, int z) {
    int y = wtop(x, z);
    int id = wget(x, y - 1, z);
    if (id == SNOWLAYER)
        id = wget(x, y - 2, z);
    return (id == GRASS || id == DIRT || id == SAND || id == STONE || id == GRAVEL) ? y : 0;
}
static void choose_spawn(void) {
    /* Search outwards from the middle. Keep the initial view and the first
     * few steps clear of trunks, cliffs and water in front of the player. */
    for (int r = 0; r < WS / 2 - 4; r++)
        for (int dz = -r; dz <= r; dz++) {
            /* The middle rows of a ring contain only the two ends. */
            int stride = abs(dz) == r ? 1 : 2 * r;
            for (int dx = -r; dx <= r; dx += stride) {
                int x = WS / 2 + dx, z = WS / 2 + dz, y = spawn_ground(x, z);
                if (y < 64 || abs(spawn_ground(x - 1, z) - y) > 1 ||
                    abs(spawn_ground(x + 1, z) - y) > 1 || abs(spawn_ground(x, z - 1) - y) > 1)
                    continue;
                int clear = 1;
                for (int ahead = 1; clear && ahead <= 4; ahead++) {
                    int neighbor = spawn_ground(x, z + ahead);
                    clear = abs(neighbor - y) <= 1;
                }
                if (clear) {
                    L.spawnX = x;
                    L.spawnY = y;
                    L.spawnZ = z;
                    return;
                }
            }
        }
    L.spawnX = L.spawnZ = WS / 2;
    L.spawnY = wtop(L.spawnX, L.spawnZ);
}
void gen_world(int seed, int gametype, const char* name) {
    world_reset();
    L.seed = seed;
    L.gametype = gametype;
    L.time = 0;
    strncpy(L.name, name, 31);
    /* folder name */
    int n = 0;
    for (const char* p = name; *p && n < 38; p++) {
        if (*p != '/' && *p != '\\' && *p != ':' && *p != '*')
            L.folder[n++] = *p;
    }
    if (!n) {
        strcpy(L.folder, "world");
    }
    mt_seed(&rng, seed);
    noise_init(&nHeight, &rng);
    noise_init(&nScale, &rng);
    noise_init(&nTemp, &rng);
    noise_init(&nDown, &rng);
    noise_init(&nDetail, &rng);
    uint8_t center_biomes[256];
    for (int cx = 0; cx < 16; cx++)
        for (int cz = 0; cz < 16; cz++) {
            center_biomes[cx * 16 + cz] = gen_chunk(cx, cz);
            if (((cx * 16 + cz) & 7) == 0)
                progress("Building terrain", (cx * 16 + cz) * 65 / 256);
        }
    progress("Carving caves", 65);
    carve_caves();
    for (int cx = 0; cx < 16; cx++)
        for (int cz = 0; cz < 16; cz++) {
            decorate(cx, cz, center_biomes[cx * 16 + cz]);
            if (((cx * 16 + cz) & 15) == 0)
                progress("Decorating", 72 + (cx * 16 + cz) * 23 / 256);
        }
    progress("Lighting", 95);
    world_relight_all();
    choose_spawn();
    /* initial animals */
    if (gametype == 0)
        for (int i = 0; i < 12; i++) {
            int x = L.spawnX + mt_int(&rng, 32) - 16, z = L.spawnZ + mt_int(&rng, 32) - 16;
            int y = wtop(x, z);
            if (wget(x, y - 1, z) == GRASS) {
                int t = E_PIG + mt_int(&rng, 4);
                Ent* e = ent_spawn(t, FXI(x) + FX(0.5), FXI(y), FXI(z) + FX(0.5));
                (void)e;
            }
        }
    progress("Done", 100);
}
