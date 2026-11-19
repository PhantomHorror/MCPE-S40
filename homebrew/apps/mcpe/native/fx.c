/* SPDX-License-Identifier: MIT */
#include <math.h>

#include "mc.h"

static int16_t SINT[4096]; /* Q12 */
JR g_rng;

void fx_init(void) {
    /* one-time double use at init is allowed; no float in frame code */
    for (int i = 0; i < 4096; i++)
        SINT[i] = (int16_t)(sin(i * (2.0 * 3.14159265358979 / 4096.0)) * 4096.0);
    for (int i = 0; i < 16; i++) {
        double v = 1.0 - i / 15.0;
        double b = (1.0 - v) / (v * 3.0 + 1.0) * 0.85 + 0.15;
        BRF[i] = FX(b);
        BR[i] = (uint8_t)(b * 255.0);
    }
    jr_seed(&g_rng, 1234567);
}
fx fsin(fx deg) {
    int idx = (int)((int64_t)deg * 4096 / (360 * 65536)) & 4095; /* 4096/360*65536 */
    return (fx)SINT[idx] * 16;
}
fx fcos(fx deg) { return fsin(deg + FX(90)); }
static fx isqrt64(uint64_t n) {
    uint64_t r = 0, b = 1ULL << 62;
    while (b > n)
        b >>= 2;
    while (b) {
        if (n >= r + b) {
            n -= r + b;
            r = (r >> 1) + b;
        } else
            r >>= 1;
        b >>= 2;
    }
    return (fx)r;
}
fx fsqrt(fx v) { return v > 0 ? isqrt64((uint64_t)v * 65536) : 0; }
fx flength(fx x, fx y, fx z) { return isqrt64(fsq(x) + fsq(y) + fsq(z)); }
fx fatan2(fx y, fx x) {
    if (!x)
        return y > 0 ? FX(90) : (y < 0 ? FX(-90) : 0);
    fx ax = abs(x), ay = abs(y);
    fx t = ax >= ay ? fdiv(ay, ax) : fdiv(ax, ay);
    fx a = fmul(t, FX(45) + fmul(FX(15.64), FX(1) - t));
    if (ay > ax)
        a = FX(90) - a;
    if (x < 0)
        a = FX(180) - a;
    return y < 0 ? -a : a;
}
/* MT19937 (32-bit, matches Gen.Rnd) */
void mt_seed(MT* m, int s) {
    m->mt[0] = s;
    for (int i = 1; i < 624; i++)
        m->mt[i] = 1812433253 * (m->mt[i - 1] ^ (m->mt[i - 1] >> 30)) + i;
    m->mti = 624;
}
int mt_next(MT* m) {
    if (m->mti >= 624) {
        int kk;
        uint32_t y;
        for (kk = 0; kk < 624 - 397; kk++) {
            y = (m->mt[kk] & 0x80000000) | (m->mt[kk + 1] & 0x7fffffff);
            m->mt[kk] = m->mt[kk + 397] ^ (y >> 1) ^ ((y & 1) ? 0x9908b0df : 0);
        }
        for (; kk < 623; kk++) {
            y = (m->mt[kk] & 0x80000000) | (m->mt[kk + 1] & 0x7fffffff);
            m->mt[kk] = m->mt[kk - 227] ^ (y >> 1) ^ ((y & 1) ? 0x9908b0df : 0);
        }
        y = (m->mt[623] & 0x80000000) | (m->mt[0] & 0x7fffffff);
        m->mt[623] = m->mt[396] ^ (y >> 1) ^ ((y & 1) ? 0x9908b0df : 0);
        m->mti = 0;
    }
    uint32_t y = m->mt[m->mti++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680;
    y ^= (y << 15) & 0xefc60000;
    y ^= y >> 18;
    return y;
}
fx mt_float(MT* m) { return (fx)((uint32_t)mt_next(m) >> 16); } /* /2^24 in Q16 */
/* java.util.Random LCG */
void jr_seed(JR* r, int64_t s) { r->s = (s ^ 0x5DEECE66DLL) & ((1LL << 48) - 1); }
static int jr_next(JR* r, int bits) {
    r->s = (r->s * 0x5DEECE66DLL + 0xBLL) & ((1LL << 48) - 1);
    return (int)(r->s >> (48 - bits));
}
int jr_int(JR* r, int n) {
    if (n <= 0)
        return 0;
    if ((n & -n) == n)
        return (int)(((int64_t)n * jr_next(r, 31)) >> 31);
    int b, v;
    do {
        b = jr_next(r, 31);
        v = b % n;
    } while ((uint32_t)b - v + (n - 1) > INT32_MAX);
    return v;
}
fx jr_float(JR* r) { return (fx)(jr_next(r, 24) >> 8); }

void* xmalloc(size_t n) {
    void* p = malloc(n);
    if (!p)
        s40_error("Out of memory (%u bytes)", (unsigned)n);
    return p;
}
void* xrealloc(void* p, size_t n) {
    void* q = realloc(p, n);
    if (!q)
        s40_error("Out of memory (realloc %u)", (unsigned)n);
    return q;
}
