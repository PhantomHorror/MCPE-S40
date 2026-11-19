/* SPDX-License-Identifier: MIT */
#include "mc.h"
int render_width = 180, render_height = 240, ui_width = 120;
uint16_t FB[DISPLAY_W * DISPLAY_H];
uint16_t ZB[DISPLAY_W * DISPLAY_H];
static int landscape;

void vid_set_width(int width) {
    int step = landscape ? 80 : 60;
    if (width == step * 2 || width == step * 3 || width == step * 4) {
        render_width = width;
        render_height = landscape ? width * 3 / 4 : width * 4 / 3;
    }
}
void vid_cycle_width(int direction) {
    int step = landscape ? 80 : 60;
    int width = RW + step * direction;
    vid_set_width(width > step * 4 ? step * 2 : width < step * 2 ? step * 4 : width);
}
static uint32_t* DISP;
static unsigned DW, DH;
/* Split RGB565 expansion across two small tables that fit in the data cache. */
static uint32_t high_byte[256], low_byte[256];

static uint32_t expand_rgb(uint16_t c) {
    unsigned r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    return (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
}
static inline uint32_t display_pixel(uint16_t c) { return high_byte[c >> 8] | low_byte[c & 255]; }

void vid_init(void) {
    for (unsigned i = 0; i < 256; i++) {
        high_byte[i] = 0xFF000000u | expand_rgb(i << 8);
        low_byte[i] = expand_rgb(i);
    }
    DISP = s40_display_open();
    if (!DISP)
        s40_error("Cannot open display");
    DW = s40_display_width();
    DH = s40_display_height();
    landscape = DW > DH;
    ui_width = landscape ? UI_H * 4 / 3 : 120;
    vid_set_width(landscape ? 240 : 180);
    s40_display_keep_awake(1); /* RM-217 may return -1; harmless */
}
uint16_t rgb565(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
void vid_clear(uint16_t c) {
    for (int i = 0; i < RW * RH; i++) {
        FB[i] = c;
        ZB[i] = 0xFFFF;
    }
}
/* Map edges of logical UI rectangles before clipping. Adjacent rectangles
 * share an edge even when the scene uses a fractional UI scale. */
static int ui_x(int x) { return x * RW / UI_W; }
static int ui_y(int y) { return y * RH / UI_H; }

void rect(int x, int y, int w, int h, uint16_t c) {
    int x0 = MAX(0, ui_x(x)), x1 = MIN(RW, ui_x(x + w));
    int y0 = MAX(0, ui_y(y)), y1 = MIN(RH, ui_y(y + h));
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++)
            FB[j * RW + i] = c;
}
void rect_a(int x, int y, int w, int h, uint16_t c, int a) {
    int x0 = MAX(0, ui_x(x)), x1 = MIN(RW, ui_x(x + w));
    int y0 = MAX(0, ui_y(y)), y1 = MIN(RH, ui_y(y + h));
    int ia = 256 - a, cr = (c >> 11) * a, cg = ((c >> 5) & 63) * a, cb = (c & 31) * a;
    for (int j = y0; j < y1; j++) {
        for (int i = x0; i < x1; i++) {
            uint16_t d = FB[j * RW + i];
            int r = (cr + (d >> 11) * ia) >> 8;
            int g = (cg + ((d >> 5) & 63) * ia) >> 8;
            int b = (cb + (d & 31) * ia) >> 8;
            FB[j * RW + i] = (r << 11) | (g << 5) | b;
        }
    }
}
void blit_scale(int x, int y, int dw, int dh, const uint16_t* t, int tw, int u, int v, int sw,
                int sh, int key) {
    int left = ui_x(x), top = ui_y(y), right = ui_x(x + dw), bottom = ui_y(y + dh);
    int x0 = MAX(0, left), x1 = MIN(RW, right), y0 = MAX(0, top), y1 = MIN(RH, bottom);
    if (x0 >= x1 || y0 >= y1)
        return;
    /* Step whole source texels plus a remainder. ARMv5 has no hardware divide. */
    int width = right - left, height = bottom - top;
    int step = sw / width, rem = sw % width, start = (x0 - left) * sw;
    int first = u + start / width, error = start % width;
    int row_step = sh / height, row_rem = sh % height, row_start = (y0 - top) * sh;
    int ty = v + row_start / height, row_error = row_start % height;
    for (int j = y0; j < y1; j++) {
        const uint16_t* src = t + ty * tw;
        int tx = first, err = error;
        for (int i = x0; i < x1; i++) {
            uint16_t c = src[tx];
            if (!key || c != TEXKEY)
                FB[j * RW + i] = c;
            tx += step;
            err += rem;
            if (err >= width) {
                err -= width;
                ++tx;
            }
        }
        ty += row_step;
        row_error += row_rem;
        if (row_error >= height) {
            row_error -= height;
            ++ty;
        }
    }
}
void blit565(int x, int y, int w, int h, const uint16_t* t, int tw, int u, int v, int key) {
    blit_scale(x, y, w, h, t, tw, u, v, w, h, key);
}
void glyph(int x, int y, int c, uint16_t col) {
    const uint8_t* mask = FONT_MASK[c & 255];
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++)
            if (mask[j] & (0x80 >> i))
                rect(x + i, y + j, 1, 1, col);
}
int textw(const char* s) {
    int w = 0;
    while (*s) {
        w += FONT_W[(uint8_t)*s];
        s++;
    }
    return w;
}
int text(int x, int y, const char* s, uint16_t col) {
    int adv = 0;
    while (*s) {
        int c = (uint8_t)*s;
        if (c != 32)
            glyph(x + adv, y, c, col);
        adv += FONT_W[c];
        s++;
    }
    return adv;
}
void textc(int cx, int y, const char* s, uint16_t col) { text(cx - textw(s) / 2, y, s, col); }
void vid_present(void) {
    if (DW == (unsigned)RW && DH == (unsigned)RH) {
        int count = RW * RH;
        for (int i = 0; i < count; i++)
            DISP[i] = display_pixel(FB[i]);
    } else if (DW == DISPLAY_W && DH == DISPLAY_H) {
        for (int y = 0; y < DISPLAY_H; y++) {
            uint32_t* dst = DISP + y * DISPLAY_W;
            if (RW == 180) {
                /* UI edges fall at 0, 1, 3 in each three-pixel span. Repeat
                 * the first sample so those edges land at 0, 2, 4 on the panel. */
                if ((y & 3) == 1) {
                    memcpy(dst, dst - DISPLAY_W, DISPLAY_W * sizeof(*dst));
                    continue;
                }
                const uint16_t* src = FB + (y * 3 / 4) * 180;
                for (int x = 0; x < DISPLAY_W; x += 4, src += 3) {
                    dst[x] = dst[x + 1] = display_pixel(src[0]);
                    dst[x + 2] = display_pixel(src[1]);
                    dst[x + 3] = display_pixel(src[2]);
                }
            } else {
                if (y & 1) {
                    memcpy(dst, dst - DISPLAY_W, DISPLAY_W * sizeof(*dst));
                    continue;
                }
                const uint16_t* src = FB + (y / 2) * 120;
                for (int x = 0; x < DISPLAY_W; x += 2)
                    dst[x] = dst[x + 1] = display_pixel(*src++);
            }
        }
    } else {
        /* Scale once per source row. Duplicate rows can be copied as words. */
        unsigned sy = 0, yerr = 0;
        for (unsigned y = 0; y < DH; y++) {
            uint32_t* row = DISP + y * DW;
            if (y && yerr >= RH) {
                memcpy(row, row - DW, DW * sizeof(*row));
            } else {
                const uint16_t* src = FB + sy * RW;
                unsigned sx = 0, xerr = 0;
                for (unsigned x = 0; x < DW; x++) {
                    row[x] = display_pixel(src[sx]);
                    xerr += RW;
                    while (xerr >= DW) {
                        sx++;
                        xerr -= DW;
                    }
                }
            }
            yerr += RH;
            while (yerr >= DH) {
                sy++;
                yerr -= DH;
            }
        }
    }
    s40_display_present();
}
