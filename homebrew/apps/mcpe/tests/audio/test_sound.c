/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "mc.h"

Ent* P;
uint8_t BR[16];
fx BRF[16];
void s40_error(const char* format, ...) {
    (void)format;
    abort();
}
static int16_t tone[1600], captured[2048];
const SndDef SOUNDS[] = {{"tone", tone, 1600}};
const unsigned SOUND_COUNT = 1;
static int binds, opens, closes, writes, opened;
static int bind_ok = 1, open_ok = 1, write_limit = 2048;
static unsigned queued, capture_count;

int s40_audio_bind_device(void) {
    ++binds;
    return bind_ok;
}
int s40_audio_open(const s40_audio_format* format) {
    assert(format->rate == 11025 && format->channels == 1);
    ++opens;
    opened = open_ok;
    return opened ? 1 : -1;
}
void s40_audio_close(void) {
    assert(opened);
    ++closes;
    opened = 0;
    queued = 0;
}
unsigned s40_audio_queued(void) { return queued; }
int s40_audio_write(const int16_t* pcm, unsigned frames) {
    assert(opened);
    ++writes;
    if (write_limit < 0)
        return -1;
    if (frames > (unsigned)write_limit)
        frames = write_limit;
    assert(capture_count + frames <= sizeof(captured) / sizeof(*captured));
    memcpy(captured + capture_count, pcm, frames * sizeof(*pcm));
    capture_count += frames;
    queued += frames;
    write_limit -= frames;
    return frames;
}

int main(void) {
    for (unsigned i = 0; i < sizeof(tone) / sizeof(*tone); ++i)
        tone[i] = 1000 + i;
    /* A saved Sound off setting must not touch the native audio backend. */
    g_sound_on = 0;
    snd_init();
    snd_play("tone", 100);
    snd_frame();
    assert(!binds && !opens && !writes && !closes);

    g_sound_on = 1;
    write_limit = 0;
    snd_frame();
    assert(binds == 1 && opens == 1);
    /* Start from a fresh stream, then leave both mixed PCM and a voice pending. */
    snd_init();
    snd_play("tone", 100);
    write_limit = 3;
    snd_frame();
    assert(capture_count == 3 && captured[0] == 1000 && captured[2] == 1002);
    g_sound_on = 0;
    snd_frame();
    assert(closes == 2 && !opened);
    int stopped_writes = writes;
    snd_frame();
    assert(writes == stopped_writes);

    g_sound_on = 1;
    capture_count = 0;
    write_limit = 2048;
    snd_frame();
    assert(opens == 3 && capture_count == 1323);
    for (unsigned i = 0; i < capture_count; ++i)
        assert(captured[i] == 0);

    /* A device write failure closes once and does not reopen every frame. */
    queued = 0;
    write_limit = -1;
    snd_frame();
    assert(closes == 3 && !opened);
    stopped_writes = writes;
    snd_frame();
    assert(opens == 3 && writes == stopped_writes);
    g_sound_on = 0;
    snd_frame();
    g_sound_on = 1;
    open_ok = 0;
    snd_frame();
    snd_frame();
    assert(opens == 4 && closes == 3);
    g_sound_on = 0;
    snd_frame();
    g_sound_on = 1;
    bind_ok = 0;
    snd_frame();
    snd_frame();
    assert(binds == 5 && opens == 4);
    snd_close();
    puts("Sound setting, pending mixer data and backend failure recovery passed.");
    return 0;
}
