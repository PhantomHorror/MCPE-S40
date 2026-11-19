/* SPDX-License-Identifier: MIT — host stub of the S40 runtime for logic tests. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "s40/audio.h"
#include "s40/display.h"
#include "s40/input.h"
#include "s40/runtime.h"
static uint32_t fb[240 * 320];
static unsigned display_width = 240, display_height = 320, input_layout = S40_INPUT_KEYPAD;
static const s40_event* queued_events;
static unsigned event_count, present_count;
void s40_test_events(const s40_event* events, unsigned count) {
    queued_events = events;
    event_count = count;
    present_count = 0;
}
unsigned s40_test_events_left(void) { return event_count; }
unsigned s40_test_present_count(void) { return present_count; }
void s40_test_device(unsigned width, unsigned height, unsigned layout) {
    assert(width * height <= sizeof(fb) / sizeof(*fb));
    display_width = width;
    display_height = height;
    input_layout = layout;
}
void s40_set_root(const char* path) { assert(chdir(path) == 0); }
uint32_t* s40_display_open(void) { return fb; }
unsigned s40_display_width(void) { return display_width; }
unsigned s40_display_height(void) { return display_height; }
void s40_display_present(void) { ++present_count; }
int s40_display_keep_awake(int e) {
    (void)e;
    return -1;
}
void s40_pump(void) {}
int s40_poll_event(s40_event* e) {
    if (!event_count)
        return 0;
    *e = *queued_events++;
    --event_count;
    /* A zero category ends this frame's event batch. */
    return e->category != 0;
}
static uint32_t uptime = 1000;
void s40_test_time(uint32_t ms) { uptime = ms; }
uint32_t s40_uptime_ms(void) { return uptime; }
void s40_sleep_ms(uint32_t d) { (void)d; }
unsigned s40_input_layout(void) { return input_layout; }
uint32_t s40_launch_options(void) { return 0; }
void s40_on_exit(void (*f)(void), int e) {
    (void)f;
    (void)e;
}
void s40_error(const char* f, ...) {
    va_list a;
    va_start(a, f);
    vfprintf(stderr, f, a);
    va_end(a);
    exit(1);
}
int s40_audio_bind_device(void) { return 0; }
int s40_audio_open(const s40_audio_format* f) {
    (void)f;
    return 0;
}
int s40_audio_write(const int16_t* s, unsigned n) {
    (void)s;
    (void)n;
    return 0;
}
unsigned s40_audio_queued(void) { return 0; }
void s40_audio_close(void) {}

#ifdef MCPE_BENCH_ARM
/* The freestanding benchmark has no writable filesystem. The shared menu
 * code references directory creation even though the timed path never saves. */
int mkdir(const char* path, mode_t mode) {
    (void)path;
    (void)mode;
    return -1;
}
#endif
