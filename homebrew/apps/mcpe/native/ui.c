/* SPDX-License-Identifier: MIT */
#include "mc.h"
int g_screen = SCR_TITLE;
int g_running = 1;
char g_textbuf[32];
int g_textcb;
WorldInfo g_worlds[32];
int g_worldn;
TE* g_open_te;
static int scroll;
static int craftsel;
static int invsel;
static int furnsel; /* 0..2 furnace slot, 3.. inventory */
static int chestsel;
static int optsel, options_parent = SCR_TITLE;
static int createsel;
static char createname[32] = "World";
static char createseed[16] = "";
static int createcreative;
static int deathsel;
static int pausesel;
static int titlesel;
static int worldsel;
static int controls_parent, deletesel;
static int repeat_key;
static const char* world_error;
void hud_msgs(void);
static int qwerty(void) { return g_input.layout == S40_INPUT_QWERTY; }

void ui_open(int scr) {
    if (scr == SCR_OPTIONS && g_screen != SCR_CONTROLS)
        options_parent = g_screen;
    if (scr == SCR_CONTROLS)
        controls_parent = g_screen;
    if (scr == SCR_DELETE)
        deletesel = 0;
    if (scr != SCR_NONE)
        game_release_mine();
    g_screen = scr;
    repeat_key = 0;
    scroll = 0;
    if (scr == SCR_CRAFT)
        craftsel = 0;
    if (scr == SCR_INV)
        invsel = 0;
    if (scr == SCR_WORLDS) {
        store_setroot();
        worlds_scan();
        worldsel = 0;
    }
    world_error = NULL;
    s40_input_release_all(&g_input);
    s40_input_begin_frame(&g_input);
}
/* ---- text entry (multitap) ---- */
static int mt_key, mt_cycle, mt_len;
static uint32_t mt_time;
static const char* mt_letters[10] = {" 0",   ".,!?1", "abc2",  "def3", "ghi4",
                                     "jkl5", "mno6",  "pqrs7", "tuv8", "wxyz9"};
static void text_start(const char* init, int cb) {
    ui_open(SCR_TEXT);
    g_textcb = cb;
    snprintf(g_textbuf, sizeof(g_textbuf), "%s", init);
    mt_len = strlen(g_textbuf);
    mt_key = -1;
}
static void text_key(int k) {
    if (k == S40_KEYCODE_SOFT_RIGHT ||
        (qwerty() && (k == S40_KEYCODE_RETURN || k == S40_KEYCODE_SELECT))) {
        ui_text_done(g_textbuf);
        return;
    }
    if (k == S40_KEYCODE_BACKSPACE || (!qwerty() && k == '*')) {
        if (mt_len)
            g_textbuf[--mt_len] = 0;
        mt_key = -1;
        return;
    }
    if (k == S40_KEYCODE_SELECT || k == S40_KEYCODE_RETURN) {
        mt_key = -1;
        return;
    }
    if (qwerty() && g_textcb == 0) {
        if (k >= 32 && k < 127 && mt_len < 30) {
            g_textbuf[mt_len++] = (char)k;
            g_textbuf[mt_len] = 0;
        }
        return;
    }
    if (k < '0' || k > '9')
        return;
    if (g_textcb == 1) {
        if (mt_len < 15) {
            g_textbuf[mt_len++] = (char)k;
            g_textbuf[mt_len] = 0;
        }
        return;
    }
    int digit = k - '0';
    const char* letters = mt_letters[digit];
    uint32_t now = s40_uptime_ms();
    if (mt_key == digit && now - mt_time < 850 && mt_len > 0) {
        mt_cycle = (mt_cycle + 1) % (int)strlen(letters);
        g_textbuf[mt_len - 1] = letters[mt_cycle];
    } else if (mt_len < (g_textcb ? 15 : 30)) {
        mt_cycle = 0;
        g_textbuf[mt_len++] = letters[0];
        g_textbuf[mt_len] = 0;
    } else
        return;
    mt_key = digit;
    mt_time = now;
}
void ui_text_done(const char* s) {
    if (g_textcb == 0) {
        strncpy(createname, s, 31);
        ui_open(SCR_CREATE);
    } else if (g_textcb == 1) {
        strncpy(createseed, s, 15);
        ui_open(SCR_CREATE);
    }
}
/* ---- HUD ---- */
static void draw_icon(int x, int y, int id, int aux, int mode) {
    if (id <= 0)
        return;
    int icon = item_icon(id, aux);
    const uint16_t* tex = id < 256 ? TEX_TERRAIN : TEX_ITEMS;
    int tu = (icon & 15) * 16, tv = (icon >> 4) * 16;
    if (id < 256) { /* flat block icon: side tex */
    }
    blit565(x, y, 16, 16, tex, 256, tu, tv, 1);
    if (mode == 1)
        rect_a(x, y, 16, 16, 0x0000, 120);
}
static void draw_stack_count(int x, int y, int count) {
    if (count <= 1)
        return;
    char b[8];
    snprintf(b, sizeof(b), "%d", count);
    text(x + 12 - textw(b), y + 3, b, 0xFFFF);
}
static int inventory_item_count(void) {
    return g_creative ? creative_item_count() : INV_N;
}
static void keep_inventory_selection_visible(void) {
    if (!g_creative)
        return;
    enum { CELL_H = 13, VISIBLE_ROWS = 9 };
    int rows = (creative_item_count() + 8) / 9;
    int first = scroll / CELL_H;
    int selected_row = invsel / 9;
    if (selected_row < first)
        first = selected_row;
    else if (selected_row >= first + VISIBLE_ROWS)
        first = selected_row - VISIBLE_ROWS + 1;
    first = iclamp(first, 0, MAX(0, rows - VISIBLE_ROWS));
    scroll = first * CELL_H;
}
void hud_render(void) {
    /* hotbar */
    int hw = HOT_N * 16 + 2, hx = (UI_W - hw) / 2, hy = UI_H - 18;
    rect_a(hx, hy, hw, 18, 0x0000, 140);
    for (int i = 0; i < HOT_N; i++) {
        int x = hx + 1 + i * 16;
        if (i == HOT_N - 1) {
            text(x + 4, hy + 5, "..", 0xFFFF);
        } else {
            int s = hotlink[i];
            if (s >= 0 && inv[s].id) {
                draw_icon(x + 1, hy + 1, inv[s].id, inv[s].aux, 0);
                if (!g_creative && inv[s].count > 1) {
                    char b[8];
                    snprintf(b, 8, "%d", inv[s].count);
                    text(x + 16 - textw(b), hy + 10, b, 0xFFFF);
                }
                if (inv[s].id >= 256 && I_maxdmg[inv[s].id] && inv[s].aux > 0) {
                    int p = 13 - inv[s].aux * 13 / I_maxdmg[inv[s].id];
                    rect(x + 2, hy + 14, 13, 1, 0x0000);
                    rect(x + 2, hy + 14, p, 1, rgb565(0, 255, 0));
                }
            }
        }
        if (i == hotsel)
            rect(x, hy, 16, 1, 0xFFFF), rect(x, hy + 17, 16, 1, 0xFFFF), rect(x, hy, 1, 18, 0xFFFF),
                    rect(x + 15, hy, 1, 18, 0xFFFF);
    }
    /* hearts */
    if (!g_creative) {
        for (int i = 0; i < 10; i++) {
            int x = 2 + i * 8, y = 2;
            int hp = g_health - i * 2;
            blit565(x, y, 9, 9, TEX_ICONS, 256, 16 + (hp >= 2 ? 4 * 9 : (hp == 1 ? 5 * 9 : 0)), 0,
                    1);
        }
        /* armor */
        int av = 0;
        for (int i = 0; i < 4; i++)
            av += item_armordef(g_armor[i]);
        if (av > 0)
            for (int i = 0; i < 10; i++) {
                int x = 2 + i * 8;
                blit565(x, 11, 9, 9, TEX_ICONS, 256,
                        16 + (i * 2 + 1 < av ? 2 * 9 : (i * 2 + 1 == av ? 4 * 9 : 0)), 9, 1);
            }
        /* air */
        int head = wget(FXINT(P->x), FXINT(P->y + FX(1.62)), FXINT(P->z));
        if (head == WATER || head == STILLWATER) {
            int n = (g_air + 29) / 30;
            for (int i = 0; i < n; i++)
                blit565(2 + i * 8, 20, 9, 9, TEX_ICONS, 256, 16, 18, 1);
        }
    }
    /* crosshair */
    rect(UI_W / 2 - 4, UI_H / 2, 9, 1, 0xFFFF);
    rect(UI_W / 2, UI_H / 2 - 4, 1, 9, 0xFFFF);
    if (g_mining && g_breakprog > 0) {
        rect(UI_W / 2 - 10, UI_H / 2 + 7, 20, 2, rgb565(48, 48, 48));
        rect(UI_W / 2 - 10, UI_H / 2 + 7, iclamp(FXINT(g_breakprog * 20), 0, 20), 2, 0xFFFF);
    }
    /* item name */
    hud_msgs();
}
/* ---- generic menu ---- */
static int menu(int y, const char** items, int n, int s) {
    for (int i = 0; i < n; i++) {
        int yy = y + i * 12;
        if (yy < 0 || yy > UI_H)
            continue;
        if (i == s)
            rect_a(0, yy - 1, UI_W, 11, rgb565(60, 60, 90), 200);
        textc(UI_W / 2, yy, items[i], i == s ? 0xFFFF : 0xC618);
    }
    return y;
}
void ui_render(void) {
    int grid_left = (UI_W - 120) / 2;
    switch (g_screen) {
        case SCR_TITLE: {
            vid_clear(rgb565(20, 30, 50));
            blit_scale((UI_W - 114) / 2, 12, 114, 29, TEX_TITLE, 256, 0, 0, 256, 64, 1);
            textc(UI_W / 2, 44, GAME_VERSION, 0xAEDF);
            const char* it[] = {"Play", "Options", "Controls"};
            menu(70, it, 3, titlesel);
            break;
        }
        case SCR_CONTROLS: {
            vid_clear(rgb565(20, 20, 20));
            textc(UI_W / 2, 4, "Controls", 0xffff);
            const char* keypad[] = {"2 / 8  Forward / back", "4 / 6  Strafe",
                                   "D-pad  Look around",    "Center / 1  Mine, hit",
                                   "3  Place, use",         "5  Jump, swim",
                                   "7 / 9  Hotbar",         "0  Inventory",
                                   "#  Craft     *  Sneak", "Right softkey  Pause"};
            const char* keyboard[] = {"W / S  Forward / back", "A / D  Strafe",
                                      "D-pad  Look around",    "Center / Z  Mine, hit",
                                      "Enter / X  Place, use", "Space  Jump, swim",
                                      "Q / R  Hotbar",         "E  Inventory  C  Craft",
                                      "Shift  Toggle sneak",   "Right softkey  Pause"};
            const char** lines = qwerty() ? keyboard : keypad;
            for (unsigned i = 0; i < sizeof(keypad) / sizeof(keypad[0]); i++)
                text(grid_left + 4, 22 + 11 * i, lines[i], 0xffff);
            textc(UI_W / 2, UI_H - 12, "Center: back", 0xbdf7);
            break;
        }
        case SCR_DELETE: {
            vid_clear(rgb565(20, 20, 20));
            textc(UI_W / 2, 18, "Delete world?", 0xffff);
            textc(UI_W / 2, 36, g_worlds[worldsel].name, 0xffff);
            const char* it[] = {"Cancel", "Delete"};
            menu(62, it, 2, deletesel);
            break;
        }
        case SCR_WORLDS: {
            vid_clear(rgb565(20, 20, 20));
            textc(UI_W / 2, 4, "Select world", 0xFFFF);
            textc(UI_W / 2, 16, g_opt_card ? "< SD card >" : "< Phone storage >", 0xAEDF);
            int n = g_worldn + 1;
            for (int i = 0; i < n; i++) {
                int y = 32 + i * 18 - scroll;
                if (y < 32 || y > UI_H - 28)
                    continue;
                if (i == worldsel)
                    rect_a(0, y - 1, UI_W, 17, rgb565(60, 60, 90), 200);
                if (i < g_worldn) {
                    text(4, y, g_worlds[i].name, 0xFFFF);
                    text(4, y + 8, g_worlds[i].gametype ? "Creative" : "Survival", 0xBDF7);
                } else
                    textc(UI_W / 2, y + 3, "+ Create new", 0x9FF3);
            }
            textc(UI_W / 2, UI_H - 10,
                  world_error ? world_error
                              : (qwerty() ? (worldsel < g_worldn ? "Enter play / X delete"
                                                                  : "Enter create")
                                          : (worldsel < g_worldn ? "5 play / 3 delete" : "5 create")),
                  0x9CF3);
            break;
        }
        case SCR_CREATE: {
            vid_clear(rgb565(20, 20, 20));
            textc(UI_W / 2, 4, "Create world", 0xFFFF);
            const char* it[] = {createname, createcreative ? "Mode: Creative" : "Mode: Survival",
                                createseed[0] ? createseed : "Seed: random", "Start!"};
            menu(30, it, 4, createsel);
            textc(UI_W / 2, UI_H - 10,
                  world_error ? world_error
                              : (qwerty() ? "Enter select / soft back" : "5 select / soft back"),
                  0x9CF3);
            break;
        }
        case SCR_PAUSE: {
            vid_clear(rgb565(10, 10, 10));
            textc(UI_W / 2, 20, "Game menu", 0xFFFF);
            const char* it[] = {"Back to game", "Options", "Save & quit",
                                store_is_card() ? "Save copy to phone" : "Save copy to SD"};
            menu(50, it, 4, pausesel);
            if (world_error)
                textc(UI_W / 2, 112, world_error, 0xbdf7);
            break;
        }
        case SCR_OPTIONS: {
            vid_clear(rgb565(20, 20, 20));
            textc(UI_W / 2, 4, "Options", 0xFFFF);
            char b0[32], b1[32], b2[32], b3[32], b4[32], b5[32];
            snprintf(b0, 32, "Render dist: %d", g_opt_renderdist / 16);
            snprintf(b1, 32, "Sound: %s", g_opt_sound ? "on" : "off");
            snprintf(b2, 32, "Peaceful: %s", g_opt_peaceful ? "on" : "off");
            snprintf(b3, 32, "Invert Y: %s", g_opt_inverty ? "on" : "off");
            snprintf(b4, 32, "Auto jump: %s", g_opt_autojump ? "on" : "off");
            snprintf(b5, 32, "Sensitivity: %d", g_opt_sens);
            char resolution[24];
            snprintf(resolution, sizeof(resolution), "3D: %dx%d", RW, RH);
            const char* it[] = {
                    b0,         b1,    b2,         b3,
                    b4,         b5,    resolution, g_opt_card ? "Worlds: SD card" : "Worlds: Phone",
                    "Controls", "Back"};
            menu(20, it, 10, optsel);
            break;
        }
        case SCR_DEATH: {
            rect_a(0, 0, UI_W, UI_H, rgb565(120, 0, 0), 120);
            textc(UI_W / 2, UI_H / 3, "You died!", 0xFFFF);
            const char* it[] = {"Respawn", "Title"};
            menu(UI_H / 2, it, 2, deathsel);
            if (world_error)
                textc(UI_W / 2, 116, world_error, 0xbdf7);
            break;
        }
        case SCR_INV: {
            rect_a(0, 0, UI_W, UI_H, rgb565(40, 40, 40), 220);
            if (g_creative) {
                enum { CELL_H = 13, VISIBLE_ROWS = 9 };
                int first_row = scroll / CELL_H;
                textc(UI_W / 2, 2, "Select blocks", 0xFFFF);
                for (int i = 0; i < creative_item_count(); i++) {
                    int row = i / 9;
                    int y = 14 + (row - first_row) * CELL_H;
                    if (row < first_row || row >= first_row + VISIBLE_ROWS)
                        continue;
                    int x = grid_left + 4 + (i % 9) * 13;
                    int id, aux;
                    creative_item_at(i, &id, &aux);
                    rect(x, y, 12, 12, rgb565(80, 80, 80));
                    draw_icon(x - 2, y - 2, id, aux, 0);
                    if (i == invsel)
                        rect(x, y, 12, 1, 0xFFFF), rect(x, y + 11, 12, 1, 0xFFFF),
                                rect(x, y, 1, 12, 0xFFFF), rect(x + 11, y, 1, 12, 0xFFFF);
                }
                int id, aux;
                if (creative_item_at(invsel, &id, &aux))
                    textc(UI_W / 2, 137, item_name(id, aux), 0xFFFF);
                textc(UI_W / 2, 150, qwerty() ? "Enter: hotbar  soft: back" : "5: hotbar  soft: back",
                      0xBDF7);
            } else {
                textc(UI_W / 2, 2, "Inventory", 0xFFFF);
                for (int i = 0; i < INV_N; i++) {
                    int x = grid_left + 4 + (i % 9) * 13, y = 14 + (i / 9) * 13;
                    rect(x, y, 12, 12, rgb565(80, 80, 80));
                    if (inv[i].id) {
                        draw_icon(x - 2, y - 2, inv[i].id, inv[i].aux, 0);
                        draw_stack_count(x, y, inv[i].count);
                    }
                    if (i == invsel)
                        rect(x, y, 12, 1, 0xFFFF), rect(x, y + 11, 12, 1, 0xFFFF),
                                rect(x, y, 1, 12, 0xFFFF), rect(x + 11, y, 1, 12, 0xFFFF);
                }
                /* armor row */
                text(grid_left + 4, 70, "Armor:", 0xFFFF);
                for (int i = 0; i < 4; i++) {
                    int x = grid_left + 40 + i * 14;
                    rect(x, 68, 12, 12, rgb565(80, 80, 80));
                    if (g_armor[i])
                        draw_icon(x - 2, 66, g_armor[i], g_armordmg[i], 0);
                }
                textc(UI_W / 2, 86, qwerty() ? "Enter hotbar  C craft" : "5 hotbar  # craft", 0xBDF7);
                if (invsel < INV_N && inv[invsel].id)
                    textc(UI_W / 2, 96, item_name(inv[invsel].id, inv[invsel].aux), 0xFFFF);
            }
            break;
        }
        case SCR_CRAFT: {
            rect_a(0, 0, UI_W, UI_H, rgb565(40, 40, 40), 230);
            textc(UI_W / 2, 2, "Crafting", 0xFFFF);
            for (int i = 0; i < RECIPE_N; i++) {
                int y = 14 + i * 11 - scroll;
                if (y < 12 || y > UI_H - 12)
                    continue;
                const Recipe* r = &RECIPES[i];
                int can = recipe_can(r);
                if (i == craftsel)
                    rect_a(0, y - 1, UI_W, 10, rgb565(60, 60, 90), 200);
                draw_icon(2, y - 2, r->out, r->aux, can ? 0 : 1);
                text(20, y, item_name(r->out, r->aux), can ? 0xFFFF : 0xBDF7);
                char b[8];
                if (r->cnt > 1) {
                    snprintf(b, 8, "x%d", r->cnt);
                    text(UI_W - 16, y, b, 0xC618);
                }
            }
            textc(UI_W / 2, UI_H - 10,
                  qwerty() ? "Enter:craft  soft:back" : "5:craft  soft:back", 0xBDF7);
            break;
        }
        case SCR_FURNACE: {
            rect_a(0, 0, UI_W, UI_H, rgb565(40, 40, 40), 230);
            textc(UI_W / 2, 2, "Furnace", 0xFFFF);
            if (g_open_te) {
                TE* te = g_open_te;
                const char* lbl[] = {"Input", "Fuel", "Output"};
                for (int i = 0; i < 3; i++) {
                    int x = grid_left + 10 + i * 36, y = 20;
                    rect(x, y, 24, 24, rgb565(80, 80, 80));
                    if (te->s[i].id)
                        draw_icon(x + 4, y + 4, te->s[i].id, te->s[i].aux, 0);
                    text(x, y + 26, lbl[i], 0xC618);
                    if (furnsel == i)
                        rect(x, y, 24, 1, 0xFFFF), rect(x, y + 23, 24, 1, 0xFFFF),
                                rect(x, y, 1, 24, 0xFFFF), rect(x + 23, y, 1, 24, 0xFFFF);
                }
                /* burn / cook bars */
                if (te->lit > 0)
                    rect(grid_left + 10, 52, te->burn * 24 / te->lit, 3, rgb565(255, 160, 0));
                rect(grid_left + 46, 52, te->cook * 24 / 200, 3, rgb565(255, 255, 255));
                text(grid_left + 4, 60, qwerty() ? "Inventory (Enter moves):" : "Inventory (5 moves):", 0xFFFF);
                for (int i = 0; i < INV_N; i++) {
                    int x = grid_left + 4 + (i % 9) * 13, y = 72 + (i / 9) * 13;
                    rect(x, y, 12, 12, rgb565(70, 70, 70));
                    if (inv[i].id)
                        draw_icon(x - 2, y - 2, inv[i].id, inv[i].aux, 0);
                    if (furnsel == 3 + i)
                        rect(x, y, 12, 1, 0xFFFF), rect(x, y + 11, 12, 1, 0xFFFF),
                                rect(x, y, 1, 12, 0xFFFF), rect(x + 11, y, 1, 12, 0xFFFF);
                }
            }
            break;
        }
        case SCR_CHEST: {
            rect_a(0, 0, UI_W, UI_H, rgb565(40, 40, 40), 230);
            textc(UI_W / 2, 2, "Chest", 0xFFFF);
            if (g_open_te) {
                TE* te = g_open_te;
                for (int i = 0; i < 27; i++) {
                    int x = grid_left + 4 + (i % 9) * 13, y = 14 + (i / 9) * 13;
                    rect(x, y, 12, 12, rgb565(80, 80, 80));
                    if (te->s[i].id)
                        draw_icon(x - 2, y - 2, te->s[i].id, te->s[i].aux, 0);
                    if (chestsel == i)
                        rect(x, y, 12, 1, 0xFFFF), rect(x, y + 11, 12, 1, 0xFFFF),
                                rect(x, y, 1, 12, 0xFFFF), rect(x + 11, y, 1, 12, 0xFFFF);
                }
                text(grid_left + 4, 56, "Inventory:", 0xFFFF);
                for (int i = 0; i < INV_N; i++) {
                    int x = grid_left + 4 + (i % 9) * 13, y = 66 + (i / 9) * 13;
                    rect(x, y, 12, 12, rgb565(70, 70, 70));
                    if (inv[i].id)
                        draw_icon(x - 2, y - 2, inv[i].id, inv[i].aux, 0);
                    if (chestsel == 27 + i)
                        rect(x, y, 12, 1, 0xFFFF), rect(x, y + 11, 12, 1, 0xFFFF),
                                rect(x, y, 1, 12, 0xFFFF), rect(x + 11, y, 1, 12, 0xFFFF);
                }
            }
            break;
        }
        case SCR_TEXT: {
            rect_a(0, 0, UI_W, UI_H, rgb565(20, 20, 20), 240);
            textc(UI_W / 2, 20, "Enter text:", 0xFFFF);
            rect(10, 40, UI_W - 20, 14, rgb565(60, 60, 60));
            text(12, 43, g_textbuf, 0xFFFF);
            if (mt_key >= 0)
                text(12 + textw(g_textbuf), 43, "_", 0xFFFF);
            textc(UI_W / 2, 70,
                  qwerty() ? "Type / Backspace: delete" : "digits: type  *:del", 0xBDF7);
            textc(UI_W / 2, 80, qwerty() ? "Enter / soft-right: done" : "soft-right: done", 0xBDF7);
            break;
        }
    }
}
/* ---- key handling ---- */
static void nav(int* val, int n, int dir) {
    if (dir == A_BACK || dir == A_LOOKUP)
        *val = (*val - 1 + n) % n;
    if (dir == A_FWD || dir == A_LOOKDOWN)
        *val = (*val + 1) % n;
}
void ui_key(int key, int event_type) {
    if (key == S40_KEYCODE_LINE_FEED)
        key = S40_KEYCODE_RETURN;
    if (key == S40_KEYCODE_DELETE)
        key = S40_KEYCODE_BACKSPACE;
    int identity = input_control_key(key);
    if (identity >= 'A' && identity <= 'Z')
        identity += 'a' - 'A';
    if (event_type == S40_KEY_UP) {
        if (identity == repeat_key)
            repeat_key = 0;
        return;
    }
    if (event_type == S40_KEY_DOWN)
        repeat_key = identity;
    else if (event_type != S40_KEY_REPEAT || identity != repeat_key)
        return;
    if (g_screen == SCR_TEXT) {
        if (event_type == S40_KEY_REPEAT &&
            (key == S40_KEYCODE_SOFT_RIGHT || key == S40_KEYCODE_RETURN ||
             key == S40_KEYCODE_SELECT))
            return;
        text_key(key);
        return;
    }
    key = input_control_key(key);
    if (qwerty()) {
        if (key >= 'A' && key <= 'Z')
            key += 'a' - 'A';
        switch (key) {
            case 'w':
                key = S40_KEYCODE_UP;
                break;
            case 's':
                key = S40_KEYCODE_DOWN;
                break;
            case 'a':
                key = S40_KEYCODE_LEFT;
                break;
            case 'd':
                key = S40_KEYCODE_RIGHT;
                break;
            case S40_KEYCODE_RETURN:
                key = S40_KEYCODE_SELECT;
                break;
            case 'x':
                key = '3';
                break;
            case 'q':
                key = '7';
                break;
            case 'r':
                key = '9';
                break;
            case 'c':
                key = '#';
                break;
            case 'e':
                key = '0';
                break;
        }
    }
    int act = -1;
    if (key == S40_KEYCODE_UP || key == '2')
        act = A_BACK;
    else if (key == S40_KEYCODE_DOWN || key == '8')
        act = A_FWD;
    else if (key == S40_KEYCODE_LEFT || key == '4')
        act = A_LEFT;
    else if (key == S40_KEYCODE_RIGHT || key == '6')
        act = A_RIGHT;
    else if (key == S40_KEYCODE_SELECT || key == '5')
        act = A_USE;
    else if (key == '3')
        act = A_MINE;
    else if (key == '7')
        act = A_PREV;
    else if (key == '9')
        act = A_NEXT;
    else if (key == '#')
        act = A_CRAFT;
    else if (key == '0')
        act = A_INV;
    /* A held key can navigate, but opening/closing a screen or activating a
     * command requires another press. ui_open also ends the previous repeat. */
    if (event_type == S40_KEY_REPEAT && act != A_BACK && act != A_FWD &&
        act != A_LEFT && act != A_RIGHT)
        return;
    int back = (key == S40_KEYCODE_SOFT_RIGHT || key == S40_KEYCODE_SOFT_LEFT);
    switch (g_screen) {
        case SCR_TITLE:
            if (act == A_BACK || act == A_FWD)
                nav(&titlesel, 3, act);
            if (act == A_USE) {
                if (titlesel == 0)
                    ui_open(SCR_WORLDS);
                else if (titlesel == 1)
                    ui_open(SCR_OPTIONS);
                else
                    ui_open(SCR_CONTROLS);
            }
            if (back)
                g_running = 0;
            break;
        case SCR_CONTROLS:
            if (back || act == A_USE)
                ui_open(controls_parent);
            break;
        case SCR_DELETE:
            if (act == A_BACK || act == A_FWD)
                nav(&deletesel, 2, act);
            if (act == A_USE || back) {
                if (!back && deletesel)
                    store_delete(g_worlds[worldsel].folder);
                ui_open(SCR_WORLDS);
            }
            break;
        case SCR_WORLDS:
            if (act == A_LEFT || act == A_RIGHT) {
                if (event_type == S40_KEY_REPEAT)
                    break;
                g_opt_card = !g_opt_card;
                options_save();
                ui_open(SCR_WORLDS);
                break;
            }
            if (act == A_BACK) {
                worldsel = MAX(0, worldsel - 1);
            }
            if (act == A_FWD) {
                worldsel = MIN(g_worldn, worldsel + 1);
            }
            scroll = iclamp(scroll, worldsel * 18 - (UI_H - 60), worldsel * 18);
            if (act == A_USE) {
                if (worldsel < g_worldn) {
                    if (store_load(g_worlds[worldsel].folder))
                        ui_open(SCR_NONE);
                    else {
                        world_reset();
                        world_error = "Could not load world";
                    }
                } else
                    ui_open(SCR_CREATE);
            }
            if (act == A_MINE && worldsel < g_worldn)
                ui_open(SCR_DELETE);
            if (back)
                ui_open(SCR_TITLE);
            break;
        case SCR_CREATE:
            if (act == A_BACK || act == A_FWD)
                nav(&createsel, 4, act);
            if (act == A_USE) {
                if (createsel == 0)
                    text_start(createname, 0);
                else if (createsel == 1)
                    createcreative = !createcreative;
                else if (createsel == 2)
                    text_start(createseed, 1);
                else {
                    if (!store_can_create()) {
                        world_error = g_opt_card ? "Cannot write SD card" : "Cannot write phone";
                        break;
                    }
                    int seed = 0;
                    if (createseed[0])
                        seed = (int)strtoul(createseed, NULL, 10);
                    else
                        seed = (int)s40_uptime_ms();
                    gen_world(seed, createcreative ? 1 : 0, createname);
                    store_new_folder();
                    player_init(createcreative);
                    store_save();
                    ui_open(SCR_NONE);
                }
            }
            if (back)
                ui_open(SCR_WORLDS);
            break;
        case SCR_PAUSE:
            if (act == A_BACK || act == A_FWD)
                nav(&pausesel, 4, act);
            if (act == A_USE) {
                if (pausesel == 0)
                    ui_open(SCR_NONE);
                else if (pausesel == 1)
                    ui_open(SCR_OPTIONS);
                else if (pausesel == 2) {
                    if (store_save()) {
                        world_reset();
                        ui_open(SCR_TITLE);
                    } else
                        ui_open(SCR_NONE);
                } else if (store_copy_to_other()) {
                    ui_open(SCR_NONE);
                    msg(store_is_card() ? "Saved to SD card" : "Saved to phone");
                } else
                    world_error = store_is_card() ? "Phone save failed" : "SD card save failed";
            }
            if (back)
                ui_open(SCR_NONE);
            break;
        case SCR_OPTIONS:
            if (act == A_BACK || act == A_FWD)
                nav(&optsel, 10, act);
            if (act == A_LEFT || act == A_RIGHT || act == A_USE) {
                if (event_type == S40_KEY_REPEAT && optsel != 0 && optsel != 5 && optsel != 6)
                    break;
                int d = (act == A_LEFT) ? -1 : 1;
                if (optsel == 0) {
                    g_opt_renderdist = iclamp(g_opt_renderdist + d * 16, 32, 80);
                    g_renderdist = g_opt_renderdist;
                } else if (optsel == 1)
                    g_sound_on = g_opt_sound = !g_opt_sound;
                else if (optsel == 2)
                    g_peaceful = g_opt_peaceful = !g_opt_peaceful;
                else if (optsel == 3)
                    g_opt_inverty = !g_opt_inverty;
                else if (optsel == 4)
                    g_opt_autojump = !g_opt_autojump;
                else if (optsel == 5)
                    g_opt_sens = iclamp(g_opt_sens + d, 1, 10);
                else if (optsel == 6) {
                    vid_cycle_width(d);
                } else if (optsel == 7) {
                    g_opt_card = !g_opt_card;
                    options_save();
                } else if (optsel == 8)
                    ui_open(SCR_CONTROLS);
                else if (optsel == 9) {
                    options_save();
                    ui_open(options_parent);
                }
            }
            if (back) {
                options_save();
                ui_open(options_parent);
            }
            break;
        case SCR_DEATH:
            if (act == A_BACK || act == A_FWD)
                nav(&deathsel, 2, act);
            if (act == A_USE) {
                if (deathsel == 0) {
                    player_respawn();
                    ui_open(SCR_NONE);
                } else {
                    if (store_save()) {
                        world_reset();
                        ui_open(SCR_TITLE);
                    } else
                        world_error = "Save failed";
                }
            }
            break;
        case SCR_INV: {
            int count = inventory_item_count();
            if (act == A_BACK)
                invsel = MAX(0, invsel - 9);
            if (act == A_FWD)
                invsel = MIN(count - 1, invsel + 9);
            if (act == A_LEFT)
                invsel = MAX(0, invsel - 1);
            if (act == A_RIGHT)
                invsel = MIN(count - 1, invsel + 1);
            if (act == A_USE) {
                if (g_creative) {
                    int id, aux;
                    if (creative_item_at(invsel, &id, &aux))
                        inv_select_creative(id, aux);
                } else if (inv[invsel].id) { /* move to hotbar */
                    if (item_isarmor(inv[invsel].id)) {
                        int s = item_armorslot(inv[invsel].id);
                        int old = g_armor[s], od = g_armordmg[s];
                        g_armor[s] = inv[invsel].id;
                        g_armordmg[s] = inv[invsel].aux;
                        inv[invsel].id = old;
                        inv[invsel].aux = od;
                        inv[invsel].count = old ? 1 : 0;
                    } else {
                        hotlink[hotsel >= HOT_N - 1 ? 0 : hotsel] = invsel;
                    }
                }
            }
            if (act == A_CRAFT && !g_creative)
                ui_open(SCR_CRAFT);
            if (g_creative)
                keep_inventory_selection_visible();
            if (back)
                ui_open(SCR_NONE);
            break;
        }
        case SCR_CRAFT:
            if (act == A_BACK)
                craftsel = MAX(0, craftsel - 1);
            if (act == A_FWD)
                craftsel = MIN(RECIPE_N - 1, craftsel + 1);
            if (craftsel * 11 - scroll > UI_H - 26)
                scroll = craftsel * 11 - (UI_H - 26);
            if (craftsel * 11 - scroll < 0)
                scroll = craftsel * 11;
            if (act == A_USE)
                recipe_craft(&RECIPES[craftsel]);
            if (back)
                ui_open(SCR_INV);
            break;
        case SCR_FURNACE:
            if (act == A_LEFT)
                furnsel = MAX(0, furnsel - 1);
            if (act == A_RIGHT)
                furnsel = MIN(2 + INV_N, furnsel + 1);
            if (act == A_BACK)
                furnsel = furnsel >= 9 ? furnsel - 9 : MAX(0, furnsel - 1);
            if (act == A_FWD)
                furnsel = furnsel < 3 ? furnsel + 1 : MIN(2 + INV_N, furnsel + 9);
            if (act == A_USE && g_open_te) {
                TE* te = g_open_te;
                if (furnsel < 3) { /* take from furnace slot */
                    Slot* s = &te->s[furnsel];
                    if (s->id) {
                        int left = inv_add(s->id, s->count, s->aux);
                        s->count = left;
                        if (!left)
                            s->id = 0;
                    }
                } else {
                    int i = furnsel - 3;
                    if (inv[i].id) { /* put into input or fuel */
                        int slot = (smelt_result(inv[i].id, inv[i].aux) && te->s[0].id == 0)
                                           ? 0
                                           : (fuel_time(inv[i].id) && te->s[1].id == 0 ? 1 : 0);
                        Slot* s = &te->s[slot];
                        if (s->id == 0) {
                            s->id = inv[i].id;
                            s->aux = inv[i].aux;
                            s->count = inv[i].count;
                            inv[i].id = 0;
                            inv[i].count = 0;
                        }
                    }
                }
            }
            if (back)
                ui_open(SCR_NONE);
            break;
        case SCR_CHEST:
            if (act == A_LEFT)
                chestsel = MAX(0, chestsel - 1);
            if (act == A_RIGHT)
                chestsel = MIN(26 + INV_N, chestsel + 1);
            if (act == A_BACK)
                chestsel = MAX(0, chestsel - 9);
            if (act == A_FWD)
                chestsel = MIN(26 + INV_N, chestsel + 9);
            if (act == A_USE && g_open_te) {
                TE* te = g_open_te;
                if (chestsel < 27) {
                    Slot* s = &te->s[chestsel];
                    if (s->id) {
                        int left = inv_add(s->id, s->count, s->aux);
                        s->count = left;
                        if (!left)
                            s->id = 0;
                    }
                } else {
                    int i = chestsel - 27;
                    if (inv[i].id) {
                        for (int k = 0; k < 27; k++)
                            if (te->s[k].id == 0) {
                                te->s[k] = inv[i];
                                inv[i].id = 0;
                                inv[i].count = 0;
                                break;
                            }
                    }
                }
            }
            if (back)
                ui_open(SCR_NONE);
            break;
    }
}
