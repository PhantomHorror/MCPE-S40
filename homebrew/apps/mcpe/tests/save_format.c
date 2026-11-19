/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../native/mc.h"

void check_save_format(const char* root) {
    char dir[160], level[200], chunks[200], first[200], second[200];
    snprintf(dir, sizeof(dir), "%s/legacy", root);
    snprintf(level, sizeof(level), "%s/level.dat", dir);
    snprintf(chunks, sizeof(chunks), "%s/chunks.dat", dir);
    snprintf(first, sizeof(first), "%s/world0.sav", dir);
    snprintf(second, sizeof(second), "%s/world1.sav", dir);
    assert(mkdir(dir, 0777) == 0);

    /* One indexed legacy chunk, with an odd-indexed metadata nibble. */
    FILE* f = fopen(level, "wb");
    uint8_t nbt[] = {3, 0, 0, 0, 4, 0, 0, 0, 10, 0, 0, 0};
    assert(f && fwrite(nbt, 1, sizeof(nbt), f) == sizeof(nbt) && !fclose(f));
    f = fopen(chunks, "wb");
    uint8_t table[4096] = {21, 1};
    assert(f && fwrite(table, 1, sizeof(table), f) == sizeof(table));
    int idx = (5 << 11) | (9 << 7) | 63;
    assert(!fseek(f, 4096 + 4 + idx, SEEK_SET) && fputc(WOOL, f) == WOOL);
    assert(!fseek(f, 4096 + 4 + 32768 + idx / 2, SEEK_SET) && fputc(0xd0, f) == 0xd0);
    assert(!fseek(f, 4096 + 21 * 4096 - 1, SEEK_SET) && fputc(0, f) == 0 && !fclose(f));
    assert(store_load("legacy"));
    assert(wget(5, 63, 9) == WOOL && wdata(5, 63, 9) == 13);

    /* A failed migration must leave the original files available. */
    assert(!mkdir(first, 0777));
    assert(!store_save() && access(chunks, F_OK) == 0);
    assert(!rmdir(first) && store_save());
    assert(access(chunks, F_OK) != 0 && access(level, F_OK) != 0);
    struct stat st;
    assert(!stat(first, &st) && st.st_size < 32768);

    /* A newer footer whose declared size exceeds the payload cannot shadow
     * the committed snapshot. */
    uint8_t torn_end[] = {'M', 'C', 'W', '1', 0, 0x80, 0, 0, 2, 0, 0, 0};
    f = fopen(second, "wb");
    assert(f && fwrite(nbt, 1, sizeof(nbt), f) == sizeof(nbt));
    assert(fwrite(torn_end, 1, sizeof(torn_end), f) == sizeof(torn_end) && !fclose(f));
    world_reset();
    assert(store_load("legacy") && wget(5, 63, 9) == WOOL && wdata(5, 63, 9) == 13);
    wset_raw(255, 127, 255, LOG, 2);
    L.time = 6400;
    world_addtick(4, 12, 15, WATER, 8);
    assert(store_save());
    world_reset();
    assert(store_load("legacy") && wget(255, 127, 255) == LOG && wdata(255, 127, 255) == 2);
    assert(L.time == 6400 && L.tkN == 1 && L.tkId[0] == WATER && L.tkTime[0] == 6408);
    assert(access(first, F_OK) != 0 && access(second, F_OK) == 0);
    worlds_scan();
    assert(g_worldn == 1 && !strcmp(g_worlds[0].folder, "legacy"));
    store_delete("legacy");
    world_reset();
}
