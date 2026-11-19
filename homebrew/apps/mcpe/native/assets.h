/* SPDX-License-Identifier: MIT */
#ifndef MC_ASSETS_H
#define MC_ASSETS_H
#include <stdint.h>
#define TEXKEY 0xF81F
extern const char GAME_VERSION[];
extern const uint16_t TEX_TITLE[];
extern const uint16_t TEX_TERRAIN[], TEX_ITEMS[], TEX_ICONS[], TEX_PART[], TEX_CLOUD[];
extern const unsigned TEX_TERRAIN_w, TEX_TERRAIN_h, TEX_ITEMS_w, TEX_ITEMS_h;
extern const unsigned TEX_ICONS_w, TEX_ICONS_h, TEX_PART_w, TEX_PART_h, TEX_CLOUD_w, TEX_CLOUD_h;
extern const uint16_t TEX_CHAR[], TEX_PIG[], TEX_COW[], TEX_SHEEP[], TEX_CHICKEN[], TEX_ZOMBIE[],
        TEX_SKELETON[], TEX_CREEPER[], TEX_SPIDER[], TEX_PIGZOMBIE[];
extern const uint8_t FONT_MASK[256][8];
extern const uint8_t FONT_W[256];
typedef struct {
    const char* name;
    const int16_t* data;
    unsigned len;
} SndDef;
extern const SndDef SOUNDS[];
extern const unsigned SOUND_COUNT;
#endif
