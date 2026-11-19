/* SPDX-License-Identifier: MIT */
#include "mc.h"
int g_renderdist = 48;
fx g_camx, g_camy, g_camz;
/* camera basis */
static fx cyaw, syaw, cpit, spit, FOCAL;
/* mesh cache */
/* Cache the box and its face. Projected vertices are only needed while drawing. */
typedef struct {
    uint8_t x, y, z, width, height, depth, dir, tile, light, shade, tint;
} Face;
typedef struct {
    Face* f;
    uint16_t n, cap;
} Mesh;
static Mesh MESH[NSEC];
static uint32_t visible_mesh[NCHUNK * NCHUNK]; /* sections containing at least one face */
static uint32_t water_mesh[NCHUNK * NCHUNK];
static uint8_t nearby_chunks[NCHUNK * NCHUNK];
static int nearby_count;
static int cached_cx = -1, cached_cz = -1, cached_dist = -1;

static void discard_chunk(int ch) {
    for (int sy = 0; sy < 32; sy++) {
        Mesh* m = &MESH[ch * 32 + sy];
        if (m->f)
            free(m->f);
        *m = (Mesh){0};
    }
    visible_mesh[ch] = water_mesh[ch] = 0;
    L.meshdirty[ch] = UINT32_MAX;
}
void ren_invalidate(void) {
    for (int ch = 0; ch < NCHUNK * NCHUNK; ch++)
        discard_chunk(ch);
    nearby_count = 0;
    cached_cx = cached_cz = cached_dist = -1;
}

static void emit(Mesh* m, int dir, int x0, int y0, int z0, int x1, int y1, int z1, int tile,
                 int light, int shade, int tint) {
    if (m->n >= m->cap) {
        m->cap = m->cap ? m->cap * 2 : 8;
        m->f = xrealloc(m->f, m->cap * sizeof(Face));
    }
    m->f[m->n++] = (Face){x0, y0, z0, x1 - x0, y1 - y0, z1 - z0, dir, tile, light, shade, tint};
}
/* A slab/snow/liquid top can share a plane with a neighbor only when their
 * surface heights match. Side faces tagged for merging always span full cubes. */
static int same_surface(const Face* a, const Face* b, int dir) {
    if (memcmp(&a->tile, &b->tile, 4))
        return 0;
    if (dir == 1)
        return a->y + a->height == b->y + b->height;
    return dir != 0 || a->y == b->y;
}
static void merge_faces(Mesh* m) {
    static uint16_t grid[1024];
    for (int dir = 0; dir < 6; dir++) {
        memset(grid, 0, sizeof(grid));
        for (int i = 0; i < m->n; i++) {
            const Face* f = &m->f[i];
            if (f->dir == dir + 8)
                grid[(f->x >> 4) + (f->z & 0xf0) + ((f->y & 0xf0) << 4)] = i + 1;
        }
        int us = dir < 4 ? 1 : 16, vs = dir < 2 ? 16 : 256;
        for (int i = 0; i < m->n; i++) {
            Face* f = &m->f[i];
            if (f->dir != dir + 8)
                continue;
            f->dir = dir;
            int x = f->x >> 4, y = f->y >> 4, z = f->z >> 4;
            uint16_t* row = grid + x + z * 16 + y * 256;
            int maxw = MIN(15, 16 - (dir < 4 ? x : z));
            int maxh = dir < 2 ? MIN(15, 16 - z) : 4 - y;
            int w = 1, h = 1;
            for (; w < maxw; w++) {
                int entry = row[w * us];
                if (!entry || !same_surface(f, &m->f[entry - 1], dir))
                    break;
            }
            for (; h < maxh; h++) {
                int u = 0;
                for (; u < w; u++) {
                    int entry = row[h * vs + u * us];
                    if (!entry || !same_surface(f, &m->f[entry - 1], dir))
                        break;
                }
                if (u != w)
                    break;
            }
            for (int v = 0; v < h; v++)
                for (int u = (v == 0); u < w; u++) {
                    uint16_t* cell = row + v * vs + u * us;
                    m->f[*cell - 1].dir = 255;
                    *cell = 0;
                }
            if (dir < 4)
                f->width = w * 16;
            else
                f->depth = w * 16;
            if (dir < 2)
                f->depth = h * 16;
            else
                f->height = h * 16;
        }
    }
    int n = 0;
    for (int i = 0; i < m->n; i++)
        if (m->f[i].dir != 255)
            m->f[n++] = m->f[i];
    m->n = n;
}
static int opq(int id) { return T_opaque[id] || ((id == LEAVES) && T_fastleaves); }
/* Palette entries can outlive the last block using them. This conservative
 * check only skips a section when every possible block is a full opaque cube. */
static int solid_section(int s) {
    const uint8_t* e = L.blocks.enc[s];
    if (!e)
        return T_opaque[L.blocks.uni[s]];
    if (e[0] == L.blocks.maxbits)
        return 0;
    for (int i = 0; i < e[1]; i++)
        if (!T_opaque[e[2 + i]])
            return 0;
    return 1;
}
static int buried_section(int s) {
    int cx = (s >> 5) & 15, cz = s >> 9, sy = s & 31;
    return cx > 0 && cx < 15 && cz > 0 && cz < 15 && sy < 31 && solid_section(s) &&
           solid_section(s + 1) && (!sy || solid_section(s - 1)) && solid_section(s - 32) &&
           solid_section(s + 32) && solid_section(s - 512) && solid_section(s + 512);
}
/* Face order also defines the atlas orientation and the placement side. */
static const int8_t normal[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                    {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
static const uint8_t face_shade[] = {128, 255, 204, 204, 153, 153};
static const int8_t mesh_step[6] = {-1, 1, -MESH_Z, MESH_Z, -MESH_X, MESH_X};
static void build_sec(int s) {
    Mesh* m = &MESH[s];
    m->n = 0;
    if ((!L.blocks.enc[s] && L.blocks.uni[s] == AIR) || buried_section(s))
        return;
    int ch = s >> 5, cx = ch & 15, cz = ch >> 4, sy = s & 31;
    int x0 = cx * 16, y0 = sy * 4, z0 = cz * 16;
    MeshCells cells;
    world_mesh_cells(s, &cells);
    const uint8_t* blocks = cells.blocks + MESH_FIRST;
    for (int y = y0; y < y0 + 4; y++)
        for (int z = z0; z < z0 + 16; z++)
            for (int x = x0; x < x0 + 16; x++) {
                int cell = ((x - x0) << 6) | ((z - z0) << 2) | (y - y0);
                const uint8_t* at = blocks + (x - x0) * MESH_X + (z - z0) * MESH_Z + (y - y0);
                int id = at[0];
                if (!id)
                    continue;
                int d = cells.data[cell];
                int lx = (x - x0) * 16, ly = (y - y0) * 16, lz = (z - z0) * 16;
                int tint = T_tint[id];
                int shp = T_shape[id];
                if (shp == SH_CUBE) {
                    for (int f = 0; f < 6; f++) {
                        int nx = x + normal[f][0], ny = y + normal[f][1], nz = z + normal[f][2];
                        if (ny < 0)
                            continue;
                        int nb = at[mesh_step[f]];
                        if (opq(nb))
                            continue;
                        if (nb == id && !T_opaque[id])
                            continue;
                        int tile = tile_tex(id, f, d);
                        if (id == GRASS && f >= 2) {
                            if (at[1] == SNOWLAYER)
                                tile = 68;
                        }
                        int light = wlightcode(nx, ny, nz);
                        int shade = face_shade[f];
                        int tt = tint;
                        if (id == GRASS)
                            tt = (f == 1) ? T_GRASS : T_NONE;
                        emit(m, opq(id) ? f + 8 : f, lx, ly, lz, lx + 16, ly + 16, lz + 16, tile,
                             light, shade, tt);
                    }
                } else if (shp == SH_CROSS || shp == SH_CROPS) {
                    int tile = tile_tex(id, 0, d);
                    int light = wlightcode(x, y, z);
                    for (int k = 0; k < 2; k++)
                        emit(m, 6 + k, lx + 1, ly, lz + 1, lx + 15, ly + 16, lz + 15, tile, light,
                             255, tint);
                } else if (shp == SH_LIQ) {
                    int tile = tile_tex(id, 1, d);
                    int light = wlightcode(x, y, z);
                    int above = at[1];
                    int h = (above == id) ? 16 : 14;
                    int tt = (id == WATER || id == STILLWATER) ? T_WATER : T_NONE;
                    if (above != id)
                        emit(m, 1 + 8, lx, ly, lz, lx + 16, ly + h, lz + 16, tile, light, 255, tt);
                    for (int f = 0; f < 6; f++) {
                        if (f == 1)
                            continue;
                        int nb = at[mesh_step[f]];
                        if (opq(nb) || nb == id)
                            continue;
                        emit(m, f, lx, ly, lz, lx + 16, ly + h, lz + 16, tile, light, face_shade[f],
                             tt);
                    }
                } else if (shp == SH_SLAB || shp == SH_SNOW) {
                    int y1 = shp == SH_SNOW ? 2 * ((d & 7) + 1) : (d & 8) ? 16 : 8;
                    int yb = shp == SH_SLAB && (d & 8) ? 8 : 0;
                    for (int f = 0; f < 6; f++) {
                        int nx = x + normal[f][0], ny = y + normal[f][1], nz = z + normal[f][2];
                        int nb = at[mesh_step[f]];
                        if ((f >= 2 || (f == 0 && !yb) || (f == 1 && y1 == 16)) && opq(nb))
                            continue;
                        if (f >= 2 && nb == id && wdata(nx, ny, nz) == d)
                            continue;
                        int light = wlightcode(x, f == 1 ? y + 1 : y, z);
                        emit(m, f < 2 ? f + 8 : f, lx, ly + yb, lz, lx + 16, ly + y1, lz + 16,
                             tile_tex(id, f, d), light, face_shade[f], tint);
                    }
                } else if (shp == SH_TORCH) {
                    int tile = tile_tex(id, 0, d);
                    int light = 0xFF;
                    for (int k = 0; k < 2; k++)
                        emit(m, 6 + k, lx + 6, ly, lz + 6, lx + 10, ly + 12, lz + 10, tile, light,
                             255, T_NONE);
                } else {
                    /* generic box shapes: use collision boxes */
                    fx bb[18];
                    int nb = tile_boxes(id, d, x, y, z, bb);
                    for (int b = 0; b < nb; b++) {
                        fx* p = bb + b * 6;
                        int bx0 = FXINT((p[0] - FXI(x)) * 16), by0 = FXINT((p[1] - FXI(y)) * 16),
                            bz0 = FXINT((p[2] - FXI(z)) * 16);
                        int bx1 = FXINT((p[3] - FXI(x)) * 16), by1 = FXINT((p[4] - FXI(y)) * 16),
                            bz1 = FXINT((p[5] - FXI(z)) * 16);
                        for (int f = 0; f < 6; f++) {
                            int tile = tile_tex(id, f, d);
                            emit(m, f, lx + bx0, ly + by0, lz + bz0, lx + bx1, ly + by1, lz + bz1,
                                 tile, wlightcode(x, y, z), face_shade[f], tint);
                        }
                    }
                }
            }
    if (m->n)
        merge_faces(m);
}
/* ---- rasterizer ---- */
typedef struct {
    int x, y, iz, uz, vz;
} PV;
static uint16_t fogc565;
static uint8_t fogtab[80];
static int fogdist;
static const uint16_t* curtex;
static int curtw, curth;
static int curb;
static uint16_t tintR, tintG, tintB;
static int waterpass;

/* Normalize with CLZ and interpolate the reciprocal mantissa. Projection
 * retains eight more fractional bits than perspective texture sampling. */
static uint32_t inv_mantissa[1025], inv_extent[513];
static uint16_t mip1[128 * 128], mip2[64 * 64], mip3[32 * 32];
static const uint16_t* const terrain_mips[] = {TEX_TERRAIN, mip1, mip2, mip3};
static uint8_t opaque_tile[256];
static int terrain_tile = -1;

static void downsample(const uint16_t* src, uint16_t* dst, int width) {
    for (int y = 0; y < width; y += 2)
        for (int x = 0; x < width; x += 2) {
            unsigned r = 0, g = 0, b = 0, count = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    uint16_t c = src[(y + j) * width + x + i];
                    if (c != TEXKEY) {
                        r += c >> 11;
                        g += (c >> 5) & 63;
                        b += c & 31;
                        count++;
                    }
                }
            *dst++ = count < 2 ? TEXKEY : ((r / count) << 11) | ((g / count) << 5) | (b / count);
        }
}
static void init_raster(void) {
    if (inv_extent[1])
        return;
    for (unsigned i = 0; i <= 1024; i++)
        inv_mantissa[i] = (UINT64_C(1) << 40) / (1024 + i);
    for (unsigned i = 1; i <= 512; i++)
        inv_extent[i] = (1u << 24) / i;
    downsample(TEX_TERRAIN, mip1, 256);
    downsample(mip1, mip2, 128);
    downsample(mip2, mip3, 64);
    memset(opaque_tile, 1, sizeof(opaque_tile));
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
            if (TEX_TERRAIN[y * 256 + x] == TEXKEY)
                opaque_tile[(y & 0xf0) + (x >> 4)] = 0;
}
static inline uint32_t inverse_power_of_two(uint32_t n, unsigned power) {
    unsigned leading = __builtin_clz(n);
    unsigned mantissa = n << leading;
    unsigned i = (mantissa >> 21) - 1024;
    unsigned fraction = (mantissa >> 13) & 255;
    unsigned hi = inv_mantissa[i];
    unsigned value = hi - (((hi - inv_mantissa[i + 1]) * fraction) >> 8);
    return value >> (61 - power - leading);
}
static inline uint32_t inv32(uint32_t n) { return inverse_power_of_two(n, 32); }
static inline uint32_t inv24(unsigned n) { return n <= 512 ? inv_extent[n] : inv32(n) >> 8; }
static inline int interp(int a, int delta, int t) { return a + (int)(((int64_t)delta * t) >> 16); }
typedef struct {
    int u, v, z;
} Sample;
static inline Sample span_sample(PV a, PV b, int t) {
    int iz = MAX(4, interp(a.iz, b.iz - a.iz, t));
    uint32_t depth = inv32(iz);
    int uz = interp(a.uz, b.uz - a.uz, t), vz = interp(a.vz, b.vz - a.vz, t);
    return (Sample){(int)((int64_t)uz * depth >> 24), (int)((int64_t)vz * depth >> 24),
                    (int)(depth >> 8)};
}
/* Lit tiles are shared by span segments and neighboring faces. Quantizing fog
 * to 32 levels bounds cache churn; close textures retain their original detail. */
typedef struct {
    uint32_t key;
    uint16_t sky;
    uint8_t solid;
    uint8_t next_way;
    uint16_t* texels;
} LitTile;
/* Keep a separate three-way cache per mip level. A distant two-texel
 * tile cannot evict a near sixteen-texel tile. Size each backing store to
 * its actual mip footprint so the four caches fit in about 68 KiB. */
enum { LIT_WAYS = 3, LIT_SETS = 32, LIT_SLOTS = LIT_SETS * LIT_WAYS };
static LitTile lit_tiles[4][LIT_SETS][LIT_WAYS];
static uint16_t lit_texels[LIT_SLOTS * (256 + 64 + 16 + 4)];
static const unsigned mip_offsets[] = {0, 256, 256 + 64, 256 + 64 + 16};
static unsigned terrain_material;
static uint16_t lit_color(uint16_t c, int rm, int gm, int bm, int rb, int gb, int bb) {
    int r = ((c >> 11) * rm + rb) >> 8;
    int g = (((c >> 5) & 63) * gm + gb) >> 8;
    int b = ((c & 31) * bm + bb) >> 8;
    return (r << 11) | (g << 5) | b;
}
static const LitTile* terrain_texture(int level, int fog) {
    fog = MIN(255, (fog + 4) & ~7);
    unsigned key = 1 + (terrain_material | ((unsigned)fog << 18) | ((unsigned)level << 26));
    unsigned bucket = (key * 2654435761u) >> 27;
    LitTile* set = lit_tiles[level][bucket];
    for (int i = 0; i < LIT_WAYS; i++) {
        if (set[i].key == key && (!fog || set[i].sky == fogc565))
            return &set[i];
    }
    unsigned way = set->next_way;
    set->next_way = way + 1 == LIT_WAYS ? 0 : way + 1;
    LitTile* tile = &set[way];
    unsigned slot = bucket * LIT_WAYS + way;
    tile->texels = lit_texels + LIT_SLOTS * mip_offsets[level] + (slot << (8 - 2 * level));
    tile->key = key;
    tile->sky = fogc565;
    tile->solid = 1;
    int size = 16 >> level, stride = 256 >> level;
    const uint16_t* src =
            terrain_mips[level] + ((terrain_tile >> 4) * stride + (terrain_tile & 15)) * size;
    int br = (256 - fog) * curb >> 8;
    int rm = br * tintR >> 8, gm = br * tintG >> 8, bm = br * tintB >> 8;
    int rb = (fogc565 >> 11) * fog, gb = ((fogc565 >> 5) & 63) * fog, bb = (fogc565 & 31) * fog;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            uint16_t c = src[y * stride + x];
            if (c == TEXKEY)
                tile->solid = 0;
            else
                c = lit_color(c, rm, gm, bm, rb, gb, bb);
            tile->texels[y * size + x] = c;
        }
    return tile;
}
static inline uint16_t water_blend(uint16_t src, uint16_t dst) {
    int rb = ((src & 0xf81f) * 23 + (dst & 0xf81f) * 9) >> 5;
    int green = ((src & 0x07e0) * 23 + (dst & 0x07e0) * 9) >> 5;
    return (rb & 0xf81f) | (green & 0x07e0);
}
/* Projected positions carry four fractional bits. Sample at pixel centers,
 * applying the same half-open coverage rule to every face. */
static inline int first_pixel(int pos) { return (pos + 7) >> 4; }
static void span(int y, PV left, PV right, int x, int end) {
    unsigned step = inv24(right.x - left.x);
    unsigned t = (x * 16 + 8 - left.x) * step;
    uint16_t *pixels = FB + y * RW, *depth = ZB + y * RW;
    Sample a = span_sample(left, right, t >> 8);
    while (x < end) {
        int count = MIN(16, end - x);
        int du = 0, dv = 0, dz = 0;
        Sample b = a;
        if (count > 1) {
            /* Last endpoint can lie just outside the face on a short span.
             * Interpolate only between covered sample centers in that case. */
            int distance = x + count < end ? count : count - 1;
            t += distance * 16 * step;
            b = span_sample(left, right, t >> 8);
            int inv = inv_extent[distance] >> 8;
            du = interp(0, b.u - a.u, inv);
            dv = interp(0, b.v - a.v, inv);
            dz = interp(0, b.z - a.z, inv);
        }
        int u = a.u, v = a.v, z = a.z;
        int fog = fogtab[MIN(z >> 8, fogdist - 1)];
        int last = x + count;
        if (terrain_tile >= 0) {
            int level = (z > RW * 16) + (z > RW * 32) + (z > RW * 64);
            const LitTile* tile = terrain_texture(level, fog);
            int size = 16 >> level, us = 8 + level, vs = us - (4 - level);
            int xs = size - 1, ys = size * xs;
            if (tile->solid && !waterpass) {
                for (; x < last; x++, u += du, v += dv, z += dz) {
                    if (z < depth[x]) {
                        pixels[x] = tile->texels[((v >> vs) & ys) | ((u >> us) & xs)];
                        depth[x] = z;
                    }
                }
            } else {
                for (; x < last; x++, u += du, v += dv, z += dz) {
                    if (z >= depth[x])
                        continue;
                    uint16_t c = tile->texels[((v >> vs) & ys) | ((u >> us) & xs)];
                    if (c == TEXKEY)
                        continue;
                    pixels[x] = waterpass ? water_blend(c, pixels[x]) : c;
                    depth[x] = z;
                }
            }
        } else {
            int br = ((256 - fog) * curb) >> 8;
            int rb = (fogc565 >> 11) * fog, gb = ((fogc565 >> 5) & 63) * fog,
                bb = (fogc565 & 31) * fog;
            for (; x < last; x++, u += du, v += dv, z += dz) {
                if (z >= depth[x])
                    continue;
                int tx = iclamp(u >> 8, 0, curtw - 1), ty = iclamp(v >> 8, 0, curth - 1);
                uint16_t c = curtex[ty * curtw + tx];
                if (c == TEXKEY)
                    continue;
                pixels[x] = lit_color(c, br, br, br, rb, gb, bb);
                depth[x] = z;
            }
        }
        a = b;
    }
}
static const LitTile* affine_tile;
static int affine_level, affine_fog, affine_face;
static void affine_span(int y, PV left, PV right, int x, int end) {
    if (!affine_tile)
        affine_tile = terrain_texture(affine_level, affine_fog);
    unsigned inv = inv24(right.x - left.x);
    int t = ((x * 16 + 8 - left.x) * inv) >> 8;
    int au = right.uz - left.uz, av = right.vz - left.vz, az = right.iz - left.iz;
    int u = interp(left.uz, au, t), v = interp(left.vz, av, t), z = interp(left.iz, az, t);
    /* iz carries linear camera depth in Q16 for this path. */
    int du = (int)((int64_t)au * inv >> 20), dv = (int)((int64_t)av * inv >> 20);
    int dz = (int)((int64_t)az * inv >> 20);
    uint16_t *pixels = FB + y * RW, *depth = ZB + y * RW;
    int size = 16 >> affine_level, us = 8 + affine_level, vs = us - (4 - affine_level);
    int xs = size - 1, ys = size * xs;
    if (affine_tile->solid && !waterpass) {
        for (; x < end; x++, u += du, v += dv, z += dz)
            if ((z >> 8) < depth[x]) {
                pixels[x] = affine_tile->texels[((v >> vs) & ys) | ((u >> us) & xs)];
                depth[x] = z >> 8;
            }
    } else {
        for (; x < end; x++, u += du, v += dv, z += dz) {
            if ((z >> 8) >= depth[x])
                continue;
            uint16_t c = affine_tile->texels[((v >> vs) & ys) | ((u >> us) & xs)];
            if (c != TEXKEY) {
                pixels[x] = waterpass ? water_blend(c, pixels[x]) : c;
                depth[x] = z >> 8;
            }
        }
    }
}
typedef struct {
    PV a, delta;
    int next, end;
    unsigned t, step;
} Edge;
static void next_edge(Edge* edge, const PV* p, int n, int dir, int y) {
    PV a, b;
    int k = edge->next;
    do {
        a = p[k];
        k += dir;
        if (k == n)
            k = 0;
        if (k < 0)
            k = n - 1;
        b = p[k];
        edge->end = first_pixel(b.y);
    } while (edge->end <= y);
    edge->a = a;
    edge->next = k;
    edge->delta = (PV){b.x - a.x, 0, b.iz - a.iz, b.uz - a.uz, b.vz - a.vz};
    /* Long edges clipped by the near plane can start thousands of pixels
     * offscreen. Keep the full reciprocal precision for their X coverage. */
    unsigned height = b.y - a.y;
    unsigned step = height <= 512 ? inv_extent[height] << 8 : inv32(height);
    edge->t = (y * 16 + 8 - a.y) * step;
    edge->step = 16 * step;
}
static inline int advance_edge_x(Edge* e, unsigned fraction) {
    e->t += e->step;
    return e->a.x + (int)(((int64_t)e->delta.x * fraction) >> 32);
}
static inline PV edge_point(Edge* e, int x, unsigned fraction) {
    int t = fraction >> 16;
    return (PV){x, 0, interp(e->a.iz, e->delta.iz, t), interp(e->a.uz, e->delta.uz, t),
                interp(e->a.vz, e->delta.vz, t)};
}
/* All faces are convex, including after near clipping. Walk both boundary
 * chains once; a block face needs one perspective span per row. */
static void polygon(const PV* p, int n, int closest) {
    int top = 0, bottom = p[0].y, xmin = p[0].x, xmax = xmin;
    for (int i = 1; i < n; i++) {
        if (p[i].y < p[top].y)
            top = i;
        bottom = MAX(bottom, p[i].y);
        xmin = MIN(xmin, p[i].x);
        xmax = MAX(xmax, p[i].x);
    }
    if (xmax < 8 || xmin > RW * 16 - 8)
        return;
    int first = MAX(0, first_pixel(p[top].y)), end = MIN(RH, first_pixel(bottom));
    Edge a = {.next = top, .end = first}, b = a;
    for (int y = first; y < end; y++) {
        if (y == a.end)
            next_edge(&a, p, n, 1, y);
        if (y == b.end)
            next_edge(&b, p, n, -1, y);
        unsigned at = a.t, bt = b.t;
        int ax = advance_edge_x(&a, at), bx = advance_edge_x(&b, bt);
        int x = MAX(0, first_pixel(MIN(ax, bx))), endx = MIN(RW, first_pixel(MAX(ax, bx)));
        if (x >= endx)
            continue;
        /* A narrow face often misses all sample centers, or falls behind a
         * nearer surface even inside a partially covered depth tile. Delay
         * depth and UV interpolation until the row can affect a pixel. */
        if (closest > 0 && endx - x <= 24) {
            const uint16_t* row = ZB + y * RW;
            int i = x;
            while (i < endx && row[i] < closest)
                ++i;
            if (i == endx)
                continue;
        }
        PV l = edge_point(&a, ax, at), r = edge_point(&b, bx, bt);
        if (l.x > r.x) {
            PV swap = l;
            l = r;
            r = swap;
        }
        if (affine_face && terrain_tile >= 0)
            affine_span(y, l, r, x, endx);
        else
            span(y, l, r, x, endx);
    }
}

/* A long merged edge can meet several shorter ones. After rounding to the
 * 1/16-pixel screen grid the intermediate vertices need not be collinear.
 * Extend each opaque edge outward by a fraction of a pixel. Bevel the joins
 * and retain each corner's UV and depth so the depth test resolves overlaps. */
static void solid_polygon(const PV* p, int n, int closest) {
    PV expanded[16];
    int dx[8], dy[8], count = 0;
    int64_t area = 0;
    for (int i = 0, prev = n - 1; i < n; prev = i++) {
        area += (int64_t)p[prev].x * p[i].y - (int64_t)p[prev].y * p[i].x;
        dx[i] = (p[i].y > p[prev].y) - (p[i].y < p[prev].y);
        dy[i] = (p[i].x < p[prev].x) - (p[i].x > p[prev].x);
    }
    if (!area)
        return;
    int guard = area > 0 ? 2 : -2;
    for (int i = 0; i < n; i++) {
        int next = (i + 1 == n) ? 0 : i + 1;
        PV corner = p[i];
        corner.x += guard * dx[i];
        corner.y += guard * dy[i];
        expanded[count++] = corner;
        if (dx[i] != dx[next] || dy[i] != dy[next]) {
            corner.x = p[i].x + guard * dx[next];
            corner.y = p[i].y + guard * dy[next];
            expanded[count++] = corner;
        }
    }
    polygon(expanded, count, closest);
}
static PV project(fx vx, fx vy, fx vz, int uq8, int vq8) {
    PV p;
    uint32_t inv_z = inverse_power_of_two(vz, 40);
    p.iz = inv_z >> 8;
    fx scale = (int64_t)inv_z * FOCAL >> 24;
    p.x = RW * 8 + (int)(((int64_t)vx * scale) >> 28);
    p.y = RH * 8 - (int)(((int64_t)vy * scale) >> 28);
    p.uz = (int)(((int64_t)uq8 * p.iz) >> 8);
    p.vz = (int)(((int64_t)vq8 * p.iz) >> 8);
    return p;
}
/* Unclipped terrain UVs are integer texels. Multiplying before conversion
 * to Q8 lets ARM use a single 32-bit multiply for each projected coordinate. */
static inline PV project_texel(fx vx, fx vy, fx vz, int u, int v) {
    PV p = project(vx, vy, vz, 0, 0);
    p.uz = u * p.iz;
    p.vz = v * p.iz;
    return p;
}
static fx viewx(fx dx, fx dy, fx dz) { return fmul(dx, cyaw) - fmul(dz, syaw); }
static fx viewz(fx dx, fx dy, fx dz) {
    fx t = fmul(dx, syaw) + fmul(dz, cyaw);
    return fmul(t, cpit) - fmul(dy, spit);
}
static fx viewy(fx dx, fx dy, fx dz) {
    fx t = fmul(dx, syaw) + fmul(dz, cyaw);
    return fmul(dy, cpit) + fmul(t, spit);
}

typedef struct {
    fx x, y, z;
} View;
static View x_axis[257], z_axis[257], y_axis[73], origin;
static fx eye_in_section[3];
static const fx slope_x = FX(0.7002);
static const fx slope_y = FX(0.7002 * 4 / 3);
static View section_radius, camera_block_origin;

static View camera_view(fx dx, fx dy, fx dz) {
    return (View){viewx(dx, dy, dz), viewy(dx, dy, dz), viewz(dx, dy, dz)};
}
static void axis_offsets(View* offsets, int max, View unit) {
    for (int i = 0; i <= max; i++)
        offsets[i] = (View){(unit.x * i) >> 4, (unit.y * i) >> 4, (unit.z * i) >> 4};
}
static void camera_axes(void) {
    camera_block_origin = camera_view(FXI(FXINT(g_camx)) - g_camx, FXI(FXINT(g_camy)) - g_camy,
                                      FXI(FXINT(g_camz)) - g_camz);
    axis_offsets(x_axis, 256, camera_view(FX(1), 0, 0));
    axis_offsets(z_axis, 256, camera_view(0, 0, FX(1)));
    axis_offsets(y_axis, 72, camera_view(0, FX(1), 0));
    /* Project the three section half-extents onto each camera axis. */
    View x = x_axis[128], y = y_axis[40], z = z_axis[128];
    section_radius =
            (View){abs(x.x) + abs(y.x) + abs(z.x) + 64, abs(x.y) + abs(y.y) + abs(z.y) + 64,
                   abs(x.z) + abs(y.z) + abs(z.z) + 64};
}
static inline View add_view(View a, View b) { return (View){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline View sub_view(View a, View b) { return (View){a.x - b.x, a.y - b.y, a.z - b.z}; }

static View section_origin(int x, int y, int z) {
    /* All sections must project a shared corner from exactly the same fixed-
     * point basis. Rotating each section separately compounds rounding error. */
    x -= FXINT(g_camx);
    y -= FXINT(g_camy);
    z -= FXINT(g_camz);
    View a = x_axis[16], b = y_axis[16], c = z_axis[16], v = camera_block_origin;
    return (View){v.x + x * a.x + y * b.x + z * c.x, v.y + x * a.y + y * b.y + z * c.y,
                  v.z + x * a.z + y * b.z + z * c.z};
}
/* A block face is a parallelogram in camera space. Build its two edge
 * vectors directly from per-axis offsets and use tile-local, repeating UVs. */
static void face_corners(const Face* f, View p[4], int u[4], int v[4]) {
    int x = f->x, y = f->y, z = f->z;
    int x1 = x + f->width, y1 = y + f->height, z1 = z + f->depth;
    int u0, u1, v0, v1;
    View h, up;
    if (f->dir < 2) {
        h = sub_view(x_axis[x1], x_axis[x]);
        up = sub_view(z_axis[z1], z_axis[z]);
        if (f->dir == 1)
            y = y1;
        u0 = x & 15;
        u1 = u0 + f->width;
        v0 = z & 15;
        v1 = v0 + f->depth;
    } else {
        up = sub_view(y_axis[y1], y_axis[y]);
        v0 = MAX(16 - (y & 15), f->height);
        v1 = v0 - f->height;
        if (f->dir < 4) {
            h = sub_view(x_axis[x1], x_axis[x]);
            if (f->dir == 2) {
                u0 = MAX(16 - (x & 15), f->width);
                u1 = u0 - f->width;
            } else {
                z = z1;
                u0 = x & 15;
                u1 = u0 + f->width;
            }
        } else if (f->dir < 6) {
            h = sub_view(z_axis[z1], z_axis[z]);
            if (f->dir == 5) {
                x = x1;
                u0 = MAX(16 - (z & 15), f->depth);
                u1 = u0 - f->depth;
            } else {
                u0 = z & 15;
                u1 = u0 + f->depth;
            }
        } else {
            h = sub_view(x_axis[x1], x_axis[x]);
            if (f->dir == 6)
                h = add_view(h, sub_view(z_axis[z1], z_axis[z]));
            else {
                h = add_view(h, sub_view(z_axis[z], z_axis[z1]));
                z = z1;
            }
            u0 = f->width == 4 ? 6 : 0;
            u1 = f->width == 4 ? 10 : 16;
            v0 = 16;
            v1 = f->width == 4 ? 4 : 0;
        }
    }
    p[0] = add_view(add_view(origin, x_axis[x]), add_view(y_axis[y], z_axis[z]));
    p[1] = add_view(p[0], h);
    p[2] = add_view(p[1], up);
    p[3] = add_view(p[0], up);
    u[0] = u[3] = u0;
    u[1] = u[2] = u1;
    v[0] = v[1] = v0;
    v[2] = v[3] = v1;
}
/* Depth only decreases as a frame is drawn. The greatest depth previously
 * seen in a 4x4 tile still proves occlusion when it is closer than the whole
 * candidate. A single sky or cutout sample keeps that tile visible. */
enum { DEPTH_TILE = 4 };
typedef struct {
    uint16_t epoch, farthest;
} DepthTile;
static DepthTile depth_tiles[DISPLAY_W * DISPLAY_H / (DEPTH_TILE * DEPTH_TILE)];
static unsigned depth_epoch, frame_epoch;

static int hidden_rect(int xmin, int xmax, int ymin, int ymax, fx near, int limit) {
    /* Include the two-subpixel bevel from solid_polygon. All three supported
     * render sizes are multiples of four, so the final tile is complete. */
    int x0 = MAX(0, first_pixel(xmin - 2)), x1 = MIN(RW, first_pixel(xmax + 2));
    int y0 = MAX(0, first_pixel(ymin - 2)), y1 = MIN(RH, first_pixel(ymax + 2));
    if (x0 >= x1 || y0 >= y1)
        return 1;
    /* Scanning the entire buffer for a near-screen-sized polygon costs more
     * than drawing it. Leave a block of margin for fixed-point depth rounding. */
    if (x1 - x0 > limit || y1 - y0 > limit || near <= FX(1))
        return 0;
    unsigned closest = (near - FX(1)) >> 8;
    for (int ty = y0 / DEPTH_TILE; ty <= (y1 - 1) / DEPTH_TILE; ty++) {
        for (int tx = x0 / DEPTH_TILE; tx <= (x1 - 1) / DEPTH_TILE; tx++) {
            DepthTile* tile = &depth_tiles[ty * (RW / DEPTH_TILE) + tx];
            if (tile->epoch >= frame_epoch) {
                if (tile->farthest < closest)
                    continue;
                if (tile->epoch == depth_epoch)
                    return 0;
            }
            tile->epoch = depth_epoch;
            const uint16_t* first = ZB + (ty * RW + tx) * DEPTH_TILE;
            if (*first >= closest) {
                tile->farthest = UINT16_MAX;
                return 0;
            }
            unsigned farthest = 0;
            for (int y = 0; y < DEPTH_TILE; y++) {
                const uint16_t* row = first + y * RW;
                for (int x = 0; x < DEPTH_TILE; x++)
                    farthest = MAX(farthest, row[x]);
            }
            tile->farthest = farthest;
            if (farthest >= closest)
                return 0;
        }
    }
    return 1;
}
static int hidden_face(const PV* p, int n, fx near) {
    int xmin = p[0].x, xmax = xmin, ymin = p[0].y, ymax = ymin;
    for (int i = 1; i < n; i++) {
        xmin = MIN(xmin, p[i].x);
        xmax = MAX(xmax, p[i].x);
        ymin = MIN(ymin, p[i].y);
        ymax = MAX(ymax, p[i].y);
    }
    return hidden_rect(xmin, xmax, ymin, ymax, near, 24);
}
static void draw_face(const Face* f) {
    if (f->dir < 6) {
        int axis = f->dir >> 1;
        int plane = axis == 0 ? f->y : axis == 1 ? f->z : f->x;
        if (f->dir & 1) {
            plane += axis == 0 ? f->height : axis == 1 ? f->depth : f->width;
            if (eye_in_section[axis] < plane * 4096)
                return;
        } else if (eye_in_section[axis] > plane * 4096)
            return;
    }
    View vertices[4];
    int u[4], v[4];
    face_corners(f, vertices, u, v);
    fx near = MIN(MIN(vertices[0].z, vertices[1].z), MIN(vertices[2].z, vertices[3].z));
    fx far = MAX(MAX(vertices[0].z, vertices[1].z), MAX(vertices[2].z, vertices[3].z));
    int behind = near < FX(0.1);
    if (far < FX(0.1))
        return;
    fx sx = fmul(far, slope_x) + 64, sy = fmul(far, slope_y) + 64;
    if (MIN(MIN(vertices[0].x, vertices[1].x), MIN(vertices[2].x, vertices[3].x)) > sx ||
        MAX(MAX(vertices[0].x, vertices[1].x), MAX(vertices[2].x, vertices[3].x)) < -sx ||
        MIN(MIN(vertices[0].y, vertices[1].y), MIN(vertices[2].y, vertices[3].y)) > sy ||
        MAX(MAX(vertices[0].y, vertices[1].y), MAX(vertices[2].y, vertices[3].y)) < -sy)
        return;
    /* near clip */
    PV pv[8];
    int np = 0;
    int extent = MAX(f->width, MAX(f->height, f->depth));
    /* Perspective interpolation of a segment departs from linear UV by at
     * most roughly one quarter of its UV range times the relative depth
     * change. Restrict the affine path to less than half a texture pixel. */
    int affine = !behind && (int64_t)(far - near) * extent <= (int64_t)near * 2;
    if (affine) {
        for (int i = 0; i < 4; i++) {
            PV p = project(vertices[i].x, vertices[i].y, vertices[i].z, 0, 0);
            p.iz = vertices[i].z;
            p.uz = u[i] << 8;
            p.vz = v[i] << 8;
            pv[np++] = p;
        }
    } else if (!behind) {
        for (int i = 0; i < 4; i++)
            pv[np++] = project_texel(vertices[i].x, vertices[i].y, vertices[i].z, u[i], v[i]);
    } else {
        for (int i = 0; i < 4; i++) {
            int j = (i + 1) % 4;
            int ini = vertices[i].z >= FX(0.1), inj = vertices[j].z >= FX(0.1);
            if (ini)
                pv[np++] = project_texel(vertices[i].x, vertices[i].y, vertices[i].z, u[i], v[i]);
            if (ini != inj) {
                /* Clip shared edges from the same endpoint in both faces. */
                int from = ini ? j : i, to = ini ? i : j;
                fx t = fdiv(FX(0.1) - vertices[from].z, vertices[to].z - vertices[from].z);
                fx cx = vertices[from].x + fmul(vertices[to].x - vertices[from].x, t),
                   cyy = vertices[from].y + fmul(vertices[to].y - vertices[from].y, t);
                int cu = (u[from] << 8) + ((u[to] - u[from]) * t >> 8);
                int cv = (v[from] << 8) + ((v[to] - v[from]) * t >> 8);
                pv[np++] = project(cx, cyy, FX(0.1), cu, cv);
            }
        }
    }
    if (np < 3)
        return;
    if (hidden_face(pv, np, near))
        return;
    /* face brightness */
    int b = wbr(f->light);
    b = b * f->shade >> 8;
    curb = b;
    curtex = TEX_TERRAIN;
    curtw = curth = 256;
    tintR = tintG = tintB = 256;
    if (f->tint == T_GRASS) {
        tintG = 0x99;
        tintB = 0x33;
        tintR = 0x33;
    } else if (f->tint == T_FOLIAGE) {
        tintR = 0x48;
        tintG = 0xB5;
        tintB = 0x18;
    } else if (f->tint == T_WATER) {
        tintR = 0x30;
        tintG = 0x60;
        tintB = 0xFF;
    }
    waterpass = (f->tint == T_WATER);
    terrain_tile = f->tile;
    terrain_material = terrain_tile | (b << 8) | (f->tint << 16);
    affine_face = affine;
    affine_tile = NULL;
    if (affine) {
        int z = (near + far) >> 9;
        affine_level = (z > RW * 16) + (z > RW * 32) + (z > RW * 64);
        affine_fog = fogtab[MIN(z >> 8, fogdist - 1)];
    }
    /* Use the same conservative depth margin as the tile test. */
    int closest = (near - FX(1)) >> 8;
    if (f->dir < 6 && !waterpass && opaque_tile[f->tile] && (extent > 16 || behind))
        solid_polygon(pv, np, closest);
    else
        polygon(pv, np, closest);
    waterpass = 0;
}
/* ---- entity box rendering (mobs) ---- */
static void mob_draw_corners(fx corners[8][3], const uint16_t* tex, int u, int v,
                             int bw, int bh, int bd, int b) {
    /* faces: indices into corners (bit0=x,bit1=y,bit2=z) */
    static const int faces[6][4] = {{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 1, 3, 2},
                                    {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}};
    /* Standard ModelPart box unwrap: top/bottom and four side strips. */
    int uvrect[6][4] = {{u, v + bd, u + bd, v + bd + bh},
                        {u + bd + bw, v + bd, u + 2 * bd + bw, v + bd + bh},
                        {u + bd, v + bd, u + bd + bw, v + bd + bh},
                        {u + 2 * bd + bw, v + bd, u + 2 * bd + 2 * bw, v + bd + bh},
                        {u + bd + bw, v, u + bd + 2 * bw, v + bd},
                        {u + bd, v, u + bd + bw, v + bd}};
    if (tex == TEX_TERRAIN || tex == TEX_ITEMS)
        for (int f = 0; f < 6; f++) {
            uvrect[f][0] = u;
            uvrect[f][1] = v;
            uvrect[f][2] = u + 16;
            uvrect[f][3] = v + 16;
        }
    curtex = tex;
    curtw = tex == TEX_TERRAIN || tex == TEX_ITEMS ? 256 : 64;
    curth = curtw == 64 ? 32 : 256;
    curb = b;
    tintR = tintG = tintB = 256;
    waterpass = 0;
    for (int f = 0; f < 6; f++) {
        fx vx[4], vy[4], vz[4];
        int behind = 0;
        for (int i = 0; i < 4; i++) {
            fx* p = corners[faces[f][i]];
            fx px = p[0] - g_camx, py = p[1] - g_camy, pz = p[2] - g_camz;
            vx[i] = viewx(px, py, pz);
            vy[i] = viewy(px, py, pz);
            vz[i] = viewz(px, py, pz);
            if (vz[i] < FX(0.1))
                behind++;
        }
        if (behind)
            continue; /* skip clipped mob faces (cheap) */
        int uu[4] = {uvrect[f][0], uvrect[f][2], uvrect[f][2], uvrect[f][0]};
        int vv[4] = {uvrect[f][1], uvrect[f][1], uvrect[f][3], uvrect[f][3]};
        PV pv[4];
        for (int i = 0; i < 4; i++)
            pv[i] = project(vx[i], vy[i], vz[i], uu[i] << 8, vv[i] << 8);
        polygon(pv, 4, 0);
    }
}
static void mob_box(fx cx, fx cy, fx cz, fx yaw, fx w, fx h, fx d, fx ox, fx oy, fx oz,
                    const uint16_t* tex, int u, int v, int bw, int bh, int bd, int b) {
    /* Simple box around a world-space pivot (used by arrows and primed TNT). */
    fx sy = fsin(yaw), cy2 = fcos(yaw);
    fx corners[8][3];
    fx x0 = ox - w / 2, x1 = ox + w / 2, y0 = oy, y1 = oy + h, z0 = oz - d / 2, z1 = oz + d / 2;
    for (int i = 0; i < 8; i++) {
        fx lx = (i & 1) ? x1 : x0, ly = (i & 2) ? y1 : y0, lz = (i & 4) ? z1 : z0;
        fx rx = fmul(lx, cy2) + fmul(lz, sy), rz = -fmul(lx, sy) + fmul(lz, cy2);
        corners[i][0] = cx + rx;
        corners[i][1] = cy + ly;
        corners[i][2] = cz + rz;
    }
    mob_draw_corners(corners, tex, u, v, bw, bh, bd, b);
}

/* Draw one articulated ModelPart box. Coordinates, pivots and UVs match the
 * 64x32 Java ME mob models: 16 model pixels per world block, feet at y=24.
 * The part rotations run through the same fixed-point trig tables as movement. */
static void mob_part(fx x, fx y, fx z, fx yaw, const uint16_t* tex, int b,
                     int px, int py, int pz, int bx, int by, int bz,
                     int w, int h, int d, int u, int v, fx rx, fx ry, fx rz) {
    fx sx = fsin(rx), cx = fcos(rx), sy = fsin(ry), cy = fcos(ry), sz = fsin(rz), cz = fcos(rz);
    fx syaw = fsin(yaw), cyaw = fcos(yaw);
    fx corners[8][3];
    for (int i = 0; i < 8; i++) {
        fx lx = FXI(bx + ((i & 1) ? w : 0)) / 16;
        fx ly = -FXI(by + ((i & 2) ? h : 0)) / 16;
        fx lz = FXI(bz + ((i & 4) ? d : 0)) / 16;
        /* Model.render: Rz(-rz) * Ry(-ry) * Rx(-rx), in Y-up space. */
        fx y1 = fmul(ly, cx) + fmul(lz, sx);
        fx z1 = -fmul(ly, sx) + fmul(lz, cx);
        fx x2 = fmul(lx, cy) - fmul(z1, sy);
        fx z2 = fmul(lx, sy) + fmul(z1, cy);
        fx x3 = fmul(x2, cz) + fmul(y1, sz);
        fx y3 = -fmul(x2, sz) + fmul(y1, cz);
        fx local_x = FXI(px) / 16 + x3;
        fx local_y = FXI(24 - py) / 16 + y3;
        fx local_z = FXI(pz) / 16 + z2;
        corners[i][0] = x + fmul(local_x, cyaw) + fmul(local_z, syaw);
        corners[i][1] = y + local_y;
        corners[i][2] = z - fmul(local_x, syaw) + fmul(local_z, cyaw);
    }
    mob_draw_corners(corners, tex, u, v, w, h, d, b);
}
static const uint16_t* mob_tex(int type) {
    switch (type) {
        case E_PIG:
            return TEX_PIG;
        case E_COW:
            return TEX_COW;
        case E_SHEEP:
            return TEX_SHEEP;
        case E_CHICKEN:
            return TEX_CHICKEN;
        case E_ZOMBIE:
            return TEX_ZOMBIE;
        case E_SKELETON:
            return TEX_SKELETON;
        case E_CREEPER:
            return TEX_CREEPER;
        case E_SPIDER:
            return TEX_SPIDER;
        case E_PIGZOMBIE:
            return TEX_PIGZOMBIE;
    }
    return TEX_CHAR;
}
static void draw_mob(Ent* e) {
    fx x = e->ox + fmul(e->x - e->ox, FX(0.5)), y = e->oy + fmul(e->y - e->oy, FX(0.5)),
       z = e->oz + fmul(e->z - e->oz, FX(0.5));
    int b = BR[wlight(FXINT(x), FXINT(y + fmul(e->bh, FX(0.5))), FXINT(z))];
    const uint16_t* tex = mob_tex(e->type);
    fx dyaw = e->yaw - e->oyaw;
    if (dyaw > FX(180))
        dyaw -= FX(360);
    else if (dyaw < FX(-180))
        dyaw += FX(360);
    fx yaw = e->oyaw + fmul(dyaw, FX(0.5));
    fx model_yaw = FX(180) - yaw;
    fx walk = e->walkO + fmul(e->walk - e->walkO, FX(0.5));
    fx walk_speed = e->walkSpeedO + fmul(e->walkSpeed - e->walkSpeedO, FX(0.5));
    /* Java Model uses cos(walk * 0.6662) and a 1.4-radian limb swing. */
    fx phase = fmul(walk, FX(38.164));
    fx swing = fmul(fcos(phase), fmul(FX(1.4), walk_speed));
    fx neg_swing = -swing;
    const fx zero = 0;

    if (e->type == E_PIG) {
        mob_part(x, y, z, model_yaw, tex, b, 0, 12, -6, -4, -4, -8, 8, 8, 8, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 12, -6, -2, 0, -9, 4, 3, 1, 16, 16, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 11, 2, -5, -10, -7, 10, 16, 8, 28, 8, FX(90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -3, 18, 7, -2, 0, -2, 4, 6, 4, 0, 16, swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 3, 18, 7, -2, 0, -2, 4, 6, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -3, 18, -5, -2, 0, -2, 4, 6, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 3, 18, -5, -2, 0, -2, 4, 6, 4, 0, 16, swing, zero, zero);
    } else if (e->type == E_COW) {
        mob_part(x, y, z, model_yaw, tex, b, 0, 4, -8, -4, -4, -6, 8, 8, 6, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 4, -8, -5, -5, -4, 1, 3, 1, 22, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 4, -8, 4, -5, -4, 1, 3, 1, 22, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 5, 2, -6, -10, -7, 12, 18, 10, 18, 4, FX(90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 5, 2, -2, 2, -8, 4, 6, 1, 52, 0, FX(90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -4, 12, 7, -2, 0, -2, 4, 12, 4, 0, 16, swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 4, 12, 7, -2, 0, -2, 4, 12, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -4, 12, -6, -2, 0, -2, 4, 12, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 4, 12, -6, -2, 0, -2, 4, 12, 4, 0, 16, swing, zero, zero);
    } else if (e->type == E_SHEEP) {
        mob_part(x, y, z, model_yaw, tex, b, 0, 6, -8, -3, -4, -6, 6, 6, 8, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 5, 2, -4, -10, -7, 8, 16, 6, 28, 8, FX(90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -3, 12, 7, -2, 0, -2, 4, 12, 4, 0, 16, swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 3, 12, 7, -2, 0, -2, 4, 12, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -3, 12, -5, -2, 0, -2, 4, 12, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 3, 12, -5, -2, 0, -2, 4, 12, 4, 0, 16, swing, zero, zero);
    } else if (e->type == E_CHICKEN) {
        fx wing = 0;
        if (!e->onground)
            wing = fmul(FX(45), FX(1) + fsin(FXI((e->age % 20) * 18))) / 2;
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, -4, -2, -6, -2, 4, 6, 3, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, -4, -2, -4, -4, 4, 2, 2, 14, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, -4, -1, -2, -3, 2, 2, 2, 14, 4, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 16, 0, -3, -4, -3, 6, 8, 6, 0, 9, FX(90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -2, 19, 1, -1, 0, -3, 3, 5, 3, 26, 0, swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 1, 19, 1, -1, 0, -3, 3, 5, 3, 26, 0, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -4, 13, 0, 0, 0, -3, 1, 4, 6, 24, 13, zero, zero, wing);
        mob_part(x, y, z, model_yaw, tex, b, 4, 13, 0, -1, 0, -3, 1, 4, 6, 24, 13, zero, zero, -wing);
    } else if (e->type == E_CREEPER) {
        mob_part(x, y, z, model_yaw, tex, b, 0, 4, 0, -4, -8, -4, 8, 8, 8, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 4, 0, -4, 0, -2, 8, 12, 4, 16, 16, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -2, 16, 4, -2, 0, -2, 4, 6, 4, 0, 16, swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 2, 16, 4, -2, 0, -2, 4, 6, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -2, 16, -4, -2, 0, -2, 4, 6, 4, 0, 16, neg_swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 2, 16, -4, -2, 0, -2, 4, 6, 4, 0, 16, swing, zero, zero);
    } else if (e->type == E_SPIDER) {
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, -3, -4, -4, -8, 8, 8, 8, 32, 4, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, 0, -3, -3, -3, 6, 6, 6, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 15, 9, -5, -4, -6, 10, 8, 12, 0, 12, zero, zero, zero);
        for (int i = 0; i < 8; i++) {
            int left = (i & 1) == 0, row = i >> 1;
            fx spread = FXI(row == 0 ? -45 : (row == 1 ? -15 : (row == 2 ? 15 : 45)));
            fx phase_leg = fmul(walk, FX(76.328)) + FXI(row * 90 + (left ? 0 : 180));
            fx wiggle = fmul(fcos(phase_leg), fmul(FX(0.4), walk_speed));
            fx ry = (left ? spread : -spread) + wiggle;
            fx lift = FX(row == 0 || row == 3 ? 45 : 33.75);
            fx rz = left ? -lift : lift;
            int pz = 2 - row;
            if (left)
                mob_part(x, y, z, model_yaw, tex, b, -4, 15, pz, -15, -1, -1, 16, 2, 2, 18, 0, zero, ry, rz);
            else
                mob_part(x, y, z, model_yaw, tex, b, 4, 15, pz, -1, -1, -1, 16, 2, 2, 18, 0, zero, ry, rz);
        }
    } else { /* zombie, skeleton and pig zombie: articulated humanoid models */
        int limb = e->type == E_SKELETON ? 2 : 4;
        int o = limb / 2;
        mob_part(x, y, z, model_yaw, tex, b, 0, 0, 0, -4, -8, -4, 8, 8, 8, 0, 0, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 0, 0, 0, -4, 0, -2, 8, 12, 4, 16, 16, zero, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -5, 2, 0, limb == 4 ? -3 : -1, -2, -o,
                 limb, 12, limb, 40, 16, FX(-90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 5, 2, 0, -1, -2, -o,
                 limb, 12, limb, 40, 16, FX(-90), zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, -2, 12, 0, -o, 0, -o, limb, 12, limb, 0, 16,
                 swing, zero, zero);
        mob_part(x, y, z, model_yaw, tex, b, 2, 12, 0, -o, 0, -o, limb, 12, limb, 0, 16,
                 neg_swing, zero, zero);
    }
}
static void draw_item_ent(Ent* e) {
    fx x = e->x, y = e->y + FX(0.25) + fmul(fsin(FXI((e->age % 60) * 6)), FX(0.05)), z = e->z;
    fx px = x - g_camx, py = y - g_camy, pz = z - g_camz;
    fx vx = viewx(px, py, pz), vy = viewy(px, py, pz), vz = viewz(px, py, pz);
    if (vz < FX(0.2))
        return;
    int b = BR[wlight(FXINT(x), FXINT(y), FXINT(z))];
    int icon = item_icon(e->item, e->aux);
    const uint16_t* tex = e->item < 256 ? TEX_TERRAIN : TEX_ITEMS;
    int tw = e->item < 256 ? 256 : 256;
    int tu = (icon & 15) * 16, tv = (icon >> 4) * 16;
    curtex = tex;
    curtw = tw;
    curth = tex == TEX_PART ? (int)TEX_PART_h : 256;
    curb = b;
    tintR = tintG = tintB = 256;
    waterpass = 0;
    fx sz = FX(0.3);
    /* billboard facing camera: use camera right/up */
    fx rx = fcos(g_yaw), rz = -fsin(g_yaw);
    PV pv[4];
    fx cx[4] = {-sz, sz, sz, -sz}, cyy[4] = {-sz, -sz, sz, sz};
    int uu[4] = {tu, tu + 16, tu + 16, tu}, vv[4] = {tv + 16, tv + 16, tv, tv};
    for (int i = 0; i < 4; i++) {
        fx wx = x + fmul(rx, cx[i]), wy = y + cyy[i], wz = z + fmul(rz, cx[i]);
        fx ax = wx - g_camx, ay = wy - g_camy, az = wz - g_camz;
        fx depth = viewz(ax, ay, az);
        if (depth < FX(0.1))
            return;
        pv[i] = project(viewx(ax, ay, az), viewy(ax, ay, az), depth, uu[i] << 8, vv[i] << 8);
    }
    polygon(pv, 4, 0);
}
/* ---- particles ---- */
#define MAXP 128
static struct {
    fx x, y, z, vx, vy, vz;
    int age, life, tile, tex;
    uint8_t kind;
} parts[MAXP];
static int npart;
static void padd(fx x, fx y, fx z, fx vx, fx vy, fx vz, int tile, int tex, int life, int kind) {
    if (npart >= MAXP)
        return;
    int i = npart++;
    parts[i].x = x;
    parts[i].y = y;
    parts[i].z = z;
    parts[i].vx = vx;
    parts[i].vy = vy;
    parts[i].vz = vz;
    parts[i].age = 0;
    parts[i].life = life;
    parts[i].tile = tile;
    parts[i].tex = tex;
    parts[i].kind = kind;
}
void spawn_break_particles(int x, int y, int z, int id, int data) {
    int tile = tile_tex(id, 2, data);
    for (int i = 0; i < 12; i++)
        padd(FXI(x) + RND(), FXI(y) + RND(), FXI(z) + RND(), (RND() - FX(0.5)) / 4, (RND()) / 4,
             (RND() - FX(0.5)) / 4, tile, 0, 10 + RNDI(10), 0);
}
void spawn_smoke(fx x, fx y, fx z) {
    padd(x, y, z, (RND() - FX(0.5)) / 8, FX(0.02), (RND() - FX(0.5)) / 8, RNDI(8), 1, 20 + RNDI(20),
         1);
}
void spawn_flame(fx x, fx y, fx z) { padd(x, y, z, 0, FX(0.01), 0, 48, 1, 10 + RNDI(8), 2); }
void spawn_explode(fx x, fx y, fx z) {
    padd(x, y, z, (RND() - FX(0.5)) / 2, RND() / 2, (RND() - FX(0.5)) / 2, RNDI(8), 1,
         10 + RNDI(10), 1);
}
void spawn_crit(fx x, fx y, fx z) {
    padd(x, y, z, (RND() - FX(0.5)) / 2, RND() / 2, (RND() - FX(0.5)) / 2, 65, 1, 8 + RNDI(6), 3);
}
void ren_particles(void) {
    for (int i = 0; i < npart; i++) {
        parts[i].age++;
        parts[i].x += parts[i].vx;
        parts[i].y += parts[i].vy;
        parts[i].z += parts[i].vz;
        if (parts[i].kind == 0)
            parts[i].vy -= FX(0.03);
        else
            parts[i].vy += FX(0.004);
        parts[i].vx = parts[i].vx * 9 / 10;
        parts[i].vz = parts[i].vz * 9 / 10;
        if (parts[i].age >= parts[i].life) {
            parts[i] = parts[--npart];
            i--;
        }
    }
}
static void draw_particles(void) {
    for (int i = 0; i < npart; i++) {
        fx px = parts[i].x - g_camx, py = parts[i].y - g_camy, pz = parts[i].z - g_camz;
        fx vz = viewz(px, py, pz);
        if (vz < FX(0.2))
            continue;
        fx vx = viewx(px, py, pz), vy = viewy(px, py, pz);
        int b = parts[i].kind == 2
                        ? 255
                        : BR[wlight(FXINT(parts[i].x), FXINT(parts[i].y), FXINT(parts[i].z))];
        int tile = parts[i].tile;
        const uint16_t* tex = parts[i].tex == 0 ? TEX_TERRAIN : TEX_PART;
        int tw = parts[i].tex == 0 ? 256 : 256;
        int tu = (tile & 15) * 16 + (parts[i].tex == 0 ? RNDI(12) : 0),
            tv = (tile >> 4) * 16 + (parts[i].tex == 0 ? RNDI(12) : 0);
        int tsz = parts[i].tex == 0 ? 4 : 8;
        curtex = tex;
        curtw = tw;
        curth = tex == TEX_PART ? (int)TEX_PART_h : 256;
        curb = b;
        tintR = tintG = tintB = 256;
        waterpass = 0;
        fx sz = FX(0.06);
        PV pv[4];
        fx cx[4] = {-sz, sz, sz, -sz}, cyy[4] = {-sz, -sz, sz, sz};
        int uu[4] = {tu, tu + tsz, tu + tsz, tu}, vv[4] = {tv + tsz, tv + tsz, tv, tv};
        for (int k = 0; k < 4; k++)
            pv[k] = project(vx + cx[k], vy + cyy[k], vz, uu[k] << 8, vv[k] << 8);
        polygon(pv, 4, 0);
    }
}
/* ---- sky ---- */
static void sky(void) {
    fx t = FXI((int)(L.time % 19200)) / 19200;
    fx c = fcos(t * 360) * 2 + FX(0.5);
    if (c < 0)
        c = 0;
    if (c > FX(1))
        c = FX(1);
    int r = FXINT(fmul(FX(0x80), fmul(c, FX(0.94))) + FX(0x08));
    int g = FXINT(fmul(FX(0xDA), fmul(c, FX(0.94))) + FX(0x0D));
    int b = FXINT(fmul(FX(0xFF), fmul(c, FX(0.91))) + FX(0x17));
    fogc565 = rgb565(r, g, b);
    /* A two-by-two ordered dither softens the RGB565 sky gradient. */
    memset(ZB, 0xff, RW * RH * sizeof(*ZB));
    int step = (65 << 16) / RH;
    for (int y = 0; y < RH; y++) {
        int f = 190 + ((y * step) >> 16);
        int sr = r * f >> 8, sg = g * f >> 8, sb = b * f >> 8;
        int biases[] = {(y & 1) ? 6 : 0, (y & 1) ? 2 : 4};
        uint16_t pair[2];
        for (int i = 0; i < 2; i++) {
            int bias = biases[i];
            pair[i] = rgb565(MIN(255, sr + bias), MIN(255, sg + (bias >> 1)), MIN(255, sb + bias));
        }
        uint16_t* row = FB + y * RW;
        for (int x = 0; x < RW; x += 2) {
            row[x] = pair[0];
            row[x + 1] = pair[1];
        }
    }
    if (fogdist == g_renderdist)
        return;
    fogdist = g_renderdist;
    for (int i = 0; i < fogdist; i++) {
        int f = i * 255 / g_renderdist;
        f = f * f / 255;
        fogtab[i] = f > 255 ? 255 : f;
    }
}
/* ---- selection outline ---- */
/* The depth buffer stores camera distance in Q8. Projected inverse depth
 * is linear along a screen edge, so their product tests visibility without
 * dividing per pixel. A small bias keeps the highlight on its own surface. */
static void selection_edge(View a, View b, uint16_t ink) {
    if (a.z > b.z) {
        View swap = a;
        a = b;
        b = swap;
    }
    if (b.z < FX(0.1))
        return;
    if (a.z < FX(0.1)) {
        fx t = fdiv(FX(0.1) - a.z, b.z - a.z);
        a.x += fmul(b.x - a.x, t);
        a.y += fmul(b.y - a.y, t);
        a.z = FX(0.1);
    }
    PV start = project(a.x, a.y, a.z, 0, 0), end = project(b.x, b.y, b.z, 0, 0);
    int x = start.x >> 4, y = start.y >> 4, ex = end.x >> 4, ey = end.y >> 4;
    int dx = abs(ex - x), dy = abs(ey - y);
    int sx = x < ex ? 1 : -1, sy = y < ey ? 1 : -1;
    int error = dx - dy, steps = MAX(dx, dy);
    int inv_z = start.iz, step_z = steps ? (end.iz - inv_z) / steps : 0;
    for (int i = 0; i < steps; i++, inv_z += step_z) {
        if ((unsigned)x < (unsigned)RW && (unsigned)y < (unsigned)RH) {
            int index = y * RW + x;
            if ((uint64_t)(ZB[index] + 16u) * inv_z >= (1u << 24)) {
                uint16_t old = FB[index];
                int rb = ((old & 0xf81f) * 5 + (ink & 0xf81f) * 3) >> 3;
                int green = ((old & 0x07e0) * 5 + (ink & 0x07e0) * 3) >> 3;
                FB[index] = (rb & 0xf81f) | (green & 0x07e0);
            }
        }
        int twice = error * 2;
        if (twice > -dy) {
            error -= dy;
            x += sx;
        }
        if (twice < dx) {
            error += dx;
            y += sy;
        }
    }
}
static void outline(void) {
    if (!g_has_hit)
        return;
    /* One face is enough to show both the target and its placement side.
     * Pick a single ink for all four edges so detailed textures stay legible. */
    static const uint8_t corners[6][4] = {{0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2},
                                          {4, 5, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    uint16_t center = FB[(RH / 2) * RW + RW / 2];
    int luma = (center >> 11) * 2 + ((center >> 5) & 63) * 2 + (center & 31);
    uint16_t ink = luma > 136 ? rgb565(65, 60, 52) : rgb565(232, 225, 201);
    View p[4];
    for (int i = 0; i < 4; i++) {
        int corner = corners[g_hitface][i];
        p[i] = camera_view(g_hitbounds[(corner & 1) ? 3 : 0] - g_camx,
                           g_hitbounds[(corner & 2) ? 4 : 1] - g_camy,
                           g_hitbounds[(corner & 4) ? 5 : 2] - g_camz);
    }
    for (int i = 0; i < 4; i++)
        selection_edge(p[i], p[(i + 1) & 3], ink);
}
/* ---- hand ---- */
static fx swingT;
void ren_swing(void) { swingT = FX(1); }
static void hand(void) {
    int id = sel_id();
    if (id <= 0)
        return;
    int icon = item_icon(id, sel_aux());
    const uint16_t* tex = id < 256 ? TEX_TERRAIN : TEX_ITEMS;
    int tu = (icon & 15) * 16, tv = (icon >> 4) * 16;
    int sw = FXINT(swingT * 20);
    blit565(UI_W - 26 + sw / 2, UI_H - 30 + sw, 16, 16, tex, 256, tu, tv, 1);
    if (swingT > 0)
        swingT -= FX(0.15);
    if (swingT < 0)
        swingT = 0;
}
/* Keep the mesh build order nearest-first across frames. A settled chunk
 * requires one mask load to rule out all 32 heights. */
static void prepare_meshes(int pcx, int pcz, int radius) {
    if (pcx != cached_cx || pcz != cached_cz || radius != cached_dist) {
        for (int i = 0; i < nearby_count; i++) {
            int ch = nearby_chunks[i];
            if (abs((ch & 15) - pcx) > radius || abs((ch >> 4) - pcz) > radius)
                discard_chunk(ch);
        }
        nearby_count = 0;
        for (int r = 0; r <= radius; r++)
            for (int cx = MAX(0, pcx - r); cx <= MIN(15, pcx + r); cx++)
                for (int cz = MAX(0, pcz - r); cz <= MIN(15, pcz + r); cz++)
                    if (MAX(abs(cx - pcx), abs(cz - pcz)) == r)
                        nearby_chunks[nearby_count++] = cx | (cz << 4);
        cached_cx = pcx;
        cached_cz = pcz;
        cached_dist = radius;
    }
    uint8_t pending_chunks[NCHUNK * NCHUNK];
    int count = 0;
    uint32_t heights = 0;
    for (int i = 0; i < nearby_count; i++) {
        int ch = nearby_chunks[i];
        if (L.meshdirty[ch]) {
            pending_chunks[count++] = ch;
            heights |= L.meshdirty[ch];
        }
    }
    int eye = iclamp(FXINT(g_camy) / 4, 0, 31), built = 0, scanned = 0;
    for (int step = 0; heights && step < 63; step++) {
        int sy = eye + (step & 1 ? -(step + 1) / 2 : step / 2);
        if (sy < 0 || sy >= 32)
            continue;
        uint32_t bit = 1u << sy;
        if (!(heights & bit))
            continue;
        heights &= ~bit;
        for (int i = 0; i < count; i++) {
            int ch = pending_chunks[i], s = ch * 32 + sy;
            if (!(L.meshdirty[ch] & bit))
                continue;
            build_sec(s);
            water_mesh[ch] &= ~bit;
            for (int j = 0; j < MESH[s].n; j++) {
                if (MESH[s].f[j].tint == T_WATER) {
                    water_mesh[ch] |= bit;
                    break;
                }
            }
            L.meshdirty[ch] &= ~bit;
            if (MESH[s].n) {
                visible_mesh[ch] |= bit;
                built++;
            } else {
                visible_mesh[ch] &= ~bit;
            }
            if (++scanned >= 80 || built >= 5)
                return;
        }
    }
}
/* Project the section's enclosing view-space box. For a bound on the
 * positive side of the camera, dividing by near gives the larger value;
 * on the negative side the inequality is reversed. */
static int hidden_section(View center) {
    fx near = center.z - section_radius.z - FX(0.03125);
    if (near < FX(2))
        return 0;
    fx far = center.z + section_radius.z + FX(0.03125);
    fx sx = section_radius.x + FX(0.03125), sy = section_radius.y + FX(0.03125);
    fx left = center.x - sx, right = center.x + sx;
    fx low = center.y - sy, high = center.y + sy;
    fx front = (int64_t)inverse_power_of_two(near, 40) * FOCAL >> 24;
    fx back = (int64_t)inverse_power_of_two(far, 40) * FOCAL >> 24;
    int x0 = RW * 8 + (int)(((int64_t)left * (left < 0 ? front : back)) >> 28);
    int x1 = RW * 8 + (int)(((int64_t)right * (right > 0 ? front : back)) >> 28);
    int y0 = RH * 8 - (int)(((int64_t)high * (high > 0 ? front : back)) >> 28);
    int y1 = RH * 8 - (int)(((int64_t)low * (low < 0 ? front : back)) >> 28);
    return hidden_rect(x0, x1, y0, y1, near, 128);
}

/* Opaque chunks draw nearest first. Water follows entities and opaque terrain. */
static void draw_terrain(int water) {
    int rd = g_renderdist;
    for (int i = 0; i < nearby_count; i++) {
        int ch = nearby_chunks[water ? nearby_count - i - 1 : i];
        uint32_t sections = water ? water_mesh[ch] : visible_mesh[ch];
        if (!sections)
            continue;
        int cx = ch & 15, cz = ch >> 4;
        int dx = cx * 16 + 8 - FXINT(g_camx), dz = cz * 16 + 8 - FXINT(g_camz);
        if (dx * dx + dz * dz > (rd + 24) * (rd + 24))
            continue;
        for (; sections; sections &= sections - 1) {
            int sy = __builtin_ctz(sections);
            Mesh* m = &MESH[ch * 32 + sy];
            int ox = cx * 16, oy = sy * 4, oz = cz * 16;
            /* A conservative projected box excludes sections outside all four edges. */
            fx px = FXI(ox + 8) - g_camx, py = FXI(oy + 2) - g_camy, pz = FXI(oz + 8) - g_camz;
            View center = camera_view(px, py, pz);
            fx far = center.z + section_radius.z;
            if (far < FX(0.1) || center.z > FXI(rd + 24) ||
                abs(center.x) > fmul(far, slope_x) + section_radius.x ||
                abs(center.y) > fmul(far, slope_y) + section_radius.y || hidden_section(center))
                continue;
            depth_epoch++;
            eye_in_section[0] = g_camy - FXI(oy);
            eye_in_section[1] = g_camz - FXI(oz);
            eye_in_section[2] = g_camx - FXI(ox);
            origin = section_origin(ox, oy, oz);
            for (int i = 0; i < m->n; i++)
                if ((m->f[i].tint == T_WATER) == water)
                    draw_face(&m->f[i]);
        }
    }
}
/* ---- main frame ---- */
void ren_frame(void) {
    fx a = FX(0.5);
    g_camx = P->ox + fmul(P->x - P->ox, a);
    g_camy = P->oy + fmul(P->y - P->oy, a) + FX(1.62);
    g_camz = P->oz + fmul(P->z - P->oz, a);
    g_yaw = P->yaw;
    g_pitch = P->pitch;
    cyaw = fcos(g_yaw);
    syaw = fsin(g_yaw);
    cpit = fcos(g_pitch);
    spit = fsin(g_pitch);
    FOCAL = RW * FX(0.5 / 0.7002);
    camera_axes();
    init_raster();
    sky();
    int pcx = FXINT(g_camx) >> 4, pcz = FXINT(g_camz) >> 4;
    prepare_meshes(pcx, pcz, g_renderdist / 16 + 1);
    int rd = g_renderdist;
    /* One epoch per drawn section, with at most two passes over the world. */
    if (depth_epoch > UINT16_MAX - 2 * NSEC - 1) {
        memset(depth_tiles, 0, sizeof(depth_tiles));
        depth_epoch = 0;
    }
    frame_epoch = ++depth_epoch;
    draw_terrain(0);
    terrain_tile = -1;
    /* entities */
    for (int i = 1; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (!e->type || e->removed)
            continue;
        fx dx = e->x - g_camx, dz = e->z - g_camz;
        if (fsq(dx) + fsq(dz) > fsq(FXI(rd)))
            continue;
        if (e->type == E_ITEM || e->type == E_THROWN)
            draw_item_ent(e);
        else if (e->type == E_TNT || e->type == E_FALLING) {
            int tile = e->type == E_TNT ? 8 : tile_tex(e->item, 2, e->aux);
            fx x = e->x, y = e->y, z = e->z;
            int b = BR[wlight(FXINT(x), FXINT(y), FXINT(z))];
            mob_box(x, y, z, 0, FX(0.98), FX(0.98), FX(0.98), 0, 0, 0, TEX_TERRAIN,
                    (tile & 15) * 16, (tile >> 4) * 16, 16, 16, 16, b);
        } else if (e->type == E_ARROW) {
            mob_box(e->x, e->y, e->z, e->yaw, FX(0.5), FX(0.1), FX(0.1), 0, 0, 0, TEX_ITEMS, 0, 0,
                    16, 4, 4, 200);
        } else
            draw_mob(e);
    }
    draw_particles();
    draw_terrain(1);
    terrain_tile = -1;
    outline();
    hand();
}
