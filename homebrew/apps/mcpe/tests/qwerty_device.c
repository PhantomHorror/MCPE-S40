/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "../native/mc.h"

void s40_test_device(unsigned width, unsigned height, unsigned layout);

static void key(int code, int type, unsigned modifiers) {
    s40_event event = {S40_EVENT_KEYBOARD, type,
                      (int)((uint16_t)code | (modifiers << 24))};
    input_handle_event(&event);
}

void check_qwerty_device(void) {
    s40_test_device(320, 240, S40_INPUT_QWERTY);
    vid_init();
    input_init();
    assert(RW == 240 && RH == 180 && UI_W == 213);
    const uint32_t* panel = s40_display_open();
    world_reset();
    for (int x = 119; x < 137; x++)
        for (int z = 119; z < 137; z++)
            wset_raw(x, 63, z, STONE, 0);
    L.spawnX = L.spawnZ = 128;
    player_init(0);
    P->pitch = FX(90);
    for (int i = 0; i < 40; i++)
        ren_frame();
    for (int width = 160; width <= 320; width += 80) {
        vid_set_width(width);
        assert(RW == width && RH == width * 3 / 4);
        ren_frame();
        for (int y = RH / 4; y < RH * 3 / 4; y++)
            for (int x = RW / 4; x < RW * 3 / 4; x++)
                assert(ZB[y * RW + x] >= 408 && ZB[y * RW + x] <= 420);
        for (int i = 0; i < RW * RH; i++)
            FB[i] = (uint16_t)(i * 37u);
        vid_present();
        for (int y = 0; y < 240; y++)
            for (int x = 0; x < 320; x++) {
                uint16_t c = FB[(y * RH / 240) * RW + x * RW / 320];
                unsigned r = c >> 11, g = (c >> 5) & 63, b = c & 31;
                uint32_t argb = 0xff000000 | ((r * 8 + r / 4) << 16) |
                                ((g * 4 + g / 16) << 8) | (b * 8 + b / 4);
                assert(panel[y * 320 + x] == argb);
            }
        /* Landscape menu rectangles must cover the full width without stretching
         * portrait artwork; the lower-right edge must stay inside the buffer. */
        vid_clear(0);
        rect(0, 0, UI_W, UI_H, 0xffff);
        vid_present();
        for (int i = 0; i < 320 * 240; i++)
            assert(panel[i] == 0xffffffff);
    }
    vid_cycle_width(1);
    assert(RW == 160);
    vid_cycle_width(-1);
    assert(RW == 320);
    vid_set_width(180);
    assert(RW == 320);

    key('W', S40_KEY_DOWN, 0);
    key(' ', S40_KEY_DOWN, 0);
    key(S40_KEYCODE_UP, S40_KEY_DOWN, 0);
    assert(g_input.held == ((1u << A_FWD) | (1u << A_JUMP) | (1u << A_LOOKUP)));
    s40_input_begin_frame(&g_input);
    key('1', S40_KEY_DOWN, 2); /* Fn ends printable holds, keeps the D-pad. */
    assert(g_input.held == (1u << A_LOOKUP));
    assert(g_input.released == ((1u << A_FWD) | (1u << A_JUMP)));
    key(S40_KEYCODE_UP, S40_KEY_UP, 2);
    key('Z', S40_KEY_DOWN, 0);
    key(S40_KEYCODE_SELECT, S40_KEY_DOWN, 0);
    key('z', S40_KEY_UP, 0);
    assert(g_input.held == (1u << A_MINE));
    key(S40_KEYCODE_SELECT, S40_KEY_UP, 0);
    key('w', S40_KEY_DOWN, 0);
    key(S40_KEYCODE_LINE_FEED, S40_KEY_DOWN, 0);
    assert(g_input.held == ((1u << A_FWD) | (1u << A_USE)));
    key('x', S40_KEY_DOWN, 0);
    key(S40_KEYCODE_RETURN, S40_KEY_UP, 0);
    assert(g_input.held == ((1u << A_FWD) | (1u << A_USE)));
    key('x', S40_KEY_UP, 0);
    key('w', S40_KEY_UP, 0);
    const int keys[] = {'s', 'a', 'd', 'x', 'q', 'r', 'e', 'c', S40_KEYCODE_SHIFT};
    const int actions[] = {A_BACK, A_LEFT, A_RIGHT, A_USE, A_PREV, A_NEXT, A_INV, A_CRAFT, A_SNEAK};
    for (unsigned i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        key(keys[i], S40_KEY_DOWN, 0);
        assert(g_input.held == (1u << actions[i]));
        key(keys[i], S40_KEY_UP, 0);
        assert(!g_input.held);
    }
    const int russian[] = {0x446, 0x44b, 0x444, 0x432, 0x439,
                           0x43a, 0x443, 0x44f, 0x447, 0x441};
    const int russian_actions[] = {A_FWD, A_BACK, A_LEFT, A_RIGHT, A_PREV,
                                   A_NEXT, A_INV, A_MINE, A_USE, A_CRAFT};
    for (unsigned i = 0; i < sizeof(russian) / sizeof(*russian); i++) {
        /* Shift changes the character case, never the physical held action. */
        key(russian[i] - 0x20, S40_KEY_DOWN, 0);
        assert(g_input.held == (1u << russian_actions[i]));
        key(russian[i], S40_KEY_UP, 0);
        assert(!g_input.held);
    }
    key(0x446, S40_KEY_DOWN, 0);
    key('W', S40_KEY_UP, 0);
    assert(!g_input.held); /* Releasing after a language switch must not stick. */

    ui_open(SCR_TITLE);
    ui_key(0x42b, 1); /* Russian S position, uppercase. */
    ui_key(0x44b, S40_KEY_UP);
    ui_key(0x42b, S40_KEY_REPEAT);
    ui_key(S40_KEYCODE_RETURN, 1);
    assert(g_screen == SCR_OPTIONS);
    ui_open(SCR_INV);
    ui_key(0x441, 1); /* Russian C position. */
    assert(g_screen == SCR_CRAFT);
    ui_open(SCR_CREATE);
    ui_key(S40_KEYCODE_LINE_FEED, 1);
    assert(g_screen == SCR_TEXT);
    ui_key(S40_KEYCODE_LINE_FEED, S40_KEY_REPEAT);
    assert(g_screen == SCR_TEXT);
    for (int i = 0; i < 5; i++)
        ui_key(S40_KEYCODE_DELETE, 1);
    const char* name = "Asha 302*";
    while (*name)
        ui_key(*name++, 1);
    ui_key(S40_KEYCODE_BACKSPACE, 1);
    assert(!strcmp(g_textbuf, "Asha 302"));
    ui_key('!', S40_KEY_DOWN);
    ui_key('!', S40_KEY_REPEAT);
    assert(!strcmp(g_textbuf, "Asha 302!!"));
    ui_key(S40_KEYCODE_BACKSPACE, S40_KEY_DOWN);
    ui_key(S40_KEYCODE_BACKSPACE, S40_KEY_REPEAT);
    ui_key(S40_KEYCODE_BACKSPACE, S40_KEY_UP);
    ui_key(S40_KEYCODE_BACKSPACE, S40_KEY_REPEAT);
    assert(!strcmp(g_textbuf, "Asha 302"));
    ui_key(0x446, 1);
    assert(!strcmp(g_textbuf, "Asha 302")); /* Control aliases must not type Latin text. */
    ui_key(S40_KEYCODE_RETURN, 1);
    assert(g_screen == SCR_CREATE);
    ui_key(S40_KEYCODE_RETURN, S40_KEY_REPEAT);
    assert(g_screen == SCR_CREATE);
    ui_key(S40_KEYCODE_SELECT, 1);
    assert(!strcmp(g_textbuf, "Asha 302"));
    ui_key(S40_KEYCODE_SELECT, 1);
    ui_key('s', 1);
    ui_key('s', 1);
    ui_key(S40_KEYCODE_RETURN, 1);
    assert(g_screen == SCR_TEXT && g_textcb == 1);
    ui_key('4', 1);
    ui_key('2', 1);
    ui_key('x', 1);
    assert(!strcmp(g_textbuf, "42"));
    ui_key(S40_KEYCODE_RETURN, 1);
    assert(g_screen == SCR_CREATE);

    s40_test_device(240, 320, S40_INPUT_KEYPAD);
    vid_init();
    input_init();
    assert(input_control_key(0x446) == 0x446); /* Keypad input is unchanged. */
    ui_open(SCR_TITLE);
    world_reset();
}
