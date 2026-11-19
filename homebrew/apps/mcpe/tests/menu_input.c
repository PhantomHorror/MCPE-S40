/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "../native/mc.h"

void s40_test_events(const s40_event* events, unsigned count);
unsigned s40_test_events_left(void);
unsigned s40_test_present_count(void);

void check_menu_input(void) {
    input_init();
    ui_open(SCR_TITLE);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_DOWN);
    assert(g_screen == SCR_WORLDS);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_REPEAT);
    assert(g_screen == SCR_WORLDS);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_UP);
    ui_key(S40_KEYCODE_SOFT_RIGHT, S40_KEY_DOWN);
    assert(g_screen == SCR_TITLE);
    ui_key(S40_KEYCODE_SOFT_RIGHT, S40_KEY_REPEAT);
    assert(g_screen == SCR_TITLE && g_running);
    ui_key(S40_KEYCODE_SOFT_RIGHT, S40_KEY_UP);

    /* Navigation repeats in its own screen, but ends on release. */
    ui_key(S40_KEYCODE_DOWN, S40_KEY_DOWN);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_REPEAT);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_UP);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_REPEAT);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_DOWN);
    assert(g_screen == SCR_CONTROLS);
    ui_key(S40_KEYCODE_SELECT, S40_KEY_REPEAT);
    assert(g_screen == SCR_CONTROLS);

    /* Exercise the real loop across two frames: Back returns to Title, its
     * repeats stay there, and only the next fresh press exits the game. */
    const s40_event events[] = {
        {S40_EVENT_KEYBOARD, S40_KEY_DOWN, S40_KEYCODE_SOFT_RIGHT},
        {S40_EVENT_KEYBOARD, S40_KEY_REPEAT, S40_KEYCODE_SOFT_RIGHT},
        {S40_EVENT_KEYBOARD, S40_KEY_UP, S40_KEYCODE_SOFT_RIGHT},
        {0, 0, 0},
        {S40_EVENT_KEYBOARD, S40_KEY_DOWN, S40_KEYCODE_SOFT_RIGHT},
    };
    s40_test_events(events, sizeof(events) / sizeof(*events));
    main_loop();
    assert(!g_running && !s40_test_events_left());
    assert(s40_test_present_count() == 1);
    g_running = 1;
    /* Restore the initial title selection for independent UI fixtures. */
    ui_open(SCR_TITLE);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_DOWN);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_UP);

    /* Arrow keys also activate boolean options: holding one must not toggle
     * Sound off and back on while trying to disable the audio backend. */
    ui_open(SCR_OPTIONS);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_DOWN);
    ui_key(S40_KEYCODE_DOWN, S40_KEY_UP);
    int previous_sound = g_opt_sound;
    ui_key(S40_KEYCODE_RIGHT, S40_KEY_DOWN);
    assert(g_opt_sound == !previous_sound);
    ui_key(S40_KEYCODE_RIGHT, S40_KEY_REPEAT);
    assert(g_opt_sound == !previous_sound);
    g_sound_on = g_opt_sound = previous_sound;
    ui_open(SCR_TITLE);
}
