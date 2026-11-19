/* SPDX-License-Identifier: MIT */
#include <sys/stat.h>

#include "mc.h"
#ifdef MCPE_HOST
#define PHONE_DIR ""
#define CARD_DIR "card/"
#else
#define PHONE_DIR "C:/predefgallery/mcpe6300/"
/* Native filesys paths use E: for the memory card. D: is not a mounted
 * volume on the 6300/6303 classic. */
#define CARD_DIR "E:/games/mcpe6300/"
#endif
static const char* root = PHONE_DIR "worlds/";
static int active_card;
int store_is_card(void) { return active_card; }
void store_setroot(void) {
    active_card = g_opt_card;
    root = g_opt_card ? CARD_DIR "worlds/" : PHONE_DIR "worlds/";
    if (g_opt_card) {
#ifdef MCPE_HOST
        mkdir("card", 0777);
#else
        mkdir("E:/games", 0777);
        mkdir("E:/games/mcpe6300", 0777);
#endif
        mkdir(CARD_DIR "worlds", 0777);
    } else {
#ifndef MCPE_HOST
        mkdir("C:/predefgallery/mcpe6300", 0777);
#endif
        mkdir(PHONE_DIR "worlds", 0777);
    }
}
FILE* store_open_options(const char* mode) {
    FILE* f = fopen(PHONE_DIR "options.txt", mode);
#ifndef MCPE_HOST
    if (!f && mode[0] == 'r')
        f = fopen(CARD_DIR "options.txt", mode); /* preferences from older builds */
#endif
    return f;
}
int store_can_create(void) {
    char path[128];
    snprintf(path, sizeof(path), "%swrite.tmp", root);
    FILE* f = fopen(path, "wb");
    if (!f)
        return 0;
    int ok = fputc(0, f) != EOF;
    if (fclose(f) != 0)
        ok = 0;
    remove(path);
    return ok;
}
/* Keep autosaves attached to the open world even if the user changes their
 * library preference. An explicit copy changes destination only on success. */
int store_copy_to_other(void) {
    int previous_card = active_card, previous_preference = g_opt_card;
    char previous_folder[sizeof(L.folder)];
    strcpy(previous_folder, L.folder);
    g_opt_card = !active_card;
    store_setroot();
    if (store_can_create()) {
        store_new_folder();
        if (store_save()) {
            options_save();
            return 1;
        }
    }
    strcpy(L.folder, previous_folder);
    g_opt_card = previous_card;
    store_setroot();
    g_opt_card = previous_preference;
    return 0;
}
static int folder_ok(const char* name) {
    return name[0] && strlen(name) < sizeof(L.folder) && strcmp(name, ".") && strcmp(name, "..") &&
           !strchr(name, '/') && !strchr(name, 92) && !strchr(name, ':');
}
static FILE* open_level(const char* folder, int* compact);
void store_new_folder(void) {
    char base[32];
    snprintf(base, sizeof(base), "%s", folder_ok(L.folder) ? L.folder : "World");
    for (int i = 1; i <= 10000; i++) {
        if (i == 1)
            snprintf(L.folder, sizeof(L.folder), "%s", base);
        else
            snprintf(L.folder, sizeof(L.folder), "%s %d", base, i);
        int compact;
        FILE* f = open_level(L.folder, &compact);
        if (!f)
            return;
        fclose(f);
    }
    s40_error("Could not choose a new world folder");
}
static void trim_line(char* line) {
    char* end = strchr(line, 10);
    if (end)
        *end = 0;
    end = strchr(line, 13);
    if (end)
        *end = 0;
}
static int finish_write(FILE* file) {
    int ok = !ferror(file);
    return fclose(file) == 0 && ok;
}
static fx f32fx(uint32_t bits) {
    float value;
    memcpy(&value, &bits, sizeof(value));
    if (!(value >= -32768.0f && value < 32768.0f))
        return 0;
    return (fx)(value * 65536.0f);
}
static uint32_t fxf32(fx value) {
    float real = (float)value / 65536.0f;
    uint32_t bits;
    memcpy(&bits, &real, sizeof(bits));
    return bits;
}
/* NBT writer (little endian) */
typedef struct {
    uint8_t* b;
    int n, cap;
} NB;
static void nb_u8(NB* o, int v) {
    if (o->n >= o->cap) {
        o->cap = o->cap ? o->cap * 2 : 4096;
        o->b = xrealloc(o->b, o->cap);
    }
    o->b[o->n++] = v;
}
static void nb_i16(NB* o, int v) {
    nb_u8(o, v);
    nb_u8(o, v >> 8);
}
static void nb_i32(NB* o, int v) {
    nb_u8(o, v);
    nb_u8(o, v >> 8);
    nb_u8(o, v >> 16);
    nb_u8(o, v >> 24);
}
static void nb_i64(NB* o, int64_t v) {
    nb_i32(o, (int)v);
    nb_i32(o, (int)(v >> 32));
}
static void nb_str(NB* o, const char* s) {
    int n = strlen(s);
    nb_i16(o, n);
    for (int i = 0; i < n; i++)
        nb_u8(o, s[i]);
}
static void nb_tag(NB* o, int type, const char* name) {
    nb_u8(o, type);
    nb_str(o, name);
}
static void nb_byte(NB* o, const char* n, int v) {
    nb_tag(o, 1, n);
    nb_u8(o, v);
}
static void nb_short(NB* o, const char* n, int v) {
    nb_tag(o, 2, n);
    nb_i16(o, v);
}
static void nb_int(NB* o, const char* n, int v) {
    nb_tag(o, 3, n);
    nb_i32(o, v);
}
static void nb_long(NB* o, const char* n, int64_t v) {
    nb_tag(o, 4, n);
    nb_i64(o, v);
}
static void nb_string(NB* o, const char* n, const char* v) {
    nb_tag(o, 8, n);
    nb_str(o, v);
}
static void nb_end(NB* o) { nb_u8(o, 0); }
/* NBT reader */
typedef struct {
    uint8_t* b;
    int p, n;
} NR;
static int nr_u8(NR* i) {
    if (i->p < 0 || i->p >= i->n)
        s40_error("Truncated world data");
    return i->b[i->p++];
}
static int nr_i16(NR* i) {
    unsigned lo = nr_u8(i);
    return (int16_t)(lo | ((unsigned)nr_u8(i) << 8));
}
static int nr_i32(NR* i) {
    uint32_t lo = (uint16_t)nr_i16(i);
    return (int32_t)(lo | ((uint32_t)(uint16_t)nr_i16(i) << 16));
}
static int64_t nr_i64(NR* i) {
    uint64_t lo = (uint32_t)nr_i32(i);
    return (int64_t)(lo | ((uint64_t)(uint32_t)nr_i32(i) << 32));
}
static fx nr_f32(NR* i) { return f32fx(nr_i32(i)); }
static void nr_str(NR* i, char* out, int max) {
    int n = (uint16_t)nr_i16(i);
    for (int k = 0; k < n; k++) {
        int c = nr_u8(i);
        if (k < max - 1)
            out[k] = c;
    }
    out[MIN(n, max - 1)] = 0;
}
static void nr_skip(NR* i, int type);
static void nr_comp(NR* i, void (*cb)(NR*, int, const char*)) {
    for (;;) {
        int t = nr_u8(i);
        if (t == 0)
            break;
        char name[64];
        nr_str(i, name, 64);
        if (cb)
            cb(i, t, name);
        else
            nr_skip(i, t);
    }
}
static void nr_skip(NR* i, int type) {
    switch (type) {
        case 1:
            nr_u8(i);
            break;
        case 2:
            nr_i16(i);
            break;
        case 3:
        case 5:
            nr_i32(i);
            break;
        case 4:
            nr_i64(i);
            break;
        case 6:
            nr_i64(i);
            break;
        case 8: {
            char t[256];
            nr_str(i, t, 256);
        } break;
        case 7: {
            int n = nr_i32(i);
            if (n < 0 || n > i->n - i->p)
                s40_error("Invalid byte array");
            i->p += n;
        } break;
        case 9: {
            int t = nr_u8(i);
            int n = nr_i32(i);
            if (n < 0 || n > i->n - i->p)
                s40_error("Invalid tag list");
            for (int k = 0; k < n; k++)
                nr_skip(i, t);
        } break;
        case 10:
            nr_comp(i, 0);
            break;
        case 11: {
            int n = nr_i32(i);
            if (n < 0 || n > (i->n - i->p) / 4)
                s40_error("Invalid integer array");
            i->p += n * 4;
        } break;
    }
}
/* ---- world index ---- */
/* Filesystem rename is copy-and-unlink on these phones. Write the inactive
 * slot and append its generation and exact payload length only after all
 * payload writes succeed. An interrupted write leaves the active slot intact. */
static uint32_t le32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t* p, uint32_t n) {
    p[0] = n;
    p[1] = n >> 8;
    p[2] = n >> 16;
    p[3] = n >> 24;
}
static void slot_path(char path[200], const char* base, int slot) {
    snprintf(path, 200, "%s%d.sav", base, slot);
}
static int read_footer(const char* path, const char* magic, uint32_t* generation) {
    FILE* f = fopen(path, "rb");
    if (!f)
        return 0;
    uint8_t end[12];
    long length = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    int ok = length >= (long)sizeof(end) && fseek(f, length - (long)sizeof(end), SEEK_SET) == 0 &&
             fread(end, 1, sizeof(end), f) == sizeof(end) && !memcmp(end, magic, 4) &&
             le32(end + 4) == (uint32_t)(length - sizeof(end));
    fclose(f);
    if (ok)
        *generation = le32(end + 8);
    return ok;
}
static int active_slot(const char* base, const char* magic, uint32_t* generation) {
    int active = -1;
    *generation = 0;
    for (int slot = 0; slot < 2; slot++) {
        char path[200];
        slot_path(path, base, slot);
        uint32_t gen;
        if (read_footer(path, magic, &gen) && (active < 0 || (int32_t)(gen - *generation) > 0)) {
            active = slot;
            *generation = gen;
        }
    }
    return active;
}
static int write_footer(FILE* f, const char* magic, uint32_t generation) {
    long length = ftell(f);
    uint8_t end[12];
    memcpy(end, magic, 4);
    put32(end + 4, (uint32_t)length);
    put32(end + 8, generation);
    return length >= 0 && !ferror(f) && fwrite(end, 1, sizeof(end), f) == sizeof(end);
}
static FILE* open_level(const char* folder, int* compact) {
    char base[160], path[200];
    snprintf(base, sizeof(base), "%s%s/world", root, folder);
    uint32_t generation;
    int slot = active_slot(base, "MCW1", &generation);
    *compact = slot >= 0;
    if (*compact)
        slot_path(path, base, slot);
    else
        snprintf(path, sizeof(path), "%s%s/level.dat", root, folder);
    return fopen(path, "rb");
}
typedef struct {
    char names[32][40];
    int count;
} Catalog;
static int read_catalog(Catalog* cat, const char* base, int slot) {
    cat->count = 0;
    char path[200];
    if (slot < 0) {
        snprintf(path, sizeof(path), "%sworlds.txt", root);
        FILE* f = fopen(path, "r");
        if (!f)
            return 1;
        char line[64];
        while (cat->count < 32 && fgets(line, sizeof(line), f)) {
            trim_line(line);
            if (folder_ok(line))
                strcpy(cat->names[cat->count++], line);
        }
        int ok = !ferror(f);
        fclose(f);
        return ok;
    }
    slot_path(path, base, slot);
    FILE* f = fopen(path, "rb");
    if (!f)
        return 0;
    int n = fgetc(f);
    int ok = n >= 0 && n <= 32 && fread(cat->names, 40, n, f) == (size_t)n;
    fclose(f);
    for (int i = 0; ok && i < n; i++)
        ok = cat->names[i][39] == 0 && folder_ok(cat->names[i]);
    if (ok)
        cat->count = n;
    return ok;
}
static int index_change(const char* folder, int add) {
    Catalog cat = {0};
    char base[160], path[200];
    snprintf(base, sizeof(base), "%scatalog", root);
    uint32_t generation;
    int active = active_slot(base, "MCI1", &generation);
    if (!read_catalog(&cat, base, active))
        return 0;
    int i = 0;
    while (i < cat.count && strcmp(cat.names[i], folder))
        i++;
    if (add) {
        if (i < cat.count)
            return 1;
        if (cat.count == 32)
            return 0;
        memmove(cat.names + 1, cat.names, 40 * cat.count);
        cat.count++;
        memset(cat.names[0], 0, 40);
        strcpy(cat.names[0], folder);
    } else {
        if (i == cat.count)
            return 1;
        cat.count--;
        memmove(cat.names + i, cat.names + i + 1, 40 * (cat.count - i));
    }
    slot_path(path, base, active == 0 ? 1 : 0);
    FILE* f = fopen(path, "wb");
    if (!f)
        return 0;
    int ok = fputc(cat.count, f) != EOF &&
             fwrite(cat.names, 40, cat.count, f) == (size_t)cat.count &&
             write_footer(f, "MCI1", generation + 1);
    uint32_t verified;
    if (!finish_write(f) || !ok || !read_footer(path, "MCI1", &verified) ||
        verified != generation + 1) {
        remove(path);
        return 0;
    }
    return 1;
}
void worlds_scan(void) {
    g_worldn = 0;
    Catalog cat;
    char base[160];
    snprintf(base, sizeof(base), "%scatalog", root);
    uint32_t generation;
    int slot = active_slot(base, "MCI1", &generation);
    if (!read_catalog(&cat, base, slot))
        return;
    for (int i = 0; i < cat.count; i++) {
        const char* l = cat.names[i];
        int compact;
        FILE* lf = open_level(l, &compact);
        if (!lf)
            continue;
        WorldInfo* w = &g_worlds[g_worldn];
        strcpy(w->folder, l);
        snprintf(w->name, sizeof(w->name), "%s", l);
        w->gametype = 0;
        uint8_t hdr[8];
        if (fread(hdr, 1, sizeof(hdr), lf) != sizeof(hdr)) {
            fclose(lf);
            continue;
        }
        int len = (int)le32(hdr + 4);
        if (len <= 0 || len > 65536) {
            fclose(lf);
            continue;
        }
        uint8_t* d = xmalloc(len);
        int complete = fread(d, 1, len, lf) == (size_t)len;
        fclose(lf);
        if (!complete || d[0] != 10) {
            free(d);
            continue;
        }
        NR nr = {d, 1, len};
        char name[64];
        nr_str(&nr, name, sizeof(name));
        int t;
        while ((t = nr_u8(&nr)) != 0) {
            nr_str(&nr, name, sizeof(name));
            if (t == 8 && !strcmp(name, "LevelName"))
                nr_str(&nr, w->name, sizeof(w->name));
            else if (t == 3 && !strcmp(name, "GameType"))
                w->gametype = nr_i32(&nr);
            else
                nr_skip(&nr, t);
        }
        free(d);
        g_worldn++;
    }
}
/* ---- save ---- */
static int save_level_dat(FILE* f) {
    NB o = {0, 0, 0};
    nb_u8(&o, 10);
    nb_str(&o, ""); /* root compound */
    nb_long(&o, "RandomSeed", L.seed);
    nb_int(&o, "GameType", L.gametype);
    nb_int(&o, "SpawnX", L.spawnX);
    nb_int(&o, "SpawnY", L.spawnY);
    nb_int(&o, "SpawnZ", L.spawnZ);
    nb_long(&o, "Time", L.time);
    nb_long(&o, "LastPlayed", s40_uptime_ms() / 1000);
    nb_string(&o, "LevelName", L.name);
    nb_int(&o, "StorageVersion", 3);
    nb_int(&o, "Platform", 2);
    nb_tag(&o, 11, "PendingTicks");
    nb_i32(&o, L.tkN * 4);
    for (int i = 0; i < L.tkN; i++) {
        nb_i32(&o, L.tkPos[i]);
        nb_i32(&o, L.tkId[i]);
        nb_i64(&o, L.tkTime[i]);
    }
    /* player */
    nb_tag(&o, 10, "Player");
    nb_tag(&o, 9, "Pos");
    nb_u8(&o, 5);
    nb_i32(&o, 3);
    nb_i32(&o, fxf32(P->x));
    nb_i32(&o, fxf32(P->y + FX(1.62)));
    nb_i32(&o, fxf32(P->z));
    nb_tag(&o, 9, "Rotation");
    nb_u8(&o, 5);
    nb_i32(&o, 2);
    nb_i32(&o, fxf32(P->yaw));
    nb_i32(&o, fxf32(P->pitch));
    nb_short(&o, "Health", g_health);
    nb_short(&o, "Air", g_air);
    nb_byte(&o, "Flying", g_flying);
    nb_byte(&o, "Sneaking", g_sneak);
    int occupied = 0;
    for (int i = 0; i < INV_N; i++)
        if (inv[i].id)
            occupied++;
    nb_tag(&o, 9, "Inventory");
    nb_u8(&o, 10);
    nb_i32(&o, occupied + HOT_N - 1);
    for (int i = 0; i < HOT_N - 1; i++) {
        nb_byte(&o, "Slot", i);
        nb_short(&o, "id", 255);
        nb_byte(&o, "Count", 255);
        nb_short(&o, "Damage", hotlink[i] < 0 ? -1 : 9 + hotlink[i]);
        nb_end(&o);
    }
    for (int i = 0; i < INV_N; i++) {
        if (!inv[i].id)
            continue;
        nb_byte(&o, "Slot", i + 9);
        nb_short(&o, "id", inv[i].id);
        nb_byte(&o, "Count", inv[i].count);
        nb_short(&o, "Damage", inv[i].aux);
        nb_end(&o);
    }
    nb_tag(&o, 9, "Armor");
    nb_u8(&o, 10);
    nb_i32(&o, 4);
    for (int i = 0; i < 4; i++) {
        nb_short(&o, "id", g_armor[i]);
        nb_byte(&o, "Count", !!g_armor[i]);
        nb_short(&o, "Damage", g_armordmg[i]);
        nb_end(&o);
    }
    nb_int(&o, "SelectedInventorySlot", hotsel);
    nb_end(&o); /* player */
    nb_end(&o); /* root */
    uint8_t h[8] = {3, 0, 0, 0};
    put32(h + 4, o.n);
    int ok = fwrite(h, 1, sizeof(h), f) == sizeof(h) && fwrite(o.b, 1, o.n, f) == (size_t)o.n;
    free(o.b);
    return ok;
}
/* Only blocks and their metadata are world state. Both light maps are derived
 * on load. Store each 16x16x4 section in its existing paletted form, then
 * encode repeated bytes across an entire chunk (particularly sparse ore). */
enum { MAX_CHUNK_DATA = 32 * ((2 + 1024) + (2 + 512)) };
typedef struct {
    uint8_t* data;
    int capacity;
} ChunkBuffer;
static int packed_bound(int n) { return n + (n + 127) / 128 + 1; }
static void reserve_chunk(ChunkBuffer* buf, int n) {
    if (n > buf->capacity) {
        buf->capacity = (n + 1023) & ~1023;
        buf->data = xrealloc(buf->data, buf->capacity + packed_bound(buf->capacity));
    }
}
static int section_bytes(int bits, int maxbits) {
    return 2 + (bits == maxbits ? 0 : 1 << bits) + (bits << 7);
}
static int pack_bytes(const uint8_t* data, int n, uint8_t* packed) {
    int i = 0, out = 0;
    while (i < n) {
        int run = 1;
        while (run < 128 && run < n - i && data[i + run] == data[i])
            run++;
        if (run >= 3) {
            packed[out++] = 0x80 | (run - 1);
            packed[out++] = data[i];
            i += run;
        } else {
            int start = i++;
            while (i < n && i - start < 128 &&
                   !(i + 2 < n && data[i] == data[i + 1] && data[i] == data[i + 2]))
                i++;
            packed[out++] = i - start - 1;
            memcpy(packed + out, data + start, i - start);
            out += i - start;
        }
    }
    return out;
}
static int unpack_bytes(const uint8_t* packed, int n, uint8_t* data, int capacity) {
    int i = 0, out = 0;
    while (i < n) {
        int control = packed[i++], count = (control & 127) + 1;
        if (count > capacity - out)
            return 0;
        if (control & 128) {
            if (i == n)
                return 0;
            memset(data + out, packed[i++], count);
        } else {
            if (count > n - i)
                return 0;
            memcpy(data + out, packed + i, count);
            i += count;
        }
        out += count;
    }
    return out;
}
static int save_chunk(FILE* f, int chunk, ChunkBuffer* buf) {
    Pal* layers[] = {&L.blocks, &L.data};
    int required = 0;
    for (int k = 0; k < 2; k++) {
        Pal* layer = layers[k];
        for (int s = chunk * 32; s < (chunk + 1) * 32; s++) {
            const uint8_t* e = layer->enc[s];
            required += e ? section_bytes(e[0], layer->maxbits) : 2;
        }
    }
    reserve_chunk(buf, required);
    uint8_t* data = buf->data;
    uint8_t* packed = data + buf->capacity;
    int n = 0;
    for (int k = 0; k < 2; k++) {
        Pal* layer = layers[k];
        for (int s = chunk * 32; s < (chunk + 1) * 32; s++) {
            const uint8_t* e = layer->enc[s];
            if (e) {
                int length = section_bytes(e[0], layer->maxbits);
                memcpy(data + n, e, length);
                n += length;
            } else {
                data[n++] = 0;
                data[n++] = layer->uni[s];
            }
        }
    }
    int length = pack_bytes(data, n, packed);
    uint8_t header[4] = {n, n >> 8, length, length >> 8};
    return fwrite(header, 1, sizeof(header), f) == sizeof(header) &&
           fwrite(packed, 1, length, f) == (size_t)length;
}
static int load_chunk(FILE* f, int chunk, ChunkBuffer* buf) {
    uint8_t header[4];
    if (fread(header, 1, sizeof(header), f) != sizeof(header))
        return 0;
    int n = header[0] | (header[1] << 8), length = header[2] | (header[3] << 8);
    if (n < 128 || n > MAX_CHUNK_DATA || !length || length > packed_bound(n))
        return 0;
    reserve_chunk(buf, n);
    uint8_t* data = buf->data;
    uint8_t* packed = data + buf->capacity;
    if (fread(packed, 1, length, f) != (size_t)length || unpack_bytes(packed, length, data, n) != n)
        return 0;
    int pos = 0;
    Pal* layers[] = {&L.blocks, &L.data};
    for (int k = 0; k < 2; k++) {
        Pal* layer = layers[k];
        int limit = 1 << layer->maxbits;
        for (int s = chunk * 32; s < (chunk + 1) * 32; s++) {
            if (n - pos < 2)
                return 0;
            const uint8_t* src = data + pos;
            int bits = src[0];
            if (!bits) {
                if (src[1] >= limit)
                    return 0;
                layer->uni[s] = src[1];
                pos += 2;
                continue;
            }
            if (bits > layer->maxbits)
                return 0;
            int size = section_bytes(bits, layer->maxbits);
            if (size > n - pos)
                return 0;
            if (bits < layer->maxbits) {
                int capacity = 1 << bits;
                if (src[1] == 0 || src[1] > capacity)
                    return 0;
                for (int i = 0; i < capacity; i++)
                    if (src[2 + i] >= limit)
                        return 0;
            }
            uint8_t* e = xmalloc(size + 1);
            memcpy(e, src, size);
            e[size] = 0; /* two-byte access to the last bit-packed value */
            layer->enc[s] = e;
            pos += size;
        }
    }
    return pos == n;
}
static int compact_chunks(FILE* f, int writing) {
    ChunkBuffer buf = {0};
    int ok = 1;
    for (int ch = 0; ok && ch < 256; ch++) {
        ok = writing ? save_chunk(f, ch, &buf) : load_chunk(f, ch, &buf);
        if ((ch & 7) == 0)
            s40_pump();
    }
    free(buf.data);
    return ok;
}
static int save_entities(FILE* f) {
    NB o = {0, 0, 0};
    nb_u8(&o, 10);
    nb_str(&o, "");
    nb_tag(&o, 9, "Entities");
    nb_u8(&o, 10);
    int cnt = 0;
    for (int i = 1; i < MAXE; i++)
        if (L.ents[i].type)
            cnt++;
    nb_i32(&o, cnt);
    for (int i = 1; i < MAXE; i++) {
        Ent* e = &L.ents[i];
        if (!e->type)
            continue;
        int id = e->type == E_ITEM       ? 64
                 : e->type == E_TNT      ? 65
                 : e->type == E_FALLING  ? 66
                 : e->type == E_ARROW    ? 80
                 : e->type == E_PIG      ? 12
                 : e->type == E_COW      ? 11
                 : e->type == E_SHEEP    ? 13
                 : e->type == E_CHICKEN  ? 10
                 : e->type == E_ZOMBIE   ? 32
                 : e->type == E_SKELETON ? 34
                 : e->type == E_CREEPER  ? 33
                 : e->type == E_SPIDER   ? 35
                                         : 36;
        nb_int(&o, "id", id);
        nb_tag(&o, 9, "Pos");
        nb_u8(&o, 5);
        nb_i32(&o, 3);
        nb_i32(&o, fxf32(e->x));
        nb_i32(&o, fxf32(e->y + (e->type == E_ITEM ? FX(0.125) : 0)));
        nb_i32(&o, fxf32(e->z));
        nb_tag(&o, 9, "Motion");
        nb_u8(&o, 5);
        nb_i32(&o, 3);
        nb_i32(&o, fxf32(e->vx));
        nb_i32(&o, fxf32(e->vy));
        nb_i32(&o, fxf32(e->vz));
        nb_tag(&o, 9, "Rotation");
        nb_u8(&o, 5);
        nb_i32(&o, 2);
        nb_i32(&o, fxf32(e->yaw));
        nb_i32(&o, fxf32(e->pitch));
        if (e->type == E_ITEM) {
            nb_tag(&o, 10, "Item");
            nb_short(&o, "id", e->item);
            nb_byte(&o, "Count", e->count);
            nb_short(&o, "Damage", e->aux);
            nb_end(&o);
            nb_short(&o, "Age", e->age);
        } else if (e->type == E_TNT)
            nb_byte(&o, "Fuse", e->fuse);
        else
            nb_short(&o, "Health", e->hp);
        nb_end(&o);
    }
    nb_tag(&o, 9, "TileEntities");
    nb_u8(&o, 10);
    int tc = 0;
    for (int i = 0; i < MAXTE; i++)
        if (L.tes[i].type)
            tc++;
    nb_i32(&o, tc);
    for (int i = 0; i < MAXTE; i++) {
        TE* te = &L.tes[i];
        if (!te->type)
            continue;
        nb_string(&o, "id", te->type == 1 ? "Chest" : "Furnace");
        nb_int(&o, "x", te->x);
        nb_int(&o, "y", te->y);
        nb_int(&o, "z", te->z);
        nb_tag(&o, 9, "Items");
        nb_u8(&o, 10);
        int n = 0;
        for (int s = 0; s < 27; s++)
            if (te->s[s].id)
                n++;
        nb_i32(&o, n);
        for (int s = 0; s < 27; s++) {
            if (!te->s[s].id)
                continue;
            nb_byte(&o, "Slot", s);
            nb_short(&o, "id", te->s[s].id);
            nb_byte(&o, "Count", te->s[s].count);
            nb_short(&o, "Damage", te->s[s].aux);
            nb_end(&o);
        }
        if (te->type == 2) {
            nb_short(&o, "BurnTime", te->burn);
            nb_short(&o, "CookTime", te->cook);
        }
        nb_end(&o);
    }
    nb_end(&o);
    uint8_t h[12] = {'E', 'N', 'T', 0, 1};
    put32(h + 8, o.n);
    int ok = fwrite(h, 1, sizeof(h), f) == sizeof(h) && fwrite(o.b, 1, o.n, f) == (size_t)o.n;
    free(o.b);
    return ok;
}
static void remove_legacy(const char* dir) {
    const char* names[] = {"chunks.dat", "entities.dat", "level.dat"};
    char path[200];
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        remove(path);
    }
}
int store_save(void) {
    if (!P || !folder_ok(L.folder))
        return 0;
    char dir[128], base[160], path[200];
    snprintf(dir, sizeof(dir), "%s%s", root, L.folder);
    mkdir(dir, 0777);
    snprintf(base, sizeof(base), "%s/world", dir);
    uint32_t generation;
    int active = active_slot(base, "MCW1", &generation);
    slot_path(path, base, active == 0 ? 1 : 0);
    FILE* f = fopen(path, "wb");
    int ok = 0;
    if (f) {
        /* Publish the catalog entry before committing the first snapshot.
         * Scanning skips entries whose world is still being written. */
        ok = save_level_dat(f) && compact_chunks(f, 1) && save_entities(f) &&
             index_change(L.folder, 1) && write_footer(f, "MCW1", generation + 1);
        uint32_t verified;
        if (!finish_write(f) || !ok || !read_footer(path, "MCW1", &verified) ||
            verified != generation + 1)
            ok = 0;
        if (!ok)
            remove(path);
    }
    if (!ok) {
        msg("Save failed");
        return 0;
    }
    if (active >= 0) {
        slot_path(path, base, active);
        remove(path);
    }
    remove_legacy(dir);
    memset(L.dirty, 0, sizeof(L.dirty));
    return 1;
}
/* ---- load ---- */
static void import_chunk(int ch, const uint8_t* b, const uint8_t* d) {
    uint8_t ids[1024], data[1024];
    for (int sy = 0; sy < 32; sy++) {
        for (int c = 0; c < 1024; c++) {
            int idx = ((c >> 6) << 11) | (((c >> 2) & 15) << 7) | (sy << 2) | (c & 3);
            int id = b[idx];
            ids[c] = id && !T_exists[id] ? UPDATE1 : id;
            data[c] = (d[idx >> 1] >> ((idx & 1) * 4)) & 15;
        }
        world_set_section(&L.blocks, ch * 32 + sy, ids);
        world_set_section(&L.data, ch * 32 + sy, data);
    }
}
int store_load(const char* folder) {
    if (!folder_ok(folder))
        return 0;
    char saved_folder[40];
    snprintf(saved_folder, sizeof(saved_folder), "%s", folder);
    folder = saved_folder;
    char path[200];
    int compact;
    FILE* f = open_level(folder, &compact);
    if (!f)
        return 0;
    uint8_t hdr[8];
    if (fread(hdr, 1, 8, f) != 8) {
        fclose(f);
        return 0;
    }
    int len = (int)le32(hdr + 4);
    if (len <= 0 || len > 65536) {
        fclose(f);
        return 0;
    }
    uint8_t* d = xmalloc(len);
    int complete = fread(d, 1, len, f) == (size_t)len;
    if (!complete || !compact)
        fclose(f);
    if (!complete) {
        free(d);
        return 0;
    }
    world_reset();
    player_init(0);
    NR nr = {d, 0, len};
    if (nr_u8(&nr) != 10)
        s40_error("Invalid world root");
    char nm[64];
    nr_str(&nr, nm, 64);
    fx px = FX(128), py = FX(70), pz = FX(128);
    int havepos = 0;
    fx yaw = 0, pitch = 0;
    for (;;) {
        int t = nr_u8(&nr);
        if (t == 0)
            break;
        char name[64];
        nr_str(&nr, name, 64);
        if (t == 4 && !strcmp(name, "RandomSeed"))
            L.seed = nr_i64(&nr);
        else if (t == 3 && !strcmp(name, "GameType"))
            L.gametype = nr_i32(&nr);
        else if (t == 3 && !strcmp(name, "SpawnX"))
            L.spawnX = nr_i32(&nr);
        else if (t == 3 && !strcmp(name, "SpawnY"))
            L.spawnY = nr_i32(&nr);
        else if (t == 3 && !strcmp(name, "SpawnZ"))
            L.spawnZ = nr_i32(&nr);
        else if (t == 4 && !strcmp(name, "Time"))
            L.time = nr_i64(&nr);
        else if (t == 8 && !strcmp(name, "LevelName"))
            nr_str(&nr, L.name, 32);
        else if (t == 11 && !strcmp(name, "PendingTicks")) {
            int words = nr_i32(&nr);
            if (words < 0 || words > 512 * 4 || words % 4)
                s40_error("Invalid scheduled ticks");
            L.tkN = words / 4;
            for (int i = 0; i < L.tkN; i++) {
                L.tkPos[i] = nr_i32(&nr);
                L.tkId[i] = nr_i32(&nr);
                L.tkTime[i] = nr_i64(&nr);
            }
        } else if (t == 10 && !strcmp(name, "Player")) {
            for (;;) {
                int pt = nr_u8(&nr);
                if (pt == 0)
                    break;
                char pn[64];
                nr_str(&nr, pn, 64);
                if (pt == 9 && !strcmp(pn, "Pos")) {
                    nr_u8(&nr);
                    int n = nr_i32(&nr);
                    if (n >= 3) {
                        px = nr_f32(&nr);
                        py = nr_f32(&nr) - FX(1.62);
                        pz = nr_f32(&nr);
                        havepos = 1;
                        for (int k = 3; k < n; k++)
                            nr_f32(&nr);
                    }
                } else if (pt == 9 && !strcmp(pn, "Rotation")) {
                    if (nr_u8(&nr) != 5 || nr_i32(&nr) != 2)
                        s40_error("Invalid rotation");
                    yaw = nr_f32(&nr);
                    pitch = nr_f32(&nr);
                } else if (pt == 2 && !strcmp(pn, "Health"))
                    g_health = nr_i16(&nr);
                else if (pt == 2 && !strcmp(pn, "Air"))
                    g_air = iclamp(nr_i16(&nr), 0, 300);
                else if (pt == 1 && !strcmp(pn, "Flying"))
                    g_flying = nr_u8(&nr) != 0;
                else if (pt == 1 && !strcmp(pn, "Sneaking"))
                    g_sneak = nr_u8(&nr) != 0;
                else if (pt == 3 && !strcmp(pn, "SelectedInventorySlot"))
                    hotsel = iclamp(nr_i32(&nr), 0, HOT_N - 2);
                else if (pt == 9 && (!strcmp(pn, "Inventory") || !strcmp(pn, "Armor"))) {
                    int armor = !strcmp(pn, "Armor");
                    int links = 0;
                    if (nr_u8(&nr) != 10)
                        s40_error("Invalid inventory");
                    int n = nr_i32(&nr);
                    if (!armor) {
                        memset(inv, 0, sizeof(inv));
                        for (int i = 0; i < HOT_N; i++)
                            hotlink[i] = -1;
                    }
                    for (int k = 0; k < n; k++) {
                        int slot = 0, id = 0, cnt = 0, dmg = 0;
                        for (;;) {
                            int it = nr_u8(&nr);
                            if (it == 0)
                                break;
                            char in[64];
                            nr_str(&nr, in, 64);
                            if (it == 1 && !strcmp(in, "Slot"))
                                slot = nr_u8(&nr);
                            else if (it == 2 && !strcmp(in, "id"))
                                id = nr_i16(&nr);
                            else if (it == 1 && !strcmp(in, "Count"))
                                cnt = nr_u8(&nr);
                            else if (it == 2 && !strcmp(in, "Damage"))
                                dmg = nr_i16(&nr);
                            else
                                nr_skip(&nr, it);
                        }
                        if (armor) {
                            if (k < 4 && cnt && item_isarmor(id)) {
                                g_armor[k] = id;
                                g_armordmg[k] = dmg;
                            }
                        } else if (slot < HOT_N - 1 && id == 255 && cnt == 255) {
                            links = 1;
                            if (dmg >= 9 && dmg < 9 + INV_N)
                                hotlink[slot] = dmg - 9;
                        } else if (slot >= 9 && slot < 9 + INV_N && cnt && id > 0 && id < ITEM_N) {
                            inv[slot - 9] = (Slot){id, cnt, dmg};
                        }
                    }
                    if (!armor && !links) {
                        int h = 0;
                        for (int i = 0; i < INV_N && h < HOT_N - 1; i++)
                            if (inv[i].id)
                                hotlink[h++] = i;
                    }
                } else
                    nr_skip(&nr, pt);
            }
        } else
            nr_skip(&nr, t);
    }
    free(d);
    if (compact) {
        if (!compact_chunks(f, 0)) {
            fclose(f);
            world_reset();
            return 0;
        }
    } else {
        snprintf(path, sizeof(path), "%s%s/chunks.dat", root, folder);
        f = fopen(path, "rb");
        if (!f) {
            world_reset();
            return 0;
        }
        uint8_t table[4096];
        int ok = fread(table, 1, sizeof(table), f) == sizeof(table);
        uint8_t* ids = xmalloc(32768);
        uint8_t* meta = xmalloc(16384);
        for (int ch = 0; ok && ch < 256; ch++) {
            int cx = ch & 15, cz = ch >> 4;
            uint32_t sector = le32(table + (cx + cz * 32) * 4) >> 8;
            if (!sector)
                continue;
            ok = sector < 0x80000 && fseek(f, (long)sector * 4096 + 4, SEEK_SET) == 0 &&
                 fread(ids, 1, 32768, f) == 32768 && fread(meta, 1, 16384, f) == 16384;
            if (ok)
                import_chunk(ch, ids, meta);
            if ((ch & 15) == 0)
                s40_pump();
        }
        free(ids);
        free(meta);
        fclose(f);
        if (!ok) {
            world_reset();
            return 0;
        }
        snprintf(path, sizeof(path), "%s%s/entities.dat", root, folder);
        f = fopen(path, "rb");
    }
    world_relight_all();
    if (f) {
        uint8_t h[12];
        if (fread(h, 1, sizeof(h), f) != sizeof(h) || memcmp(h, "ENT", 4) || !le32(h + 8) ||
            le32(h + 8) >= 1000000) {
            fclose(f);
            world_reset();
            return 0;
        }
        int len = (int)le32(h + 8);
        {
            uint8_t* d = xmalloc(len);
            if (fread(d, 1, len, f) != (size_t)len || d[0] != 10) {
                fclose(f);
                free(d);
                world_reset();
                return 0;
            }
            NR nr = {d, 0, len};
            if (nr_u8(&nr) != 10)
                s40_error("Invalid world root");
            char nm[64];
            nr_str(&nr, nm, 64);
            for (;;) {
                int t = nr_u8(&nr);
                if (t == 0)
                    break;
                char name[64];
                nr_str(&nr, name, 64);
                if (t == 9 && !strcmp(name, "Entities")) {
                    nr_u8(&nr);
                    int n = nr_i32(&nr);
                    for (int k = 0; k < n; k++) {
                        int id = 0;
                        fx ex = 0, ey = 0, ez = 0;
                        int item = 0, cnt = 1, aux = 0, hp = 10, fuse = 80;
                        for (;;) {
                            int et = nr_u8(&nr);
                            if (et == 0)
                                break;
                            char en[64];
                            nr_str(&nr, en, 64);
                            if (et == 3 && !strcmp(en, "id"))
                                id = nr_i32(&nr);
                            else if (et == 9 && !strcmp(en, "Pos")) {
                                nr_u8(&nr);
                                int m = nr_i32(&nr);
                                ex = nr_f32(&nr);
                                ey = nr_f32(&nr);
                                ez = nr_f32(&nr);
                                for (int q = 3; q < m; q++)
                                    nr_f32(&nr);
                            } else if (et == 10 && !strcmp(en, "Item")) {
                                for (;;) {
                                    int it = nr_u8(&nr);
                                    if (it == 0)
                                        break;
                                    char in[64];
                                    nr_str(&nr, in, 64);
                                    if (it == 2 && !strcmp(in, "id"))
                                        item = nr_i16(&nr);
                                    else if (it == 1 && !strcmp(in, "Count"))
                                        cnt = nr_u8(&nr);
                                    else if (it == 2 && !strcmp(in, "Damage"))
                                        aux = nr_i16(&nr);
                                    else
                                        nr_skip(&nr, it);
                                }
                            } else if (et == 2 && !strcmp(en, "Health"))
                                hp = nr_i16(&nr);
                            else if (et == 1 && !strcmp(en, "Fuse"))
                                fuse = nr_u8(&nr);
                            else
                                nr_skip(&nr, et);
                        }
                        int type = id == 64   ? E_ITEM
                                   : id == 65 ? E_TNT
                                   : id == 66 ? E_FALLING
                                   : id == 80 ? E_ARROW
                                   : id == 12 ? E_PIG
                                   : id == 11 ? E_COW
                                   : id == 13 ? E_SHEEP
                                   : id == 10 ? E_CHICKEN
                                   : id == 32 ? E_ZOMBIE
                                   : id == 34 ? E_SKELETON
                                   : id == 33 ? E_CREEPER
                                   : id == 35 ? E_SPIDER
                                   : id == 36 ? E_PIGZOMBIE
                                              : 0;
                        if (type && (type != E_ITEM || (item > 0 && item < ITEM_N))) {
                            Ent* e = ent_spawn(type, ex, ey - (type == E_ITEM ? FX(0.125) : 0), ez);
                            if (e) {
                                e->item = item;
                                e->count = cnt;
                                e->aux = aux;
                                e->hp = hp;
                                e->fuse = fuse;
                            }
                        }
                    }
                } else if (t == 9 && !strcmp(name, "TileEntities")) {
                    nr_u8(&nr);
                    int n = nr_i32(&nr);
                    for (int k = 0; k < n; k++) {
                        char tid[32] = "";
                        int tx = 0, ty = 0, tz = 0;
                        TE tmp;
                        memset(&tmp, 0, sizeof(tmp));
                        for (;;) {
                            int et = nr_u8(&nr);
                            if (et == 0)
                                break;
                            char en[64];
                            nr_str(&nr, en, 64);
                            if (et == 8 && !strcmp(en, "id"))
                                nr_str(&nr, tid, 32);
                            else if (et == 3 && !strcmp(en, "x"))
                                tx = nr_i32(&nr);
                            else if (et == 3 && !strcmp(en, "y"))
                                ty = nr_i32(&nr);
                            else if (et == 3 && !strcmp(en, "z"))
                                tz = nr_i32(&nr);
                            else if (et == 9 && !strcmp(en, "Items")) {
                                nr_u8(&nr);
                                int m = nr_i32(&nr);
                                for (int q = 0; q < m; q++) {
                                    int slot = 0, id = 0, cnt = 0, dmg = 0;
                                    for (;;) {
                                        int it = nr_u8(&nr);
                                        if (it == 0)
                                            break;
                                        char in[64];
                                        nr_str(&nr, in, 64);
                                        if (it == 1 && !strcmp(in, "Slot"))
                                            slot = nr_u8(&nr);
                                        else if (it == 2 && !strcmp(in, "id"))
                                            id = nr_i16(&nr);
                                        else if (it == 1 && !strcmp(in, "Count"))
                                            cnt = nr_u8(&nr);
                                        else if (it == 2 && !strcmp(in, "Damage"))
                                            dmg = nr_i16(&nr);
                                        else
                                            nr_skip(&nr, it);
                                    }
                                    if (slot >= 0 && slot < 27 && id >= 0 && id < ITEM_N) {
                                        tmp.s[slot].id = id;
                                        tmp.s[slot].count = cnt;
                                        tmp.s[slot].aux = dmg;
                                    }
                                }
                            } else if (et == 2 && !strcmp(en, "BurnTime"))
                                tmp.burn = nr_i16(&nr);
                            else if (et == 2 && !strcmp(en, "CookTime"))
                                tmp.cook = nr_i16(&nr);
                            else
                                nr_skip(&nr, et);
                        }
                        for (int i = 0; i < MAXTE; i++)
                            if (!L.tes[i].type) {
                                L.tes[i] = tmp;
                                L.tes[i].type = (!strcmp(tid, "Chest")) ? 1 : 2;
                                L.tes[i].x = tx;
                                L.tes[i].y = ty;
                                L.tes[i].z = tz;
                                break;
                            }
                    }
                } else
                    nr_skip(&nr, t);
            }
            free(d);
        }
        fclose(f);
    }
    /* player */
    P = &L.ents[0];
    memset(P, 0, sizeof(*P));
    P->type = 1;
    P->bw = FX(0.6);
    P->bh = FX(1.8);
    P->yaw = yaw;
    P->pitch = pitch;
    g_creative = L.gametype == 1;
    if (havepos) {
        P->x = P->ox = px;
        P->y = P->oy = py;
        P->z = P->oz = pz;
    } else {
        P->x = P->ox = FXI(L.spawnX) + FX(0.5);
        P->z = P->oz = FXI(L.spawnZ) + FX(0.5);
        P->y = P->oy = FXI(wtop(L.spawnX, L.spawnZ));
    }
    strcpy(L.folder, folder);
    if (g_health <= 0)
        g_health = 20;
    ren_invalidate();
    return 1;
}
void store_delete(const char* folder) {
    if (!folder_ok(folder) || !index_change(folder, 0))
        return;
    char dir[128], base[160], path[200];
    snprintf(dir, sizeof(dir), "%s%s", root, folder);
    snprintf(base, sizeof(base), "%s/world", dir);
    for (int slot = 0; slot < 2; slot++) {
        slot_path(path, base, slot);
        remove(path);
    }
    remove_legacy(dir);
    remove(dir);
}
