/* SPDX-License-Identifier: MIT */
/* Candidate enumeration only: no firmware imports, allocation, bindings, or
 * device layouts. Java supplies mapped spans and applies semantic validators.
 * A page ends between aligned words, with enough room for every filter's two
 * halfword-aligned hits. Filters and request fields mirror ScanAccelerator.
 */
#include <stdint.h>

enum { MASK = 1, SELF_POINTER, POINTER_INITIAL, THUMB_BACKEDGE };
enum { MAX_FILTERS = 64, BUCKETS = 256 };
struct filter {
    uint32_t kind, a, b, c;
};
struct hit {
    uint32_t filter, address;
};
struct request {
    uint32_t version, start, bytes, cursor;
    const struct filter* filters;
    uint32_t filter_words;
    struct hit* output;
    uint32_t capacity, count, status;
};

static uint32_t word(uint32_t address) { return *(const uint32_t*)(uintptr_t)address; }
static uint32_t half(uint32_t address) { return *(const uint16_t*)(uintptr_t)address; }
static struct hit* emit(struct hit* out, unsigned filter, uint32_t address) {
    out->filter = filter;
    out->address = address;
    return out + 1;
}

static int backedge(uint32_t start, uint32_t bytes, uint32_t at, uint32_t ins, uint32_t maximum) {
    if ((ins & 0xf800) != 0xe000 || !(ins & 0x400))
        return 0;
    int32_t delta = (int32_t)((ins & 0x7ff) << 21) >> 20;
    uint32_t target = at + 4 + (uint32_t)delta;
    if (target - start > bytes - 4 || target >= at || at - target >= maximum)
        return 0;
    uint32_t call = word(target & ~3);
    if (target & 2)
        call = (call >> 16) | (half(target + 2) << 16);
    uint32_t suffix = (call >> 16) & 0xf800;
    return (call & 0xf800) == 0xf000 && (suffix == 0xf800 || suffix == 0xe800);
}

/* Name prefixes and native-table keys use only aligned masked words. Select
 * this short loop once per request, rather than testing disabled instruction
 * and pointer predicates for every word in a metadata pass. */
static struct hit* mask_words(uint32_t* position, uint32_t end, const struct filter* filters,
                              const uint8_t* heads, const uint8_t* next, struct hit* out,
                              struct hit* limit) {
    uint32_t at = *position;
    while (at < end && out <= limit) {
        uint32_t value = word(at);
        for (unsigned id = heads[value & 255]; id; id = next[id - 1]) {
            const struct filter* f = filters + id - 1;
            if ((value & f->a) == f->b)
                out = emit(out, id - 1, at);
        }
        at += 4;
    }
    *position = at;
    return out;
}

void search_scan(struct request* r) {
    /* One-based byte links cover all 64 filters and keep these tables small.
     * Word-only queries never enter the halfword bucket. Special predicates
     * have separate lists, avoiding a type switch for every ROM word. */
    uint8_t aligned[BUCKETS], cross[BUCKETS];
    uint8_t aligned_next[MAX_FILTERS], cross_next[MAX_FILTERS], next[MAX_FILTERS];
    unsigned slow = 0, self = 0, pointer = 0, branch = 0;
    unsigned n = r->filter_words / 4;
    r->count = r->status = 0;
    if (r->version != 1 || !n || n > MAX_FILTERS || r->filter_words != n * 4 ||
        ((r->start | r->bytes | r->cursor) & 3) || r->cursor > r->bytes || r->capacity < 2 * n ||
        r->bytes > UINT32_MAX - r->start)
        return;
    for (unsigned i = 0; i < BUCKETS; ++i)
        aligned[i] = cross[i] = 0;
    const struct filter* filters = r->filters;
    unsigned cross_count = 0;
    for (unsigned i = 0; i < n; ++i) {
        const struct filter* f = filters + i;
        if (f->kind < MASK || f->kind > THUMB_BACKEDGE ||
            (f->kind == MASK && f->c != 2 && f->c != 4))
            return;
        unsigned id = i + 1;
        if (f->kind == MASK && (f->a & 255) == 255) {
            unsigned bucket = f->b & 255;
            aligned_next[i] = aligned[bucket];
            aligned[bucket] = (uint8_t)id;
            if (f->c == 2) {
                cross_next[i] = cross[bucket];
                cross[bucket] = (uint8_t)id;
                ++cross_count;
            }
        } else if (f->kind == MASK) {
            next[i] = (uint8_t)slow;
            slow = id;
        } else if (f->kind == SELF_POINTER) {
            next[i] = (uint8_t)self;
            self = id;
        } else if (f->kind == POINTER_INITIAL) {
            next[i] = (uint8_t)pointer;
            pointer = id;
        } else {
            next[i] = (uint8_t)branch;
            branch = id;
        }
    }
    const uint32_t start = r->start, bytes = r->bytes, end = start + bytes;
    uint32_t at = start + r->cursor;
    struct hit *out = r->output, *limit = out + r->capacity - 2 * n;
    if (!(cross_count | slow | self | pointer | branch)) {
        out = mask_words(&at, end, filters, aligned, aligned_next, out, limit);
    } else
        while (at < end && out <= limit) {
            uint32_t value = word(at);
            for (unsigned id = aligned[value & 255]; id; id = aligned_next[id - 1]) {
                const struct filter* f = filters + id - 1;
                if ((value & f->a) == f->b)
                    out = emit(out, id - 1, at);
            }
            unsigned bucket;
            if (cross_count && (bucket = cross[(value >> 16) & 255]) != 0) {
                uint32_t candidate = value >> 16;
                if (end - at >= 6)
                    candidate |= half(at + 4) << 16;
                for (unsigned id = bucket; id; id = cross_next[id - 1]) {
                    const struct filter* f = filters + id - 1;
                    if ((!(f->a >> 16) || end - at >= 6) && (candidate & f->a) == f->b)
                        out = emit(out, id - 1, at + 2);
                }
            }
            for (unsigned id = slow; id; id = next[id - 1]) {
                const struct filter* f = filters + id - 1;
                if ((value & f->a) == f->b)
                    out = emit(out, id - 1, at);
                if (f->c == 2) {
                    uint32_t candidate = value >> 16;
                    if (end - at >= 6)
                        candidate |= half(at + 4) << 16;
                    if ((!(f->a >> 16) || end - at >= 6) && (candidate & f->a) == f->b)
                        out = emit(out, id - 1, at + 2);
                }
            }
            if (value == at)
                for (unsigned id = self; id; id = next[id - 1])
                    out = emit(out, id - 1, at);
            for (unsigned id = pointer; id; id = next[id - 1]) {
                const struct filter* f = filters + id - 1;
                if (value - f->a < f->b && *(const uint8_t*)(uintptr_t)value == f->c)
                    out = emit(out, id - 1, at);
            }
            /* Most words are neither a backwards Thumb branch nor a candidate
             * call-loop edge. Do not enter the bounded instruction check for them. */
            if ((value & 0xfc00) == 0xe400)
                for (unsigned id = branch; id; id = next[id - 1])
                    if (backedge(start, bytes, at, value & 65535, filters[id - 1].a))
                        out = emit(out, id - 1, at);
            if ((value & 0xfc000000) == 0xe4000000)
                for (unsigned id = branch; id; id = next[id - 1])
                    if (backedge(start, bytes, at + 2, value >> 16, filters[id - 1].a))
                        out = emit(out, id - 1, at + 2);
            at += 4;
        }
    r->count = (uint32_t)(out - r->output);
    r->cursor = at - start;
    r->status = 1;
}
