/* SPDX-License-Identifier: MIT */
#include "mc.h"
int g_sound_on = 1;
static int audio_ok, sound_requested;
static unsigned offset, remaining;
#define VOICES 6
static struct {
    const int16_t* d;
    unsigned len, pos;
    int vol, prio;
} V[VOICES];
static int16_t mix[512];
void snd_init(void) {
    snd_close();
    sound_requested = !!g_sound_on;
    if (!sound_requested)
        return;
    if (!s40_audio_bind_device()) {
        audio_ok = 0;
        return;
    }
    s40_audio_format f = {11025, 1, 70, 160};
    audio_ok = s40_audio_open(&f) > 0;
}
static const SndDef* find(const char* name) {
    for (unsigned i = 0; i < SOUND_COUNT; i++)
        if (!strcmp(SOUNDS[i].name, name))
            return &SOUNDS[i];
    /* try base name without trailing digit */
    char base[32];
    snprintf(base, sizeof(base), "%s", name);
    int n = strlen(base);
    while (n > 0 && base[n - 1] >= '0' && base[n - 1] <= '9')
        base[--n] = 0;
    for (unsigned i = 0; i < SOUND_COUNT; i++) {
        char b[32];
        snprintf(b, sizeof(b), "%s", SOUNDS[i].name);
        int m = strlen(b);
        while (m > 0 && b[m - 1] >= '0' && b[m - 1] <= '9')
            b[--m] = 0;
        if (!strcmp(b, base))
            return &SOUNDS[i];
    }
    return 0;
}
void snd_play(const char* name, int vol) {
    if (!audio_ok || !g_sound_on)
        return;
    const SndDef* s = find(name);
    if (!s)
        return;
    int slot = -1, low = 1000;
    for (int i = 0; i < VOICES; i++) {
        if (!V[i].d) {
            slot = i;
            break;
        }
        if (V[i].prio < low) {
            low = V[i].prio;
            slot = i;
        }
    }
    V[slot].d = s->data;
    V[slot].len = s->len;
    V[slot].pos = 0;
    V[slot].vol = vol;
    V[slot].prio = vol;
}
void snd_play_at(const char* name, fx x, fx y, fx z, int vol) {
    fx dx = x - P->x, dy = y - P->y, dz = z - P->z;
    int64_t square = fsq(dx) + fsq(dy) + fsq(dz);
    if (square > fsq(FXI(16)))
        return;
    fx d = fsqrt((fx)(square >> 16));
    int v = vol - FXINT(d) * vol / 16;
    if (v > 0)
        snd_play(name, v);
}
static void mix_frames(int need) {
    for (int i = 0; i < need; i++) {
        int acc = 0;
        for (int v = 0; v < VOICES; v++) {
            if (!V[v].d)
                continue;
            if (V[v].pos >= V[v].len) {
                V[v].d = 0;
                continue;
            }
            acc += V[v].d[V[v].pos] * V[v].vol / 100;
            V[v].pos++;
        }
        if (acc > 32767)
            acc = 32767;
        if (acc < -32768)
            acc = -32768;
        mix[i] = acc;
    }
}
void snd_frame(void) {
    const unsigned target = 11025 * 120 / 1000;
    /* Retry a failed backend only after the user turns sound off and on. */
    if (sound_requested != !!g_sound_on)
        snd_init();
    if (!audio_ok)
        return;
    unsigned queued = s40_audio_queued();
    while (queued < target) {
        if (!remaining) {
            remaining = MIN(target - queued, 512);
            offset = 0;
            mix_frames(remaining);
        }
        int written = s40_audio_write(mix + offset, remaining);
        if (written < 0) {
            snd_close();
            return;
        }
        if (!written)
            return;
        offset += written;
        remaining -= written;
        queued += written;
    }
}
void snd_close(void) {
    if (audio_ok) {
        s40_audio_close();
        audio_ok = 0;
    }
    memset(V, 0, sizeof(V));
    offset = remaining = 0;
}
