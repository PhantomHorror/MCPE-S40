/* SPDX-License-Identifier: MIT */
#ifndef MC_H
#define MC_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "s40/audio.h"
#include "s40/display.h"
#include "s40/events.h"
#include "s40/input.h"
#include "s40/runtime.h"

/* ---- fixed point Q16.16 (no float/double in frame code) ---- */
typedef int32_t fx;
#define FX(f) ((fx)((f) * 65536.0 + ((f) >= 0 ? 0.5 : -0.5)))
#define FXI(i) ((fx)((int64_t)(i) * 65536))
#define FXINT(a) ((int32_t)((a) >> 16))
static inline fx fmul(fx a, fx b) { return (fx)(((int64_t)a * b) >> 16); }
static inline fx fdiv(fx a, fx b) { return (fx)(((int64_t)a * 65536) / b); }
static inline int64_t fsq(fx v) { return (int64_t)v * v; }
fx flength(fx x, fx y, fx z);
fx fsin(fx deg), fcos(fx deg), fsqrt(fx v), fatan2(fx y, fx x);
void fx_init(void);
static inline fx fclamp(fx v, fx lo, fx hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int iclamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ---- RNG: MT19937 (worldgen) + java.util.Random (gameplay) ---- */
typedef struct {
    uint32_t mt[624];
    int mti;
} MT;
void mt_seed(MT*, int);
int mt_next(MT*);
static inline int mt_int(MT* m, int n) { return (int)((uint32_t)mt_next(m) % (uint32_t)n); }
fx mt_float(MT*);
typedef struct {
    uint64_t s;
} JR;
void jr_seed(JR*, int64_t);
int jr_int(JR*, int);
fx jr_float(JR*);
extern JR g_rng;
#define RND() jr_float(&g_rng)
#define RNDI(n) jr_int(&g_rng, (n))

/* RGB565 scene pixels. UI positions and artwork use the original layout. */
#define UI_W ui_width
#define UI_H 160
#define DISPLAY_W 240
#define DISPLAY_H 320
extern int render_width, render_height, ui_width;
#define RW render_width
#define RH render_height
extern uint16_t FB[DISPLAY_W * DISPLAY_H];
extern uint16_t ZB[DISPLAY_W * DISPLAY_H];
void vid_set_width(int width);
void vid_cycle_width(int direction);
void vid_init(void);
void vid_present(void);
void vid_clear(uint16_t c);
void rect(int x, int y, int w, int h, uint16_t c);
void rect_a(int x, int y, int w, int h, uint16_t c, int a); /* alpha blend over FB */
void blit565(int x, int y, int w, int h, const uint16_t* t, int tw, int u, int v, int key);
void blit_scale(int x, int y, int dw, int dh, const uint16_t* t, int tw, int u, int v, int sw,
                int sh, int key);
void glyph(int x, int y, int c, uint16_t col);
int text(int x, int y, const char* s, uint16_t col);
int textw(const char* s);
void textc(int cx, int y, const char* s, uint16_t col);
uint16_t rgb565(int r, int g, int b);

/* ---- tiles ---- */
enum {
    SH_NONE,
    SH_CUBE,
    SH_CROSS,
    SH_LIQ,
    SH_TORCH,
    SH_SLAB,
    SH_STAIR,
    SH_FENCE,
    SH_CACTUS,
    SH_SNOW,
    SH_LADDER,
    SH_FARM,
    SH_DOOR,
    SH_PANE,
    SH_CHEST,
    SH_GATE,
    SH_TRAP,
    SH_CROPS
};
enum { T_NONE, T_GRASS, T_FOLIAGE, T_WATER };
/* materials */
enum {
    M_AIR,
    M_STONE,
    M_DIRT,
    M_WOOD,
    M_PLANT,
    M_WATER,
    M_LAVA,
    M_SAND,
    M_GLASS,
    M_CLOTH,
    M_METAL,
    M_LEAVES,
    M_SNOW,
    M_ICE,
    M_DECOR,
    M_EXPLO,
    M_CACTUS,
    M_CLAY,
    M_VEG,
    M_WEB
};
/* block ids (MCPE 0.6.1) */
enum {
    AIR = 0,
    STONE = 1,
    GRASS = 2,
    DIRT = 3,
    COBBLE = 4,
    PLANK = 5,
    SAPLING = 6,
    BEDROCK = 7,
    WATER = 8,
    STILLWATER = 9,
    LAVA = 10,
    STILLLAVA = 11,
    SAND = 12,
    GRAVEL = 13,
    GOLDORE = 14,
    IRONORE = 15,
    COALORE = 16,
    LOG = 17,
    LEAVES = 18,
    GLASS = 20,
    LAPISORE = 21,
    LAPISBLK = 22,
    SANDSTONE = 24,
    BED = 26,
    WEB = 30,
    TALLGRASS = 31,
    WOOL = 35,
    FLOWER = 37,
    ROSE = 38,
    BROWNMUSH = 39,
    REDMUSH = 40,
    GOLDBLK = 41,
    IRONBLK = 42,
    DSLAB = 43,
    SLAB = 44,
    BRICK = 45,
    TNT = 46,
    BOOKSHELF = 47,
    MOSSY = 48,
    OBSIDIAN = 49,
    TORCH = 50,
    WOODSTAIR = 53,
    CHEST = 54,
    DIAMONDORE = 56,
    DIAMONDBLK = 57,
    WORKBENCH = 58,
    CROPS = 59,
    FARMLAND = 60,
    FURNACE = 61,
    FURNACELIT = 62,
    SIGN = 63,
    WOODDOOR = 64,
    LADDER = 65,
    STONESTAIR = 67,
    WALLSIGN = 68,
    IRONDOOR = 71,
    REDSTONEORE = 73,
    REDSTONELIT = 74,
    SNOWLAYER = 78,
    ICE = 79,
    SNOW = 80,
    CACTUS = 81,
    CLAY = 82,
    REEDS = 83,
    FENCE = 85,
    NETHERRACK = 87,
    GLOWSTONE = 89,
    INVISBED = 95,
    TRAPDOOR = 96,
    STONEBRICK = 98,
    GLASSPANE = 102,
    MELON = 103,
    MELONSTEM = 105,
    FENCEGATE = 107,
    BRICKSTAIR = 108,
    STONEBRICKSTAIR = 109,
    NETHERBRICK = 112,
    NETHERSTAIR = 114,
    SANDSTAIR = 128,
    QUARTZ = 155,
    QUARTZSTAIR = 156,
    STONECUTTER = 245,
    GLOWOBS = 246,
    NETHERREACTOR = 247,
    UPDATE1 = 248,
    UPDATE2 = 249
};
extern uint8_t T_exists[256], T_shape[256], T_opaque[256], T_solid[256], T_lblock[256],
        T_lemit[256], T_layer[256], T_tint[256], T_mat[256], T_replace[256], T_sound[256];
extern fx T_hard[256], T_frict[256], T_resist[256];
extern uint8_t T_tex[256 * 6];
extern uint8_t T_fastleaves;
void tiles_init(void);
int tile_tex(int id, int face, int data);
int tile_drop(int id, int data);
int tile_dropcount(int id, int data);
int tile_dropaux(int id, int data);
int tile_solidblock(int id);
int tile_boxes(int id, int data, int x, int y, int z, fx out[6 * 3]); /* returns box count */
const char* tile_name(int id);
const char* tile_stepsnd(int id);
/* items >=256 */
#define ITEM_N 512
extern uint8_t I_exists[ITEM_N], I_tool[ITEM_N], I_tier[ITEM_N], I_food[ITEM_N], I_place[ITEM_N];
extern uint16_t I_icon[ITEM_N], I_maxdmg[ITEM_N];
extern uint8_t I_stack[ITEM_N];
int item_icon(int id, int aux);
int item_isarmor(int id);
int item_armorslot(int id);
int item_armordef(int id);
fx item_speed(int item, int tile);
int item_canharvest(int item, int tile);
int item_attack(int item);
const char* item_name(int id, int aux);

/* ---- world ---- */
#define WS 256
#define WH 128
#define NCHUNK 16
#define NSEC 8192
typedef struct {
    uint8_t* enc[NSEC];
    uint8_t uni[NSEC];
    uint8_t maxbits;
} Pal;
typedef struct {
    int id, count, aux;
} Slot;
typedef struct {
    uint8_t type;
    uint8_t x;
    int16_t y;
    uint8_t z; /* type:1chest 2furnace */
    Slot s[27];
    int burn, cook, lit;
} TE;
enum {
    E_NONE,
    E_ITEM,
    E_PIG,
    E_COW,
    E_SHEEP,
    E_CHICKEN,
    E_ZOMBIE,
    E_SKELETON,
    E_CREEPER,
    E_SPIDER,
    E_PIGZOMBIE,
    E_ARROW,
    E_TNT,
    E_FALLING,
    E_THROWN
};
typedef struct {
    uint8_t type;
    fx x, y, z, vx, vy, vz, yaw, pitch;
    fx ox, oy, oz, oyaw;
    int hp, age, timer, fuse, aux, attack_time;
    int item, count;
    uint8_t onground, inwater, removed, dir, horizontal_collision;
    fx walk, walkO, walkSpeed, walkSpeedO;
    int hurt, death;
    int target, owner;
    fx bw, bh;
} Ent;
#define MAXE 96
#define MAXTE 64
typedef struct {
    Pal blocks, data, sky, blk;
    uint8_t height[WS * WS];
    uint8_t dirty[256];                  /* chunk changed since save */
    uint32_t meshdirty[NCHUNK * NCHUNK]; /* one bit per 4-block section */
    int64_t time;
    int seed, gametype, skydark;
    int spawnX, spawnY, spawnZ;
    char name[32], folder[40];
    Ent ents[MAXE];
    TE tes[MAXTE];
    /* pending block ticks */
    int tkPos[512], tkId[512];
    int64_t tkTime[512];
    int tkN;
} Level;
extern Level L;
void world_reset(void);
/* A 16x16x4 section and its six immediate block neighbors. Strides keep
 * vertical columns contiguous, matching palette storage. */
enum { MESH_Z = 6, MESH_X = 18 * MESH_Z, MESH_FIRST = MESH_X + MESH_Z + 1 };
typedef struct {
    uint8_t blocks[18 * MESH_X], data[1024];
} MeshCells;
void world_mesh_cells(int section, MeshCells* cells);
void world_set_section(Pal* layer, int section, const uint8_t values[1024]);
int iswater(int id);
extern Ent* P; /* player entity (ents[0]) */
int wget(int x, int y, int z);
int wdata(int x, int y, int z);
int wsky(int x, int y, int z);
int wblk(int x, int y, int z);
void wset(int x, int y, int z, int id, int data);
void wset_raw(int x, int y, int z, int id, int data);
int wlight(int x, int y, int z); /* 0..15 effective */
int wlightcode(int x, int y, int z);
int wbr(int code); /* ramp 0..255 */
void world_relight_all(void);
void world_relight_at(int x, int y, int z);
void world_tick(void);
void world_addtick(int x, int y, int z, int id, int delay);
void world_explode(fx cx, fx cy, fx cz, fx r, int src);
int wtop(int x, int z);
void mark_mesh(int x, int y, int z);
extern uint8_t BR[16];
extern fx BRF[16];
/* collision */
int collect_boxes(fx x0, fx y0, fx z0, fx x1, fx y1, fx z1, fx* out, int max);
void ent_move(Ent* e, fx dx, fx dy, fx dz);
int ent_free(Ent* e, fx dx, fx dy, fx dz);

/* ---- generation ---- */
void gen_world(int seed, int gametype, const char* name);

/* ---- entities ---- */
void ents_tick(void);
Ent* ent_spawn(int type, fx x, fx y, fx z);
void ent_hurt(Ent* e, int dmg, Ent* src);
void player_tick(void);
void player_init(int creative);
void ent_interact(Ent* e); /* right-click mob */
extern fx g_yaw, g_pitch;
extern int g_creative, g_peaceful, g_thirdperson;
extern int g_health, g_air, g_armor[4], g_armordmg[4];
extern int g_flying, g_sneak, g_onfire;
extern fx g_fall;
void player_hurt(int dmg, Ent* src);
void player_respawn(void);

/* ---- game / inventory ---- */
#define INV_N 36
#define HOT_N 7
extern Slot inv[INV_N];
extern int hotlink[HOT_N]; /* index into inv, -1 empty; last slot = inventory button */
extern int hotsel;
extern Slot craft_out;
void inv_init(int creative);
int inv_add(int id, int n, int aux);
int creative_item_count(void);
int creative_item_at(int index, int* id, int* aux);
void inv_select_creative(int id, int aux);
void inv_use_sel(void);
void inv_damage_sel(int n);
int sel_id(void), sel_aux(void), sel_count(void);
void game_tick(void);
void game_press_mine(void);
void game_release_mine(void);
void game_press_use(void);
void game_tick_mine(void);
extern int g_mining, g_breakx, g_breaky, g_breakz, g_breakface;
extern fx g_breakprog;
extern int g_hitx, g_hity, g_hitz, g_hitface, g_has_hit;
extern fx g_hitbounds[6]; /* selected collision box, in world coordinates */
int raycast(fx reach);
/* crafting */
typedef struct {
    int out, cnt, aux, station;
    int ing[4][3];
    int ning;
} Recipe;
extern const Recipe RECIPES[];
extern const int RECIPE_N;
int recipe_can(const Recipe*);
void recipe_craft(const Recipe*);
/* furnace smelt */
int smelt_result(int id, int aux);
int fuel_time(int id);
/* messages */
void msg(const char* s);

/* ---- render ---- */
void ren_frame(void);
void ren_invalidate(void);
extern int g_renderdist; /* blocks */
extern fx g_camx, g_camy, g_camz;
void ren_particles(void);
void spawn_break_particles(int x, int y, int z, int id, int data);
void spawn_smoke(fx x, fx y, fx z);
void spawn_flame(fx x, fx y, fx z);
void spawn_explode(fx x, fx y, fx z);
void spawn_crit(fx x, fx y, fx z);

/* ---- UI ---- */
enum {
    SCR_NONE,
    SCR_TITLE,
    SCR_CONTROLS,
    SCR_DELETE,
    SCR_WORLDS,
    SCR_CREATE,
    SCR_PAUSE,
    SCR_OPTIONS,
    SCR_DEATH,
    SCR_INV,
    SCR_CRAFT,
    SCR_FURNACE,
    SCR_CHEST,
    SCR_ARMOR,
    SCR_TEXT
};
extern int g_screen;
void ui_open(int scr);
/* Pass S40_KEY_DOWN/REPEAT/UP; screen changes end the previous key's repeat. */
void ui_key(int key, int event_type);
void ui_render(void);
void hud_render(void);
extern int g_running;
extern char g_textbuf[32];
extern int g_textcb; /* callback id for text entry */
void ui_text_done(const char* s);
/* world list */
typedef struct {
    char folder[40], name[32];
    int gametype;
    int64_t last;
} WorldInfo;
extern WorldInfo g_worlds[32];
extern int g_worldn;
void worlds_scan(void);

/* ---- storage ---- */
int store_save(void);
int store_load(const char* folder);
void store_delete(const char* folder);
void store_setroot(void);
int store_can_create(void);
int store_is_card(void);
int store_copy_to_other(void);
FILE* store_open_options(const char* mode);
void store_new_folder(void);

/* ---- sound ---- */
void snd_init(void);
void snd_play(const char* name, int vol);
void snd_play_at(const char* name, fx x, fx y, fx z, int vol);
void snd_frame(void);
void snd_close(void);
extern int g_sound_on;

/* ---- input actions ---- */
enum {
    A_FWD,
    A_BACK,
    A_LEFT,
    A_RIGHT,
    A_JUMP,
    A_MINE,
    A_USE,
    A_LOOKUP,
    A_LOOKDOWN,
    A_TURNL,
    A_TURNR,
    A_SNEAK,
    A_PREV,
    A_NEXT,
    A_INV,
    A_CRAFT,
    A_PAUSE,
    A_N
};
extern s40_input_state g_input;
void input_init(void);
int input_control_key(int key);
void input_handle_event(const s40_event* event);
void main_loop(void);

/* ---- misc ---- */
void* xmalloc(size_t n);
void* xrealloc(void* p, size_t n);
extern int g_opt_renderdist, g_opt_sound, g_opt_peaceful, g_opt_inverty, g_opt_autojump;
extern int g_opt_sens, g_opt_card;
void options_load(void);
void options_save(void);
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
