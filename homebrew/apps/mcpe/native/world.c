/* SPDX-License-Identifier: MIT */
#include "mc.h"
Level L;
Ent* P;
uint8_t BR[16];
fx BRF[16];

/* ---- Pal palette sections (16x16x4) ---- */
static int sec_of(int x, int y, int z) { return (((x >> 4) | ((z >> 4) << 4)) << 5) | (y >> 2); }
static int cell_of(int x, int y, int z) { return ((x & 15) << 6) | ((z & 15) << 2) | (y & 3); }
/* Describe one section once when sampling many cells on the same face. */
typedef struct {
    const uint8_t* bits;
    const uint8_t* palette;
    unsigned width, mask;
    uint8_t fill;
} SectionReader;

static inline SectionReader section_reader(const Pal* p, int s) {
    if (s < 0 || !p->enc[s])
        return (SectionReader){.fill = s < 0 ? AIR : p->uni[s]};
    const uint8_t* e = p->enc[s];
    unsigned b = e[0], count = b == p->maxbits ? 0 : 1u << b;
    return (SectionReader){e + 2 + count, count ? e + 2 : NULL, b, (1u << b) - 1, 0};
}

static inline int section_value(SectionReader r, int c) {
    if (!r.bits)
        return r.fill;
    unsigned bit = c * r.width;
    const uint8_t* at = r.bits + (bit >> 3);
    unsigned v = ((at[0] | (at[1] << 8)) >> (bit & 7)) & r.mask;
    return r.palette ? r.palette[v] : v;
}
static int pal_get(Pal* p, int x, int y, int z) {
    return section_value(section_reader(p, sec_of(x, y, z)), cell_of(x, y, z));
}
static void pal_decode(const Pal* p, int s, uint8_t out[1024]) {
    SectionReader r = section_reader(p, s);
    if (!r.bits) {
        memset(out, r.fill, 1024);
        return;
    }
    for (int c = 0; c < 1024; c++)
        out[c] = section_value(r, c);
}

/* Keep a compact per-chunk index of emissive blocks. Relighting a changed
 * block used to inspect all 31^3 positions in range on every call, even when
 * there were no lamps nearby; the source index keeps that work proportional
 * to nearby lights instead. */
typedef struct {
    uint32_t* pos;
    int count, capacity;
} LightSourceList;
static LightSourceList light_sources[WS];
static int light_sources_ready;
static uint32_t light_pos(int x, int y, int z) {
    return (uint32_t)x | ((uint32_t)z << 8) | ((uint32_t)y << 16);
}
static int light_chunk(int x, int z) { return (x >> 4) | ((z >> 4) << 4); }
static void light_sources_clear(int release) {
    for (int i = 0; i < WS; i++) {
        light_sources[i].count = 0;
        if (release) {
            free(light_sources[i].pos);
            light_sources[i].pos = NULL;
            light_sources[i].capacity = 0;
        }
    }
}
static void light_source_add(int x, int y, int z) {
    LightSourceList* list = &light_sources[light_chunk(x, z)];
    uint32_t p = light_pos(x, y, z);
    if (list->count == list->capacity) {
        int capacity = list->capacity ? list->capacity * 2 : 16;
        list->pos = xrealloc(list->pos, (size_t)capacity * sizeof(*list->pos));
        list->capacity = capacity;
    }
    list->pos[list->count++] = p;
}
static void light_source_remove(int x, int y, int z) {
    LightSourceList* list = &light_sources[light_chunk(x, z)];
    uint32_t p = light_pos(x, y, z);
    for (int i = 0; i < list->count; i++)
        if (list->pos[i] == p) {
            list->pos[i] = list->pos[--list->count];
            return;
        }
}
static void light_source_change(int x, int y, int z, int old, int id) {
    if (old == id)
        return;
    if (T_lemit[old])
        light_source_remove(x, y, z);
    if (T_lemit[id])
        light_source_add(x, y, z);
}
static void light_sources_rebuild(void) {
    light_sources_clear(0);
    for (int s = 0; s < NSEC; s++) {
        SectionReader reader = section_reader(&L.blocks, s);
        int has_emitter = 0;
        if (!reader.bits) {
            has_emitter = T_lemit[reader.fill] != 0;
        } else if (reader.palette) {
            int n = L.blocks.enc[s][1];
            for (int i = 0; i < n; i++)
                if (T_lemit[reader.palette[i]]) {
                    has_emitter = 1;
                    break;
                }
        } else {
            for (int i = 0; i < 1024; i++)
                if (T_lemit[L.blocks.enc[s][2 + i]]) {
                    has_emitter = 1;
                    break;
                }
        }
        if (!has_emitter)
            continue;
        int cx = (s >> 5) & 15, cz = s >> 9, sy = s & 31;
        for (int c = 0; c < 1024; c++) {
            int id = section_value(reader, c);
            if (!T_lemit[id])
                continue;
            int x = cx * 16 + (c >> 6), z = cz * 16 + ((c >> 2) & 15),
                y = sy * 4 + (c & 3);
            light_source_add(x, y, z);
        }
    }
}
static void light_sources_replace_section(int s, const uint8_t values[1024]) {
    int cx = (s >> 5) & 15, cz = s >> 9, sy = s & 31;
    LightSourceList* list = &light_sources[cx | (cz << 4)];
    for (int i = 0; i < list->count;) {
        if ((((list->pos[i] >> 16) & 127) >> 2) == sy)
            list->pos[i] = list->pos[--list->count];
        else
            i++;
    }
    for (int c = 0; c < 1024; c++) {
        if (!T_lemit[values[c]])
            continue;
        int x = cx * 16 + (c >> 6), z = cz * 16 + ((c >> 2) & 15),
            y = sy * 4 + (c & 3);
        light_source_add(x, y, z);
    }
}
/* A one-block border makes each face neighbor a constant displacement.
 * Populate just the six border faces; meshing never queries the corners. */
void world_mesh_cells(int s, MeshCells* cells) {
    uint8_t* first = cells->blocks + MESH_FIRST;
    pal_decode(&L.data, s, cells->data);
    SectionReader here = section_reader(&L.blocks, s);
    int cx = (s >> 5) & 15, cz = s >> 9, sy = s & 31;
    SectionReader below = section_reader(&L.blocks, sy ? s - 1 : -1);
    SectionReader above = section_reader(&L.blocks, sy < 31 ? s + 1 : -1);
    SectionReader north = section_reader(&L.blocks, cz ? s - 512 : -1);
    SectionReader south = section_reader(&L.blocks, cz < 15 ? s + 512 : -1);
    SectionReader west = section_reader(&L.blocks, cx ? s - 32 : -1);
    SectionReader east = section_reader(&L.blocks, cx < 15 ? s + 32 : -1);
    for (int x = 0; x < 16; x++) {
        for (int z = 0; z < 16; z++) {
            uint8_t* col = first + x * MESH_X + z * MESH_Z;
            for (int y = 0; y < 4; y++)
                col[y] = section_value(here, x * 64 + z * 4 + y);
            col[-1] = section_value(below, x * 64 + z * 4 + 3);
            col[4] = section_value(above, x * 64 + z * 4);
        }
        for (int y = 0; y < 4; y++) {
            first[x * MESH_X - MESH_Z + y] = section_value(north, x * 64 + 60 + y);
            first[x * MESH_X + 16 * MESH_Z + y] = section_value(south, x * 64 + y);
            first[-MESH_X + x * MESH_Z + y] = section_value(west, 960 + x * 4 + y);
            first[16 * MESH_X + x * MESH_Z + y] = section_value(east, x * 4 + y);
        }
    }
}
static void pal_store_section(Pal* p, int s, const uint8_t vals[1024]) {
    int pal[256], n = 0, slot[256];
    for (int i = 0; i < 256; i++)
        slot[i] = -1;
    for (int c = 0; c < 1024; c++) {
        int v = vals[c];
        if (slot[v] < 0) {
            slot[v] = n;
            pal[n++] = v;
        }
    }
    if (p->enc[s]) {
        free(p->enc[s]);
        p->enc[s] = 0;
    }
    if (n == 1) {
        p->uni[s] = vals[0];
        return;
    }
    int b = 1;
    while ((1 << b) < n)
        b++;
    int raw = b >= p->maxbits;
    if (raw)
        b = p->maxbits;
    int o = 2 + (raw ? 0 : (1 << b));
    uint8_t* e = xmalloc(o + (b << 7) + 1);
    memset(e, 0, o + (b << 7) + 1);
    e[0] = b;
    if (!raw) {
        e[1] = n;
        for (int i = 0; i < n; i++)
            e[2 + i] = pal[i];
    }
    for (int c = 0, bp = 0; c < 1024; c++, bp += b) {
        int v = (raw ? vals[c] : slot[vals[c]]) << (bp & 7);
        e[o + (bp >> 3)] |= v & 255;
        e[o + (bp >> 3) + 1] |= (v >> 8) & 255;
    }
    p->enc[s] = e;
}
void world_set_section(Pal* p, int s, const uint8_t vals[1024]) {
    if (p == &L.blocks && light_sources_ready)
        light_sources_replace_section(s, vals);
    pal_store_section(p, s, vals);
}
static void pal_set(Pal* p, int x, int y, int z, int v) {
    int s = sec_of(x, y, z), cell = cell_of(x, y, z);
    uint8_t* encoded = p->enc[s];
    if (!encoded && p->uni[s] == v)
        return;
    if (encoded) {
        int bits = encoded[0], index = v, offset = 2;
        if (bits != p->maxbits) {
            int count = encoded[1], capacity = 1 << bits;
            for (index = 0; index < count && encoded[2 + index] != v; index++) {
            }
            if (index == count && count < capacity) {
                encoded[2 + count] = v;
                encoded[1]++;
            }
            offset += capacity;
        }
        if (index < (1 << bits)) {
            int bit = cell * bits, shift = bit & 7;
            uint8_t* dest = encoded + offset + (bit >> 3);
            int word = dest[0] | (dest[1] << 8);
            word = (word & ~(((1 << bits) - 1) << shift)) | (index << shift);
            dest[0] = word;
            dest[1] = word >> 8;
            return;
        }
    }
    uint8_t values[1024];
    pal_decode(p, s, values);
    values[cell] = v;
    /* Raw block changes update the emitter index once in wset_raw. Avoid the
     * bulk-section replacement path here, which would rescan 1024 cells. */
    pal_store_section(p, s, values);
}
void world_reset(void) {
    light_sources_clear(1);
    light_sources_ready = 0;
    Pal* layers[] = {&L.blocks, &L.data, &L.sky, &L.blk};
    for (int i = 0; i < 4; i++)
        for (int s = 0; s < NSEC; s++)
            free(layers[i]->enc[s]);
    memset(&L, 0, sizeof(L));
    L.blocks.maxbits = 8;
    L.data.maxbits = L.sky.maxbits = L.blk.maxbits = 4;
    P = NULL;
    ren_invalidate();
}
int wget(int x, int y, int z) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return 0;
    return pal_get(&L.blocks, x, y, z);
}
int wdata(int x, int y, int z) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return 0;
    return pal_get(&L.data, x, y, z);
}
int wsky(int x, int y, int z) {
    if ((x & ~255) || (z & ~255))
        return 15;
    if (y >= WH)
        return 15;
    if (y < 0)
        return 0;
    return pal_get(&L.sky, x, y, z);
}
int wblk(int x, int y, int z) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return 0;
    return pal_get(&L.blk, x, y, z);
}
static void setlight(Pal* p, int x, int y, int z, int v) { pal_set(p, x, y, z, v); }
int wlightcode(int x, int y, int z) { return (wsky(x, y, z) << 4) | wblk(x, y, z); }
int wlight(int x, int y, int z) {
    int s = wsky(x, y, z) - L.skydark, b = wblk(x, y, z);
    if (s < 0)
        s = 0;
    return b > s ? b : s;
}
int wbr(int code) {
    int s = (code >> 4) - L.skydark, b = code & 15;
    if (s < 0)
        s = 0;
    return BR[b > s ? b : s];
}
int wtop(int x, int z) {
    if ((unsigned)x >= WS || (unsigned)z >= WS)
        return 0;
    /* Decoration and spawning need the top of still water as well as
     * flowing water. Skip uniform air sections above the terrain. */
    for (int top = WH; top > 0; top -= 4) {
        int s = sec_of(x, top - 1, z);
        if (!L.blocks.enc[s]) {
            int id = L.blocks.uni[s];
            if (T_solid[id] || iswater(id) || id == LAVA || id == STILLLAVA)
                return top;
        } else {
            for (int y = top - 1; y >= top - 4; y--) {
                int id = pal_get(&L.blocks, x, y, z);
                if (T_solid[id] || iswater(id) || id == LAVA || id == STILLLAVA)
                    return y + 1;
            }
        }
    }
    return 0;
}

void mark_mesh(int x, int y, int z) {
    int y0 = MAX(0, y - 1) >> 2, y1 = MIN(WH - 1, y + 1) >> 2;
    uint32_t mask = (1u << y0) | (1u << y1);
    for (int cz = MAX(0, z - 1) >> 4; cz <= (MIN(WS - 1, z + 1) >> 4); cz++)
        for (int cx = MAX(0, x - 1) >> 4; cx <= (MIN(WS - 1, x + 1) >> 4); cx++)
            L.meshdirty[cx + cz * NCHUNK] |= mask;
}
static int calc_height(int x, int z) {
    int y = WH - 1;
    while (y >= 0 && T_lblock[wget(x, y, z)] == 0)
        y--;
    return y + 1;
}

void wset_raw(int x, int y, int z, int id, int data) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return;
    int old = light_sources_ready ? wget(x, y, z) : id;
    pal_set(&L.blocks, x, y, z, id);
    if (light_sources_ready)
        light_source_change(x, y, z, old, id);
    pal_set(&L.data, x, y, z, data);
    L.dirty[(x >> 4) | ((z >> 4) << 4)] = 1;
    mark_mesh(x, y, z);
}
/* neighbor updates for placement/removal */
static void neigh(int x, int y, int z);
void wset(int x, int y, int z, int id, int data) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return;
    int old = wget(x, y, z);
    if (old == id && wdata(x, y, z) == data)
        return;
    wset_raw(x, y, z, id, data);
    if (T_lblock[old] != T_lblock[id] || T_lemit[old] != T_lemit[id])
        world_relight_at(x, y, z);
    /* tile entity create/remove */
    if (id == CHEST || id == FURNACE || id == FURNACELIT) {
        int found = 0;
        for (int i = 0; i < MAXTE; i++)
            if (L.tes[i].type && L.tes[i].x == x && L.tes[i].y == y && L.tes[i].z == z) {
                found = 1;
                break;
            }
        if (!found)
            for (int i = 0; i < MAXTE; i++)
                if (!L.tes[i].type) {
                    L.tes[i].type = (id == CHEST) ? 1 : 2;
                    L.tes[i].x = x;
                    L.tes[i].y = y;
                    L.tes[i].z = z;
                    memset(L.tes[i].s, 0, sizeof(L.tes[i].s));
                    break;
                }
    }
    if (old == CHEST || old == FURNACE || old == FURNACELIT) {
        for (int i = 0; i < MAXTE; i++)
            if (L.tes[i].type && L.tes[i].x == x && L.tes[i].y == y && L.tes[i].z == z) {
                /* drop contents */
                for (int s = 0; s < 27; s++) {
                    Slot* sl = &L.tes[i].s[s];
                    if (sl->id && sl->count) {
                        Ent* e = ent_spawn(E_ITEM, FXI(x) + FX(0.5), FXI(y) + FX(0.5),
                                           FXI(z) + FX(0.5));
                        if (e) {
                            e->item = sl->id;
                            e->count = sl->count;
                            e->aux = sl->aux;
                        }
                    }
                }
                L.tes[i].type = 0;
                break;
            }
    }
    neigh(x, y, z);
}
/* ---- light BFS ---- */
static int* lq;
static int lqn, lqcap;
static void lpush(int x, int y, int z) {
    if (lqn >= lqcap) {
        lqcap = lqcap ? lqcap * 2 : 4096;
        lq = xrealloc(lq, lqcap * 4);
    }
    lq[lqn++] = x | (z << 8) | (y << 16);
}
static const int DX[6] = {0, 0, 0, 0, -1, 1}, DY[6] = {-1, 1, 0, 0, 0, 0},
                 DZ[6] = {0, 0, -1, 1, 0, 0};
static void propagate(Pal* layer, int sky) {
    int head = 0;
    while (head < lqn) {
        int p = lq[head++];
        int x = p & 255, z = (p >> 8) & 255, y = (p >> 16) & 127;
        int l = pal_get(layer, x, y, z);
        if (l <= 1)
            continue;
        for (int f = 0; f < 6; f++) {
            int nx = x + DX[f], ny = y + DY[f], nz = z + DZ[f];
            if ((nx & ~255) || (nz & ~255) || (ny & ~127))
                continue;
            int op = T_lblock[wget(nx, ny, nz)];
            int nl = l - (op < 1 ? 1 : op);
            if (sky && f == 0 && l == 15 && op == 0)
                nl = 15;
            if (nl > pal_get(layer, nx, ny, nz)) {
                setlight(layer, nx, ny, nz, nl);
                lpush(nx, ny, nz);
            }
        }
    }
    lqn = 0;
}
static void remove_light(Pal* layer, int x, int y, int z, int sky) {
    int rq[8192], rn = 0;
    int l = pal_get(layer, x, y, z);
    setlight(layer, x, y, z, 0);
    rq[rn++] = x | (z << 8) | (y << 16) | (l << 24);
    for (int f = 0; f < 6; f++) {
        int nx = x + DX[f], ny = y + DY[f], nz = z + DZ[f];
        if ((nx & ~255) || (nz & ~255) || (ny & ~127))
            continue;
        lpush(nx, ny, nz);
    }
    int head = 0;
    while (head < rn) {
        int p = rq[head++];
        int px = p & 255, pz = (p >> 8) & 255, py = (p >> 16) & 127, pl = (p >> 24) & 15;
        for (int f = 0; f < 6; f++) {
            int nx = px + DX[f], ny = py + DY[f], nz = pz + DZ[f];
            if ((nx & ~255) || (nz & ~255) || (ny & ~127))
                continue;
            int nl = pal_get(layer, nx, ny, nz);
            if (!nl)
                continue;
            int src = sky ? (ny >= L.height[nx | (nz << 8)]) : (T_lemit[wget(nx, ny, nz)] > 0);
            if (nl < pl && !src) {
                setlight(layer, nx, ny, nz, 0);
                if (rn < 8192)
                    rq[rn++] = nx | (nz << 8) | (ny << 16) | (nl << 24);
            } else
                lpush(nx, ny, nz);
        }
    }
    propagate(layer, sky);
}
void world_relight_at(int x, int y, int z) {
    int col = x | (z << 8), h0 = L.height[col], h1 = calc_height(x, z);
    L.height[col] = h1;
    lqn = 0;
    if (h1 > h0) {
        for (int yy = h0; yy < h1; yy++)
            remove_light(&L.sky, x, yy, z, 1);
    } else if (h1 < h0) {
        for (int yy = h1; yy < h0; yy++) {
            setlight(&L.sky, x, yy, z, 15);
            lpush(x, yy, z);
        }
        propagate(&L.sky, 1);
    }
    if (y >= h1) {
        setlight(&L.sky, x, y, z, 15);
        lpush(x, y, z);
        propagate(&L.sky, 1);
    }
    remove_light(&L.blk, x, y, z, 0);
    int em = T_lemit[wget(x, y, z)];
    if (em > 0) {
        setlight(&L.blk, x, y, z, em);
        lpush(x, y, z);
        propagate(&L.blk, 0);
    }
    /* Reseed any nearby emitter whose light was cleared by remove_light.
     * Before the index this examined all 29,791 cells for every change. Keep
     * the exhaustive path only until the first full world relight (e.g. while
     * tests or world construction are setting up a new level). */
    if (!light_sources_ready) {
        for (int dx = -15; dx <= 15; dx++)
            for (int dz = -15; dz <= 15; dz++)
                for (int dy = -15; dy <= 15; dy++) {
                    int xx = x + dx, yy = y + dy, zz = z + dz;
                    if ((xx & ~255) || (zz & ~255) || (yy & ~127))
                        continue;
                    int e = T_lemit[wget(xx, yy, zz)];
                    if (e > 0 && pal_get(&L.blk, xx, yy, zz) < e) {
                        setlight(&L.blk, xx, yy, zz, e);
                        lpush(xx, yy, zz);
                    }
                }
    } else {
        int cx0 = MAX(0, x - 15) >> 4, cx1 = MIN(WS - 1, x + 15) >> 4;
        int cz0 = MAX(0, z - 15) >> 4, cz1 = MIN(WS - 1, z + 15) >> 4;
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) {
                LightSourceList* list = &light_sources[cx | (cz << 4)];
                for (int i = 0; i < list->count; i++) {
                    uint32_t p = list->pos[i];
                    int xx = p & 255, zz = (p >> 8) & 255, yy = (p >> 16) & 127;
                    if (xx < x - 15 || xx > x + 15 || yy < y - 15 || yy > y + 15 ||
                        zz < z - 15 || zz > z + 15)
                        continue;
                    int e = T_lemit[wget(xx, yy, zz)];
                    if (e > 0 && pal_get(&L.blk, xx, yy, zz) < e) {
                        setlight(&L.blk, xx, yy, zz, e);
                        lpush(xx, yy, zz);
                    }
                }
            }
    }
    propagate(&L.blk, 0);
    mark_mesh(x, y, z);
}
void world_relight_all(void) {
    light_sources_ready = 0;
    light_sources_rebuild();
    light_sources_ready = 1;
    memset(L.height, 0, sizeof(L.height));
    for (int s = 0; s < NSEC; s++) {
        free(L.sky.enc[s]);
        L.sky.enc[s] = NULL;
        L.sky.uni[s] = 0;
        free(L.blk.enc[s]);
        L.blk.enc[s] = NULL;
        L.blk.uni[s] = 0;
    }
    uint8_t blocks[1024], values[1024];
    for (int cz = 0; cz < 16; cz++)
        for (int cx = 0; cx < 16; cx++) {
            uint8_t sun[256];
            memset(sun, 15, sizeof(sun));
            int open_sky = 1;
            for (int sy = 31; sy >= 0; sy--) {
                int s = sec_of(cx * 16, sy * 4, cz * 16);
                if (open_sky && !L.blocks.enc[s] && !T_lblock[L.blocks.uni[s]]) {
                    L.sky.uni[s] = 15;
                    continue;
                }
                open_sky = 0;
                pal_decode(&L.blocks, s, blocks);
                int remaining = 0;
                for (int col = 0; col < 256; col++) {
                    int light = sun[col];
                    for (int h = 3; h >= 0; h--) {
                        int opacity = T_lblock[blocks[col * 4 + h]];
                        if (light == 15 && opacity) {
                            int x = cx * 16 + (col >> 4), z = cz * 16 + (col & 15);
                            L.height[x | (z << 8)] = sy * 4 + h + 1;
                        }
                        light = MAX(0, light - opacity);
                        values[col * 4 + h] = light;
                    }
                    remaining |= light;
                    sun[col] = light;
                }
                world_set_section(&L.sky, s, values);
                if (!remaining)
                    break;
            }
            s40_pump();
        }
    lqn = 0;
    for (int z = 0; z < WS; z++)
        for (int x = 0; x < WS; x++) {
            int col = x | (z << 8), h = L.height[col], adjacent = h;
            if (x > 0)
                adjacent = MAX(adjacent, L.height[col - 1]);
            if (x + 1 < WS)
                adjacent = MAX(adjacent, L.height[col + 1]);
            if (z > 0)
                adjacent = MAX(adjacent, L.height[col - WS]);
            if (z + 1 < WS)
                adjacent = MAX(adjacent, L.height[col + WS]);
            for (int y = h; y < adjacent; y++)
                lpush(x, y, z);
        }
    propagate(&L.sky, 1);
    /* Most sections contain no light sources. Inspect their palette before
     * decoding a thousand cells, including when relighting a loaded save. */
    for (int s = 0; s < NSEC; s++) {
        const uint8_t* e = L.blocks.enc[s];
        if (!e && !T_lemit[L.blocks.uni[s]])
            continue;
        if (e && e[0] < L.blocks.maxbits) {
            int i = 0;
            while (i < e[1] && !T_lemit[e[2 + i]])
                i++;
            if (i == e[1])
                continue;
        }
        pal_decode(&L.blocks, s, blocks);
        int x0 = ((s >> 5) & 15) * 16, y0 = (s & 31) * 4, z0 = (s >> 9) * 16;
        for (int cell = 0; cell < 1024; cell++) {
            int light = T_lemit[blocks[cell]];
            if (light) {
                int x = x0 + (cell >> 6), z = z0 + ((cell >> 2) & 15), y = y0 + (cell & 3);
                setlight(&L.blk, x, y, z, light);
                lpush(x, y, z);
            }
        }
    }
    propagate(&L.blk, 0);
}
/* ---- pending ticks ---- */
void world_addtick(int x, int y, int z, int id, int delay) {
    if (L.tkN >= 512)
        return;
    int64_t when = L.time + delay;
    int i = L.tkN;
    while (i > 0 && L.tkTime[i - 1] > when)
        i--;
    for (int j = L.tkN; j > i; j--) {
        L.tkPos[j] = L.tkPos[j - 1];
        L.tkId[j] = L.tkId[j - 1];
        L.tkTime[j] = L.tkTime[j - 1];
    }
    L.tkPos[i] = x | (z << 8) | (y << 16);
    L.tkId[i] = id;
    L.tkTime[i] = when;
    L.tkN++;
}
/* ---- liquids (water/lava) ---- */
int iswater(int t) { return t == WATER || t == STILLWATER; }
static int islava(int t) { return t == LAVA || t == STILLLAVA; }
static int samemat(int t, int id) { return iswater(id) ? iswater(t) : islava(t); }
static int ldepth(int id, int x, int y, int z) {
    return samemat(wget(x, y, z), id) ? wdata(x, y, z) : -1;
}
static int lblocking(int x, int y, int z) {
    int t = wget(x, y, z);
    if (!t)
        return 0;
    if (t == WOODDOOR || t == LADDER || t == REEDS)
        return 1;
    int m = T_mat[t];
    return m != M_AIR && m != M_WATER && m != M_LAVA && m != M_PLANT && m != M_DECOR && m != M_WEB;
}
static int canspread(int id, int x, int y, int z) {
    if ((x & ~255) || (z & ~255) || (y & ~127))
        return 0;
    int t = wget(x, y, z);
    if (samemat(t, id))
        return 0;
    if (islava(t))
        return 0;
    return !lblocking(x, y, z);
}
static int highest(int id, int x, int y, int z, int cur, int* cnt) {
    int d = ldepth(id, x, y, z);
    if (d < 0)
        return cur;
    if (d == 0)
        (*cnt)++;
    if (d >= 8)
        d = 0;
    return cur < 0 || d < cur ? d : cur;
}
static void liquid_tick(int id, int x, int y, int z) {
    int depth = ldepth(id, x, y, z), drop = islava(id) ? 2 : 1, stat = 1;
    if (depth > 0) {
        int cnt = 0, h = -100;
        h = highest(id, x - 1, y, z, h, &cnt);
        h = highest(id, x + 1, y, z, h, &cnt);
        h = highest(id, x, y, z - 1, h, &cnt);
        h = highest(id, x, y, z + 1, h, &cnt);
        int nd = h + drop;
        if (nd >= 8 || h < 0)
            nd = -1;
        if (ldepth(id, x, y + 1, z) >= 0) {
            int a = ldepth(id, x, y + 1, z);
            nd = a >= 8 ? a : a + 8;
        }
        if (cnt >= 2 && iswater(id)) {
            if (tile_solidblock(wget(x, y - 1, z)))
                nd = 0;
        }
        if (islava(id) && depth < 8 && nd < 8 && nd > depth && RNDI(4) != 0) {
            nd = depth;
            stat = 0;
        }
        if (nd != depth) {
            depth = nd;
            if (depth < 0)
                wset(x, y, z, 0, 0);
            else {
                wset_raw(x, y, z, id, depth);
                world_addtick(x, y, z, id, islava(id) ? 30 : 5);
            }
        } else if (stat)
            wset_raw(x, y, z, id + 1, wdata(x, y, z));
    } else
        wset_raw(x, y, z, id + 1, wdata(x, y, z));
    if (canspread(id, x, y - 1, z))
        wset(x, y - 1, z, id, depth >= 8 ? depth : depth + 8);
    else if (depth >= 0 && (depth == 0 || lblocking(x, y - 1, z))) {
        int nb = depth + drop;
        if (depth >= 8)
            nb = 1;
        if (nb >= 8)
            return;
        if (canspread(id, x - 1, y, z))
            wset(x - 1, y, z, id, nb);
        if (canspread(id, x + 1, y, z))
            wset(x + 1, y, z, id, nb);
        if (canspread(id, x, y, z - 1))
            wset(x, y, z - 1, id, nb);
        if (canspread(id, x, y, z + 1))
            wset(x, y, z + 1, id, nb);
    }
}
/* ---- neighbor / random ticks ---- */
static int cansurvive(int id, int x, int y, int z) {
    int below = wget(x, y - 1, z);
    if (id == BROWNMUSH || id == REDMUSH)
        return wlight(x, y, z) < 13 && T_solid[below];
    if (id == REEDS)
        return below == REEDS ||
               ((below == GRASS || below == DIRT || below == SAND) &&
                (iswater(wget(x - 1, y - 1, z)) || iswater(wget(x + 1, y - 1, z)) ||
                 iswater(wget(x, y - 1, z - 1)) || iswater(wget(x, y - 1, z + 1))));
    if (id == CACTUS)
        return (below == CACTUS || below == SAND) && !T_solid[wget(x - 1, y, z)] &&
               !T_solid[wget(x + 1, y, z)] && !T_solid[wget(x, y, z - 1)] &&
               !T_solid[wget(x, y, z + 1)];
    if (id == CROPS || id == MELONSTEM)
        return below == FARMLAND;
    return (wlight(x, y, z) >= 8 || y >= L.height[x | (z << 8)]) &&
           (below == GRASS || below == DIRT || below == FARMLAND);
}
static void droptile(int id, int x, int y, int z, int data) {
    if (L.gametype == 1)
        return;
    int n = tile_dropcount(id, data);
    for (int i = 0; i < n; i++) {
        int d = tile_drop(id, data);
        if (d <= 0)
            continue;
        Ent* e = ent_spawn(E_ITEM, FXI(x) + FX(0.5), FXI(y) + FX(0.5), FXI(z) + FX(0.5));
        if (e) {
            e->item = d;
            e->count = 1;
            e->aux = tile_dropaux(id, data);
        }
    }
}
static void neigh(int x, int y, int z) {
    static const int ox[6] = {-1, 1, 0, 0, 0, 0}, oy[6] = {0, 0, -1, 1, 0, 0},
                     oz[6] = {0, 0, 0, 0, -1, 1};
    for (int f = 0; f < 6; f++) {
        int xx = x + ox[f], yy = y + oy[f], zz = z + oz[f];
        int t = wget(xx, yy, zz);
        if (!t)
            continue;
        if (t == SAND || t == GRAVEL)
            world_addtick(xx, yy, zz, t, 2);
        else if (t == WATER || t == LAVA) { /* lava+water -> stone */
        } else if (t == STILLWATER || t == STILLLAVA) {
            wset_raw(xx, yy, zz, t - 1, wdata(xx, yy, zz));
            world_addtick(xx, yy, zz, t - 1, islava(t) ? 30 : 5);
        } else if (T_shape[t] == SH_CROSS || t == CROPS || t == MELONSTEM) {
            if (!cansurvive(t, xx, yy, zz)) {
                droptile(t, xx, yy, zz, wdata(xx, yy, zz));
                wset(xx, yy, zz, 0, 0);
            }
        } else if (t == TORCH) {
            int b = wget(xx, yy - 1, zz);
            if (!tile_solidblock(b) && !tile_solidblock(wget(xx - 1, yy, zz)) &&
                !tile_solidblock(wget(xx + 1, yy, zz)) && !tile_solidblock(wget(xx, yy, zz - 1)) &&
                !tile_solidblock(wget(xx, yy, zz + 1))) {
                droptile(TORCH, xx, yy, zz, 0);
                wset(xx, yy, zz, 0, 0);
            }
        } else if (t == SNOWLAYER) {
            int b = wget(xx, yy - 1, zz);
            if (!T_opaque[b]) {
                wset(xx, yy, zz, 0, 0);
            }
        }
    }
}
static void randtick(int id, int x, int y, int z) {
    switch (id) {
        case GRASS:
            if (wlight(x, y + 1, z) < 4 && T_opaque[wget(x, y + 1, z)]) {
                if (RNDI(4) == 0)
                    wset(x, y, z, DIRT, 0);
            } else if (wlight(x, y + 1, z) >= 9) {
                int xx = x + RNDI(3) - 1, yy = y + RNDI(5) - 3, zz = z + RNDI(3) - 1;
                if (wget(xx, yy, zz) == DIRT && wlight(xx, yy + 1, zz) >= 4 &&
                    !T_opaque[wget(xx, yy + 1, zz)])
                    wset(xx, yy, zz, GRASS, 0);
            }
            break;
        case SAPLING:
            if (wlight(x, y + 1, z) >= 9 && RNDI(7) == 0) { /* grow tree */
                int d = wdata(x, y, z) & 3;
                wset(x, y, z, 0, 0);
                extern void gen_tree(int, int, int, int);
                gen_tree(x, y, z, d);
            }
            break;
        case CROPS:
            if (wlight(x, y, z) >= 9) {
                int a = wdata(x, y, z);
                if (a < 7 && RNDI(25) == 0)
                    wset_raw(x, y, z, CROPS, a + 1);
            }
            break;
        case MELONSTEM: {
            if (wlight(x, y + 1, z) < 9)
                break;
            int a = wdata(x, y, z);
            if (a < 7) {
                if (RNDI(25) == 0)
                    wset_raw(x, y, z, MELONSTEM, a + 1);
            } else {
                static const int dx[4] = {-1, 1, 0, 0}, dz[4] = {0, 0, -1, 1};
                for (int i = 0; i < 4; i++) {
                    int xx = x + dx[i], zz = z + dz[i], b = wget(xx, y - 1, zz);
                    if (wget(xx, y, zz) == 0 && (b == FARMLAND || b == DIRT || b == GRASS)) {
                        wset(xx, y, zz, MELON, 0);
                        break;
                    }
                }
            }
            break;
        }
        case FARMLAND: {
            int wet = 0;
            for (int dx = -4; dx <= 4 && !wet; dx++)
                for (int dz = -4; dz <= 4 && !wet; dz++)
                    if (iswater(wget(x + dx, y, z + dz)) || iswater(wget(x + dx, y + 1, z + dz)))
                        wet = 1;
            if (wet)
                wset_raw(x, y, z, FARMLAND, 7);
            else {
                int m = wdata(x, y, z);
                if (m > 0)
                    wset_raw(x, y, z, FARMLAND, m - 1);
                else if (wget(x, y + 1, z) != CROPS)
                    wset(x, y, z, DIRT, 0);
            }
            break;
        }
        case SNOWLAYER:
        case SNOW:
            if (wblk(x, y, z) > 11)
                wset(x, y, z, 0, 0);
            break;
        case ICE:
            if (wblk(x, y, z) > 11 - 3)
                wset(x, y, z, STILLWATER, 0);
            break;
        case LEAVES:
            if (RNDI(50) == 0) {
                int found = 0;
                for (int dx = -2; dx <= 2 && !found; dx++)
                    for (int dy = -2; dy <= 2 && !found; dy++)
                        for (int dz = -2; dz <= 2; dz++)
                            if (wget(x + dx, y + dy, z + dz) == LOG) {
                                found = 1;
                                break;
                            }
                if (!found) {
                    droptile(LEAVES, x, y, z, wdata(x, y, z));
                    wset(x, y, z, 0, 0);
                }
            }
            break;
        case CACTUS:
        case REEDS: {
            int max = id == CACTUS ? 3 : 3;
            if (wget(x, y + 1, z) == 0) {
                int h = 1;
                while (wget(x, y - h, z) == id)
                    h++;
                if (h < max) {
                    int a = wdata(x, y, z);
                    if (a >= 15) {
                        wset(x, y + 1, z, id, 0);
                        wset_raw(x, y, z, id, 0);
                    } else
                        wset_raw(x, y, z, id, a + 1);
                }
            }
            break;
        }
    }
}
void world_tick(void) {
    L.time++;
    if ((L.time & 15) == 0) {
        fx t = FXI((int)(L.time % 19200)) / 19200; /* day fraction */
        fx c = FX(1) - (fcos(t * 360) * 2 + FX(0.5));
        if (c < 0)
            c = 0;
        if (c > FX(0.8))
            c = FX(0.8);
        int d = FXINT(c * 11);
        if (d != L.skydark) {
            L.skydark = d;
        }
    }
    /* pending ticks (max 100) */
    int n = 0;
    while (L.tkN > 0 && L.tkTime[0] <= L.time && n < 100) {
        int p = L.tkPos[0], id = L.tkId[0];
        L.tkN--;
        for (int j = 0; j < L.tkN; j++) {
            L.tkPos[j] = L.tkPos[j + 1];
            L.tkId[j] = L.tkId[j + 1];
            L.tkTime[j] = L.tkTime[j + 1];
        }
        int x = p & 255, z = (p >> 8) & 255, y = (p >> 16) & 127;
        if (wget(x, y, z) == id) {
            if (id == WATER || id == LAVA)
                liquid_tick(id, x, y, z);
            else if (id == SAND || id == GRAVEL) {
                int b = wget(x, y - 1, z);
                if (b == 0 || iswater(b) || islava(b)) {
                    Ent* e = ent_spawn(E_FALLING, FXI(x) + FX(0.5), FXI(y) + FX(0.5),
                                       FXI(z) + FX(0.5));
                    if (e) {
                        e->item = id;
                        e->aux = wdata(x, y, z);
                    }
                }
            }
        }
        n++;
    }
    /* random ticks: chunks around player, 20 each */
    int pcx = FXINT(P->x) >> 4, pcz = FXINT(P->z) >> 4;
    for (int cx = pcx - 4; cx <= pcx + 4; cx++)
        for (int cz = pcz - 4; cz <= pcz + 4; cz++) {
            if (abs(cx - pcx) + abs(cz - pcz) > 4)
                continue;
            if (cx < 0 || cz < 0 || cx >= 16 || cz >= 16)
                continue;
            for (int k = 0; k < 20; k++) {
                int v = RNDI(1 << 30);
                int x = (v & 15), z = (v >> 8) & 15, y = (v >> 16) & 127;
                int id = wget(cx * 16 + x, y, cz * 16 + z);
                if (id == GRASS || id == SAPLING || id == CROPS || id == MELONSTEM ||
                    id == FARMLAND || id == SNOWLAYER || id == SNOW || id == ICE || id == LEAVES ||
                    id == CACTUS || id == REEDS)
                    randtick(id, cx * 16 + x, y, cz * 16 + z);
            }
        }
    /* furnace tile entities */
    for (int i = 0; i < MAXTE; i++) {
        TE* te = &L.tes[i];
        if (te->type != 2)
            continue;
        int waslit = te->burn > 0;
        if (te->burn > 0)
            te->burn--;
        int res = smelt_result(te->s[0].id, te->s[0].aux);
        int can = res && te->s[0].count > 0 &&
                  (te->s[2].id == 0 || (te->s[2].id == (res & 0xFFFF) && te->s[2].count < 64));
        if (te->burn == 0 && can) {
            int f = fuel_time(te->s[1].id);
            if (f > 0) {
                te->burn = te->lit = f;
                if (--te->s[1].count <= 0)
                    te->s[1].id = 0;
            }
        }
        if (te->burn > 0 && can) {
            if (++te->cook >= 200) {
                te->cook = 0;
                if (te->s[2].id == 0) {
                    te->s[2].id = res & 0xFFFF;
                    te->s[2].aux = res >> 16;
                    te->s[2].count = 1;
                } else
                    te->s[2].count++;
                if (--te->s[0].count <= 0)
                    te->s[0].id = 0;
            }
        } else
            te->cook = 0;
        int lit = te->burn > 0;
        if (lit != waslit) {
            int d = wdata(te->x, te->y, te->z);
            wset_raw(te->x, te->y, te->z, lit ? FURNACELIT : FURNACE, d);
            world_relight_at(te->x, te->y, te->z);
        }
        L.dirty[(te->x >> 4) | ((te->z >> 4) << 4)] = 1;
    }
}
/* ---- explosion ---- */
void world_explode(fx cx, fx cy, fx cz, fx r, int src) {
    snd_play_at("explode", cx, cy, cz, 100);
    int blow[512][3], nb = 0;
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 16; j++)
            for (int k = 0; k < 16; k++) {
                if (i != 0 && i != 15 && j != 0 && j != 15 && k != 0 && k != 15)
                    continue;
                fx dx = FXI(i) / 15 * 2 - FX(1), dy = FXI(j) / 15 * 2 - FX(1),
                   dz = FXI(k) / 15 * 2 - FX(1);
                fx d = flength(dx, dy, dz);
                if (!d)
                    continue;
                dx = fdiv(dx, d);
                dy = fdiv(dy, d);
                dz = fdiv(dz, d);
                fx pow = fmul(r, FX(0.7) + fmul(RND(), FX(0.6)));
                fx px = cx, py = cy, pz = cz;
                while (pow > 0) {
                    int bx = FXINT(px), by = FXINT(py), bz = FXINT(pz);
                    int t = wget(bx, by, bz);
                    if (t > 0)
                        pow -= fmul(T_resist[t] / 5 + FX(0.3), FX(0.3));
                    if (pow > 0 && nb < 512) {
                        int dup = 0;
                        for (int q = 0; q < nb; q++)
                            if (blow[q][0] == bx && blow[q][1] == by && blow[q][2] == bz) {
                                dup = 1;
                                break;
                            }
                        if (!dup) {
                            blow[nb][0] = bx;
                            blow[nb][1] = by;
                            blow[nb][2] = bz;
                            nb++;
                        }
                    }
                    px += fmul(dx, FX(0.3));
                    py += fmul(dy, FX(0.3));
                    pz += fmul(dz, FX(0.3));
                    pow -= FX(0.225);
                }
            }
    /* damage entities */
    fx r2 = r * 2;
    for (int i = 0; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (!e->type || e->removed || (src >= 0 && i == src))
            continue;
        fx xa = e->x - cx, ya = e->y - cy, za = e->z - cz;
        fx dist = fdiv(flength(xa, ya, za), r2);
        if (dist > FX(1))
            continue;
        fx inv = fdiv(FX(1), flength(xa, ya, za) + 1);
        xa = fmul(xa, inv);
        ya = fmul(ya, inv);
        za = fmul(za, inv);
        fx pw = fmul(FX(1) - dist, FX(0.8));
        ent_hurt(e, FXINT(fmul((fmul(pw, pw) + pw) * 4, r) + FX(1)), 0);
        e->vx += fmul(xa, pw);
        e->vy += fmul(ya, pw);
        e->vz += fmul(za, pw);
    }
    for (int q = 0; q < nb; q++) {
        int bx = blow[q][0], by = blow[q][1], bz = blow[q][2];
        int t = wget(bx, by, bz);
        if ((q & 7) == 0)
            spawn_explode(FXI(bx) + FX(0.5), FXI(by) + FX(0.5), FXI(bz) + FX(0.5));
        if (t > 0) {
            if (t == TNT) {
                Ent* e = ent_spawn(E_TNT, FXI(bx) + FX(0.5), FXI(by), FXI(bz) + FX(0.5));
                if (e)
                    e->fuse = 10 + RNDI(20);
                wset(bx, by, bz, 0, 0);
            } else {
                if (RND() < FX(0.3))
                    droptile(t, bx, by, bz, wdata(bx, by, bz));
                wset(bx, by, bz, 0, 0);
            }
        }
    }
}
