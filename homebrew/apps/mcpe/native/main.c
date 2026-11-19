/* SPDX-License-Identifier: MIT */
#include "mc.h"
s40_input_state g_input;
int g_opt_renderdist = 48, g_opt_sound = 1, g_opt_peaceful = 0, g_opt_inverty = 0,
    g_opt_autojump = 1, g_opt_sens = 5, g_opt_card = 0;
static const s40_input_binding KEYPAD[] = {
        {'2', (1u << A_FWD)},
        {'8', (1u << A_BACK)},
        {'4', (1u << A_LEFT)},
        {'6', (1u << A_RIGHT)},
        {S40_KEYCODE_UP, (1u << A_LOOKUP)},
        {S40_KEYCODE_DOWN, (1u << A_LOOKDOWN)},
        {S40_KEYCODE_LEFT, (1u << A_TURNL)},
        {S40_KEYCODE_RIGHT, (1u << A_TURNR)},
        {S40_KEYCODE_SELECT, (1u << A_MINE)},
        {'5', (1u << A_JUMP)},
        {'1', (1u << A_MINE)},
        {'3', (1u << A_USE)},
        {'*', (1u << A_SNEAK)},
        {'7', (1u << A_PREV)},
        {'9', (1u << A_NEXT)},
        {'0', (1u << A_INV)},
        {'#', (1u << A_CRAFT)},
        {S40_KEYCODE_SOFT_RIGHT, (1u << A_PAUSE)},
        {S40_KEYCODE_SOFT_LEFT, (1u << A_INV)},
};
static const s40_input_binding QWERTY[] = {
        {'w', (1u << A_FWD)},
        {'s', (1u << A_BACK)},
        {'a', (1u << A_LEFT)},
        {'d', (1u << A_RIGHT)},
        {S40_KEYCODE_UP, (1u << A_LOOKUP)},
        {S40_KEYCODE_DOWN, (1u << A_LOOKDOWN)},
        {S40_KEYCODE_LEFT, (1u << A_TURNL)},
        {S40_KEYCODE_RIGHT, (1u << A_TURNR)},
        {S40_KEYCODE_SELECT, (1u << A_MINE)},
        {' ', (1u << A_JUMP)},
        {'z', (1u << A_MINE)},
        {'x', (1u << A_USE)},
        {S40_KEYCODE_RETURN, (1u << A_USE)},
        {S40_KEYCODE_SHIFT, (1u << A_SNEAK)},
        {'q', (1u << A_PREV)},
        {'r', (1u << A_NEXT)},
        {'e', (1u << A_INV)},
        {'c', (1u << A_CRAFT)},
        {S40_KEYCODE_SOFT_RIGHT, (1u << A_PAUSE)},
        {S40_KEYCODE_SOFT_LEFT, (1u << A_INV)},
};
void input_init(void) {
    unsigned layout = s40_input_layout();
    const s40_input_binding* bindings = layout == S40_INPUT_QWERTY ? QWERTY : KEYPAD;
    size_t count = layout == S40_INPUT_QWERTY ? sizeof(QWERTY) / sizeof(QWERTY[0])
                                            : sizeof(KEYPAD) / sizeof(KEYPAD[0]);
    s40_input_state_init(&g_input, layout, bindings, count);
}
int input_control_key(int key) {
    if (g_input.layout != S40_INPUT_QWERTY)
        return key;
    /* The native queue carries characters in the active keyboard language.
     * Match the Latin legends on the Asha's Russian keyboard for controls. */
    if (key >= 0x410 && key <= 0x42f)
        key += 0x20;
    switch (key) {
        case 0x446: return 'w'; /* ts */
        case 0x44b: return 's'; /* yeru */
        case 0x444: return 'a'; /* ef */
        case 0x432: return 'd'; /* ve */
        case 0x439: return 'q'; /* short i */
        case 0x43a: return 'r'; /* ka */
        case 0x443: return 'e'; /* u */
        case 0x44f: return 'z'; /* ya */
        case 0x447: return 'x'; /* che */
        case 0x441: return 'c'; /* es */
        default: return key;
    }
}
void input_handle_event(const s40_event* event) {
    s40_event control = *event;
    int key = input_control_key(s40_event_key(event));
    control.value = (int)(((uint32_t)event->value & 0xffff0000u) | (uint16_t)key);
    s40_input_handle(&g_input, &control);
}
void options_load(void) {
    FILE* f = store_open_options("r");
    if (!f)
        return;
    char l[64];
    while (fgets(l, 64, f)) {
        int v;
        char k[32];
        if (sscanf(l, "%31[^:]:%d", k, &v) == 2) {
            if (!strcmp(k, "dist"))
                g_opt_renderdist = iclamp(v, 32, 80);
            else if (!strcmp(k, "width"))
                vid_set_width(v);
            else if (!strcmp(k, "sound"))
                g_opt_sound = v;
            else if (!strcmp(k, "peace"))
                g_opt_peaceful = v;
            else if (!strcmp(k, "inverty"))
                g_opt_inverty = v;
            else if (!strcmp(k, "autojump"))
                g_opt_autojump = v;
            else if (!strcmp(k, "sens"))
                g_opt_sens = iclamp(v, 1, 10);
            else if (!strcmp(k, "card"))
                g_opt_card = v == 1;
        }
    }
    fclose(f);
    g_renderdist = g_opt_renderdist;
}
void options_save(void) {
    FILE* f = store_open_options("w");
    if (!f)
        return;
    fprintf(f, "dist:%d\nwidth:%d\nsound:%d\npeace:%d\ninverty:%d\nautojump:%d\nsens:%d\ncard:%d\n",
            g_opt_renderdist, RW, g_opt_sound, g_opt_peaceful, g_opt_inverty, g_opt_autojump,
            g_opt_sens, g_opt_card);
    fclose(f);
}
static void on_exit_save(void) {
    if (L.folder[0] && g_screen != SCR_TITLE)
        store_save();
    snd_close();
}
static uint32_t last_tick;
static int tick_acc;
static void handle_game_keys(void) {
    uint32_t pr = g_input.pressed;
    if (pr & (1u << A_PAUSE)) {
        if (g_screen == SCR_NONE)
            ui_open(SCR_PAUSE);
        return;
    }
    if (g_screen != SCR_NONE)
        return;
    if (pr & (1u << A_INV)) {
        ui_open(SCR_INV);
        return;
    }
    if (pr & (1u << A_CRAFT)) {
        if (!g_creative)
            ui_open(SCR_CRAFT);
        return;
    }
    if (pr & (1u << A_PREV)) {
        hotsel = (hotsel + HOT_N - 2) % (HOT_N - 1);
    }
    if (pr & (1u << A_NEXT)) {
        hotsel = (hotsel + 1) % (HOT_N - 1);
    }
    /* MCPE ignores the sneak toggle while creative flight is active; the held
     * key is still consumed by player_tick as the descend control. */
    if ((pr & (1u << A_SNEAK)) && !g_flying) {
        g_sneak = !g_sneak;
    }
    if (pr & (1u << A_USE)) {
        game_press_use();
    }
    if (pr & (1u << A_MINE)) {
        game_press_mine();
    }
    if ((g_input.released & (1u << A_MINE)) && !(g_input.held & (1u << A_MINE)))
        game_release_mine();
}
void main_loop(void) {
    last_tick = s40_uptime_ms();
    uint32_t jump_edges = 0;
    while (g_running) {
        s40_input_begin_frame(&g_input);
        s40_pump();
        s40_event ev;
        while (s40_poll_event(&ev)) {
            if (ev.category == S40_EVENT_FOCUS && ev.type == S40_FOCUS_LOST) {
                g_running = 0;
                break;
            }
            if (ev.category == S40_EVENT_KEYBOARD) {
                input_handle_event(&ev);
                int key = s40_event_key(&ev);
                if (g_screen != SCR_NONE)
                    ui_key(key, ev.type);
            }
        }
        if (!g_running)
            break;
        uint32_t now = s40_uptime_ms();
        uint32_t elapsed = now - last_tick;
        last_tick = now;
        tick_acc += elapsed > 300 ? 300 : (int)elapsed;
        if (g_screen == SCR_NONE)
            handle_game_keys();
        if (g_screen == SCR_NONE) {
            jump_edges |= g_input.pressed & (1u << A_JUMP);
            while (tick_acc >= 50 && g_screen == SCR_NONE) {
                g_input.pressed = jump_edges;
                jump_edges = 0;
                player_tick();
                world_tick();
                ents_tick();
                game_tick();
                ren_particles();
                if ((L.time % 6000) == 0 && L.folder[0])
                    store_save();
                tick_acc -= 50;
            }
        } else {
            tick_acc = 0;
            jump_edges = 0;
        }
        if (g_screen == SCR_NONE) {
            ren_frame();
            hud_render();
        } else if (g_screen == SCR_DEATH) {
            ren_frame();
            ui_render();
        } else
            ui_render();
        vid_present();
        snd_frame();
        s40_sleep_ms(1);
    }
}
int s40_app_main(void) {
    fx_init();
    tiles_init();
    vid_init();
    input_init();
    store_setroot();
    options_load();
    g_peaceful = g_opt_peaceful;
    g_sound_on = g_opt_sound;
    snd_init();
    s40_on_exit(on_exit_save, 0);
    uint32_t opt = s40_launch_options();
    if (opt & 2)
        g_opt_peaceful = g_peaceful = 1;
    ui_open(SCR_TITLE);
    main_loop();
    return 0;
}
