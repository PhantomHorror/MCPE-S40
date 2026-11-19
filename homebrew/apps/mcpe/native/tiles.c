/* SPDX-License-Identifier: MIT */
#include "mc.h"
uint8_t T_exists[256], T_shape[256], T_opaque[256], T_solid[256], T_lblock[256], T_lemit[256],
        T_layer[256], T_tint[256], T_mat[256], T_replace[256], T_sound[256], T_fastleaves = 1;
fx T_hard[256], T_frict[256], T_resist[256];
uint8_t T_tex[256 * 6];
uint8_t I_exists[ITEM_N], I_tool[ITEM_N], I_tier[ITEM_N], I_food[ITEM_N], I_place[ITEM_N],
        I_stack[ITEM_N];
uint16_t I_icon[ITEM_N], I_maxdmg[ITEM_N];

static const char* NAMES[256];
static const char* INAMES[ITEM_N];

static void reg(int id, const char* n, int tex, fx hard, int mat) {
    T_exists[id] = 1;
    NAMES[id] = n;
    T_shape[id] = SH_CUBE;
    T_opaque[id] = 1;
    T_solid[id] = 1;
    T_lblock[id] = 15;
    T_hard[id] = hard;
    T_mat[id] = mat;
    T_resist[id] = hard * 5;
    for (int f = 0; f < 6; f++)
        T_tex[id * 6 + f] = tex;
}
static void tb(int id, int top, int bot) {
    T_tex[id * 6 + 1] = top;
    T_tex[id * 6] = bot;
}
static void shape(int id, int s) {
    T_shape[id] = s;
    if (s != SH_CUBE) {
        T_opaque[id] = 0;
        T_lblock[id] = 0;
        if (s == SH_CROSS || s == SH_TORCH || s == SH_CROPS || s == SH_LADDER)
            T_solid[id] = 0;
    }
}
static void liquid(int id, int tex, int mat) {
    reg(id, "water", tex, FX(100), mat);
    shape(id, SH_LIQ);
    T_solid[id] = 0;
    T_opaque[id] = 0;
    T_lblock[id] = 3;
    T_replace[id] = 1;
    if (mat == M_LAVA) {
        T_hard[id] = FX(100);
    }
}

void tiles_init(void) {
    for (int i = 0; i < 256; i++) {
        T_frict[i] = FX(0.6);
    }
    reg(STONE, "Stone", 1, FX(1.5), M_STONE);
    reg(GRASS, "Grass", 3, FX(0.6), M_DIRT);
    tb(GRASS, 0, 2);
    T_tint[GRASS] = T_GRASS;
    reg(DIRT, "Dirt", 2, FX(0.5), M_DIRT);
    reg(COBBLE, "Cobblestone", 16, FX(2), M_STONE);
    reg(PLANK, "Wood Planks", 4, FX(2), M_WOOD);
    reg(SAPLING, "Sapling", 15, FX(0), M_PLANT);
    shape(SAPLING, SH_CROSS);
    reg(BEDROCK, "Bedrock", 17, FX(-1), M_STONE);
    liquid(WATER, 205, M_WATER);
    liquid(STILLWATER, 205, M_WATER);
    liquid(LAVA, 237, M_LAVA);
    liquid(STILLLAVA, 237, M_LAVA);
    T_lemit[LAVA] = T_lemit[STILLLAVA] = 15;
    T_lblock[LAVA] = T_lblock[STILLLAVA] = 15;
    reg(SAND, "Sand", 18, FX(0.5), M_SAND);
    reg(GRAVEL, "Gravel", 19, FX(0.6), M_SAND);
    reg(GOLDORE, "Gold Ore", 32, FX(3), M_STONE);
    reg(IRONORE, "Iron Ore", 33, FX(3), M_STONE);
    reg(COALORE, "Coal Ore", 34, FX(3), M_STONE);
    reg(LOG, "Wood", 20, FX(2), M_WOOD);
    tb(LOG, 21, 21);
    reg(LEAVES, "Leaves", 52, FX(0.2), M_LEAVES);
    T_opaque[LEAVES] = 0;
    T_lblock[LEAVES] = 1;
    T_tint[LEAVES] = T_FOLIAGE;
    reg(GLASS, "Glass", 49, FX(0.3), M_GLASS);
    T_opaque[GLASS] = 0;
    T_lblock[GLASS] = 0;
    reg(LAPISORE, "Lapis Ore", 160, FX(3), M_STONE);
    reg(LAPISBLK, "Lapis Block", 144, FX(3), M_STONE);
    reg(SANDSTONE, "Sandstone", 192, FX(0.8), M_STONE);
    tb(SANDSTONE, 176, 208);
    reg(WEB, "Cobweb", 11, FX(4), M_WEB);
    shape(WEB, SH_CROSS);
    T_lblock[WEB] = 1;
    reg(TALLGRASS, "Grass", 39, FX(0), M_PLANT);
    shape(TALLGRASS, SH_CROSS);
    T_tint[TALLGRASS] = T_GRASS;
    T_replace[TALLGRASS] = 1;
    reg(WOOL, "Wool", 64, FX(0.8), M_CLOTH);
    reg(FLOWER, "Dandelion", 13, FX(0), M_PLANT);
    shape(FLOWER, SH_CROSS);
    reg(ROSE, "Rose", 12, FX(0), M_PLANT);
    shape(ROSE, SH_CROSS);
    reg(BROWNMUSH, "Mushroom", 29, FX(0), M_PLANT);
    shape(BROWNMUSH, SH_CROSS);
    T_lemit[BROWNMUSH] = 1;
    reg(REDMUSH, "Mushroom", 28, FX(0), M_PLANT);
    shape(REDMUSH, SH_CROSS);
    reg(GOLDBLK, "Gold Block", 23, FX(3), M_METAL);
    reg(IRONBLK, "Iron Block", 22, FX(5), M_METAL);
    reg(DSLAB, "Double Slab", 5, FX(2), M_STONE);
    tb(DSLAB, 6, 6);
    reg(SLAB, "Slab", 5, FX(2), M_STONE);
    tb(SLAB, 6, 6);
    shape(SLAB, SH_SLAB);
    T_lblock[SLAB] = 15;
    reg(BRICK, "Bricks", 7, FX(2), M_STONE);
    reg(TNT, "TNT", 8, FX(0), M_EXPLO);
    tb(TNT, 9, 10);
    reg(BOOKSHELF, "Bookshelf", 35, FX(1.5), M_WOOD);
    tb(BOOKSHELF, 4, 4);
    reg(MOSSY, "Mossy Cobble", 36, FX(2), M_STONE);
    reg(OBSIDIAN, "Obsidian", 37, FX(10), M_STONE);
    T_resist[OBSIDIAN] = FX(6000);
    reg(TORCH, "Torch", 80, FX(0), M_DECOR);
    shape(TORCH, SH_TORCH);
    T_lemit[TORCH] = 14;
    reg(WOODSTAIR, "Wood Stairs", 4, FX(2), M_WOOD);
    shape(WOODSTAIR, SH_STAIR);
    reg(CHEST, "Chest", 26, FX(2.5), M_WOOD);
    tb(CHEST, 25, 25);
    shape(CHEST, SH_CHEST);
    reg(DIAMONDORE, "Diamond Ore", 50, FX(3), M_STONE);
    reg(DIAMONDBLK, "Diamond Block", 24, FX(5), M_METAL);
    reg(WORKBENCH, "Crafting Table", 60, FX(2.5), M_WOOD);
    tb(WORKBENCH, 43, 4);
    reg(CROPS, "Crops", 88, FX(0), M_PLANT);
    shape(CROPS, SH_CROPS);
    reg(FARMLAND, "Farmland", 2, FX(0.6), M_DIRT);
    tb(FARMLAND, 87, 2);
    shape(FARMLAND, SH_FARM);
    T_lblock[FARMLAND] = 15;
    reg(FURNACE, "Furnace", 45, FX(3.5), M_STONE);
    tb(FURNACE, 62, 62);
    reg(FURNACELIT, "Furnace", 45, FX(3.5), M_STONE);
    tb(FURNACELIT, 62, 62);
    T_lemit[FURNACELIT] = 13;
    reg(WOODDOOR, "Wood Door", 97, FX(3), M_WOOD);
    shape(WOODDOOR, SH_DOOR);
    reg(LADDER, "Ladder", 83, FX(0.4), M_DECOR);
    shape(LADDER, SH_LADDER);
    reg(STONESTAIR, "Stone Stairs", 16, FX(2), M_STONE);
    shape(STONESTAIR, SH_STAIR);
    reg(IRONDOOR, "Iron Door", 98, FX(5), M_METAL);
    shape(IRONDOOR, SH_DOOR);
    reg(REDSTONEORE, "Redstone Ore", 51, FX(3), M_STONE);
    reg(REDSTONELIT, "Redstone Ore", 51, FX(3), M_STONE);
    T_lemit[REDSTONELIT] = 9;
    reg(SNOWLAYER, "Snow", 66, FX(0.1), M_SNOW);
    shape(SNOWLAYER, SH_SNOW);
    T_replace[SNOWLAYER] = 1;
    reg(ICE, "Ice", 67, FX(0.5), M_ICE);
    T_lblock[ICE] = 3;
    T_frict[ICE] = FX(0.98);
    reg(SNOW, "Snow Block", 66, FX(0.2), M_SNOW);
    reg(CACTUS, "Cactus", 70, FX(0.4), M_CACTUS);
    tb(CACTUS, 69, 71);
    shape(CACTUS, SH_CACTUS);
    reg(CLAY, "Clay", 72, FX(0.6), M_CLAY);
    reg(REEDS, "Sugar Cane", 73, FX(0), M_PLANT);
    shape(REEDS, SH_CROSS);
    reg(FENCE, "Fence", 4, FX(2), M_WOOD);
    shape(FENCE, SH_FENCE);
    reg(NETHERRACK, "Netherrack", 103, FX(0.4), M_STONE);
    reg(GLOWSTONE, "Glowstone", 105, FX(0.3), M_GLASS);
    T_lemit[GLOWSTONE] = 15;
    reg(INVISBED, "Bedrock", 0, FX(-1), M_STONE);
    T_opaque[INVISBED] = 0;
    T_lblock[INVISBED] = 0;
    reg(TRAPDOOR, "Trapdoor", 84, FX(3), M_WOOD);
    shape(TRAPDOOR, SH_TRAP);
    reg(STONEBRICK, "Stone Bricks", 54, FX(1.5), M_STONE);
    reg(GLASSPANE, "Glass Pane", 49, FX(0.3), M_GLASS);
    shape(GLASSPANE, SH_PANE);
    reg(MELON, "Melon", 136, FX(1), M_VEG);
    tb(MELON, 137, 137);
    reg(MELONSTEM, "Melon Stem", 111, FX(0), M_PLANT);
    shape(MELONSTEM, SH_CROSS);
    T_tint[MELONSTEM] = T_FOLIAGE;
    reg(FENCEGATE, "Fence Gate", 4, FX(2), M_WOOD);
    shape(FENCEGATE, SH_GATE);
    reg(BRICKSTAIR, "Brick Stairs", 7, FX(2), M_STONE);
    shape(BRICKSTAIR, SH_STAIR);
    reg(STONEBRICKSTAIR, "Stone Brick Stairs", 54, FX(1.5), M_STONE);
    shape(STONEBRICKSTAIR, SH_STAIR);
    reg(NETHERBRICK, "Nether Brick", 224, FX(2), M_STONE);
    reg(NETHERSTAIR, "Nether Stairs", 224, FX(2), M_STONE);
    shape(NETHERSTAIR, SH_STAIR);
    reg(SANDSTAIR, "Sandstone Stairs", 192, FX(0.8), M_STONE);
    shape(SANDSTAIR, SH_STAIR);
    reg(QUARTZ, "Quartz Block", 196, FX(0.8), M_STONE);
    tb(QUARTZ, 198, 211);
    reg(QUARTZSTAIR, "Quartz Stairs", 196, FX(0.8), M_STONE);
    shape(QUARTZSTAIR, SH_STAIR);
    reg(STONECUTTER, "Stonecutter", 168, FX(2.5), M_STONE);
    tb(STONECUTTER, 169, 62);
    reg(GLOWOBS, "Glowing Obsidian", 218, FX(10), M_STONE);
    T_lemit[GLOWOBS] = 13;
    reg(NETHERREACTOR, "Nether Reactor", 234, FX(3), M_METAL);
    reg(UPDATE1, "Update", 252, FX(1), M_DIRT);
    reg(UPDATE2, "Update", 253, FX(1), M_DIRT);
    T_replace[AIR] = 1;
    T_frict[ICE] = FX(0.98);
    /* sounds: 0 stone 1 wood 2 gravel 3 grass 4 glass 5 cloth 6 sand */
    int gs[] = {GLASS, ICE, GLOWSTONE, GLASSPANE};
    for (unsigned i = 0; i < sizeof(gs) / sizeof(int); i++)
        T_sound[gs[i]] = 4;
    int gr[] = {DIRT, GRAVEL, SAND, CLAY, FARMLAND};
    for (unsigned i = 0; i < sizeof(gr) / sizeof(int); i++)
        T_sound[gr[i]] = 2;
    int ga[] = {GRASS, SAPLING, LEAVES, TALLGRASS, FLOWER, ROSE, CACTUS, REEDS, MELON};
    for (unsigned i = 0; i < sizeof(ga) / sizeof(int); i++)
        T_sound[ga[i]] = 3;
    int wo[] = {PLANK,    LOG,    BOOKSHELF, WOODSTAIR, CHEST,    WORKBENCH,
                WOODDOOR, LADDER, FENCE,     FENCEGATE, TRAPDOOR, SIGN};
    for (unsigned i = 0; i < sizeof(wo) / sizeof(int); i++)
        T_sound[wo[i]] = 1;
    int cl[] = {WOOL, SNOW, SNOWLAYER};
    for (unsigned i = 0; i < sizeof(cl) / sizeof(int); i++)
        T_sound[cl[i]] = 5;
    T_sound[SAND] = 6;
    /* items */
    for (int i = 0; i < 256; i++)
        if (T_exists[i]) {
            I_exists[i] = 1;
            I_stack[i] = 64;
            I_icon[i] = T_tex[i * 6 + 2];
            INAMES[i] = NAMES[i];
        }
    static const int toolid[] = {256, 257, 258, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276,
                                 277, 278, 279, 283, 284, 285, 286, 290, 291, 292, 293, 294};
    /* shovel=1 pick=2 axe=3 sword=4 hoe=5 ; tier wood0 stone1 iron2 diamond3 gold4 */
    static const int tk[] = {1, 2, 3, 4, 4, 1, 2, 3, 4, 1, 2, 3, 4,
                             1, 2, 3, 4, 1, 2, 3, 5, 5, 5, 5, 5};
    static const int tt[] = {2, 2, 2, 2, 0, 0, 0, 0, 1, 1, 1, 1, 3,
                             3, 3, 3, 4, 4, 4, 4, 0, 1, 2, 3, 4};
    static const int ic[] = {82, 98, 114, 66, 64, 80,  96,  112, 65,  81,  97,  113, 67,
                             83, 99, 115, 68, 84, 100, 116, 128, 129, 130, 131, 132};
    static const int uses[] = {59, 131, 250, 1561, 32};
    for (unsigned i = 0; i < sizeof(toolid) / sizeof(int); i++) {
        int id = toolid[i];
        I_exists[id] = 1;
        I_tool[id] = tk[i];
        I_tier[id] = tt[i];
        I_icon[id] = ic[i];
        I_stack[id] = 1;
        I_maxdmg[id] = uses[tt[i]];
        INAMES[id] = "Tool";
    }
    INAMES[256] = "Iron Shovel";
    INAMES[257] = "Iron Pickaxe";
    INAMES[258] = "Iron Axe";
    INAMES[267] = "Iron Sword";
    INAMES[268] = "Wood Sword";
    INAMES[272] = "Stone Sword";
    INAMES[276] = "Diamond Sword";
    INAMES[283] = "Gold Sword";
    INAMES[270] = "Wood Pickaxe";
    INAMES[274] = "Stone Pickaxe";
    INAMES[278] = "Diamond Pickaxe";
    static const int food[] = {260, 297, 319, 320, 360, 363, 364, 365, 366, 282};
    static const int fv[] = {4, 5, 3, 8, 2, 3, 8, 2, 6, 8};
    static const int fi[] = {10,         41,          87,         88,          13 + 16 * 6,
                             9 + 16 * 6, 10 + 16 * 6, 9 + 16 * 7, 10 + 16 * 7, 72};
    for (unsigned i = 0; i < sizeof(food) / sizeof(int); i++) {
        int id = food[i];
        I_exists[id] = 1;
        I_food[id] = fv[i];
        I_icon[id] = fi[i];
        I_stack[id] = id == 282 ? 1 : 64;
        INAMES[id] = "Food";
    }
    INAMES[260] = "Apple";
    INAMES[297] = "Bread";
    INAMES[319] = "Raw Porkchop";
    INAMES[320] = "Cooked Porkchop";
    INAMES[363] = "Raw Beef";
    INAMES[364] = "Steak";
    INAMES[365] = "Raw Chicken";
    INAMES[366] = "Cooked Chicken";
    INAMES[282] = "Mushroom Stew";
    static const int misc[] = {261, 262, 263, 264, 265, 266, 280, 281, 287, 288, 289,
                               295, 296, 318, 334, 336, 337, 338, 339, 340, 341, 348,
                               351, 352, 353, 359, 332, 344, 321, 323, 324, 330, 355, 362};
    static const int mi[] = {21, 37, 7,  55,          23, 39, 53, 71, 8,  24, 40,
                             9,  25, 6,  103,         22, 57, 27, 58, 59, 30, 73,
                             78, 28, 13, 13 + 16 * 5, 14, 12, 26, 42, 43, 44, 13 + 16 * 2,
                             14 + 16 * 3};
    for (unsigned i = 0; i < sizeof(misc) / sizeof(int); i++) {
        int id = misc[i];
        I_exists[id] = 1;
        I_icon[id] = mi[i];
        I_stack[id] = 64;
        INAMES[id] = "Item";
    }
    INAMES[261] = "Bow";
    I_maxdmg[261] = 384;
    I_stack[261] = 1;
    INAMES[262] = "Arrow";
    INAMES[263] = "Coal";
    INAMES[264] = "Diamond";
    INAMES[265] = "Iron Ingot";
    INAMES[266] = "Gold Ingot";
    INAMES[280] = "Stick";
    INAMES[281] = "Bowl";
    INAMES[287] = "String";
    INAMES[288] = "Feather";
    INAMES[289] = "Gunpowder";
    INAMES[295] = "Seeds";
    I_place[295] = CROPS;
    INAMES[296] = "Wheat";
    INAMES[318] = "Flint";
    INAMES[334] = "Leather";
    INAMES[336] = "Brick";
    INAMES[337] = "Clay";
    INAMES[338] = "Sugar Cane";
    I_place[338] = REEDS;
    INAMES[339] = "Paper";
    INAMES[340] = "Book";
    INAMES[348] = "Glowstone Dust";
    INAMES[351] = "Dye";
    INAMES[352] = "Bone";
    INAMES[359] = "Shears";
    I_tool[359] = 6;
    I_maxdmg[359] = 238;
    I_stack[359] = 1;
    INAMES[332] = "Snowball";
    I_stack[332] = 16;
    INAMES[344] = "Egg";
    I_stack[344] = 16;
    INAMES[324] = "Wood Door";
    I_place[324] = WOODDOOR;
    I_stack[324] = 1;
    INAMES[330] = "Iron Door";
    I_place[330] = IRONDOOR;
    I_stack[330] = 1;
    INAMES[355] = "Bed";
    I_stack[355] = 1;
    INAMES[362] = "Melon Seeds";
    I_place[362] = MELONSTEM;
    INAMES[321] = "Painting";
    /* armor 298..317 */
    static const int adef[5][4] = {
            {1, 3, 2, 1}, {2, 5, 4, 1}, {2, 6, 5, 2}, {3, 8, 6, 3}, {2, 5, 3, 1}};
    static const int ahealth[4] = {11, 16, 15, 13}, amult[5] = {5, 15, 15, 33, 7};
    for (int i = 0; i < 20; i++) {
        int id = 298 + i;
        I_exists[id] = 1;
        I_stack[id] = 1;
        I_icon[id] = (i & 3) * 16 + (i >> 2);
        I_maxdmg[id] = ahealth[i & 3] * amult[i >> 2];
        INAMES[id] = "Armor";
        (void)adef;
    }
}
int item_isarmor(int id) { return id >= 298 && id <= 317; }
int item_armorslot(int id) { return (id - 298) & 3; }
int item_armordef(int id) {
    static const int d[5][4] = {
            {1, 3, 2, 1}, {2, 5, 4, 1}, {2, 6, 5, 2}, {3, 8, 6, 3}, {2, 5, 3, 1}};
    return item_isarmor(id) ? d[(id - 298) >> 2][(id - 298) & 3] : 0;
}
int tile_tex(int id, int face, int data) {
    switch (id) {
        case GRASS:
            return face == 1 ? 0 : (face == 0 ? 2 : 3);
        case LOG:
            return face <= 1 ? 21 : ((data & 3) == 1 ? 116 : ((data & 3) == 2 ? 117 : 20));
        case LEAVES:
            return T_fastleaves ? 53 : 52;
        case WOOL: {
            static const int w[16] = {64,  210, 194, 178, 162, 146, 130, 114,
                                      225, 209, 193, 177, 161, 145, 129, 113};
            return w[data & 15];
        }
        case SANDSTONE:
            return face == 1 ? 176 : (face == 0 ? 208 : 192);
        case STONEBRICK:
            return data < 3 ? 54 + data : 54;
        case SLAB:
        case DSLAB:
            switch (data & 7) {
                case 1:
                    return face == 1 ? 176 : (face == 0 ? 208 : 192);
                case 2:
                    return 4;
                case 3:
                    return 16;
                case 4:
                    return 7;
                case 5:
                    return 54;
                default:
                    return face <= 1 ? 6 : 5;
            }
        case FURNACE:
        case FURNACELIT:
            if (face <= 1)
                return 62;
            if (face == (data == 0 ? 3 : data))
                return id == FURNACE ? 44 : 61;
            return 45;
        case CROPS:
            return 88 + (data & 7);
        case FARMLAND:
            return face == 1 ? (data > 0 ? 86 : 87) : 2;
        case CHEST:
            return face <= 1 ? 25 : (face == (data == 0 ? 3 : data) ? 27 : 26);
        case WOODDOOR:
            return (data & 8) ? 81 : 97;
        case IRONDOOR:
            return (data & 8) ? 82 : 98;
        case TNT:
            return face == 1 ? 9 : (face == 0 ? 10 : 8);
        case CACTUS:
            return face == 1 ? 69 : (face == 0 ? 71 : 70);
        case QUARTZ:
            return face <= 1 ? 198 : 196;
    }
    return T_tex[id * 6 + face];
}
int tile_drop(int id, int data) {
    (void)data;
    switch (id) {
        case STONE:
            return COBBLE;
        case GRASS:
        case FARMLAND:
            return DIRT;
        case COALORE:
            return 263;
        case DIAMONDORE:
            return 264;
        case LAPISORE:
            return 351;
        case REDSTONEORE:
        case REDSTONELIT:
            return 0;
        case LEAVES:
            return SAPLING;
        case WEB:
            return 287;
        case TALLGRASS:
            return RNDI(8) == 0 ? 295 : 0;
        case DSLAB:
            return SLAB;
        case BOOKSHELF:
            return 340;
        case GLOWOBS:
            return OBSIDIAN;
        case CROPS:
            return data == 7 ? 296 : 0;
        case FURNACELIT:
            return FURNACE;
        case WOODDOOR:
            return (data & 8) ? 0 : 324;
        case IRONDOOR:
            return (data & 8) ? 0 : 330;
        case SNOWLAYER:
        case SNOW:
            return 332;
        case CLAY:
            return 337;
        case REEDS:
            return 338;
        case GLOWSTONE:
            return 348;
        case MELON:
            return 360;
        case GRAVEL:
            return RNDI(10) == 0 ? 318 : GRAVEL;
        case GLASS:
        case GLASSPANE:
        case ICE:
        case BEDROCK:
        case INVISBED:
        case WATER:
        case STILLWATER:
        case LAVA:
        case STILLLAVA:
        case MELONSTEM:
            return 0;
    }
    return id;
}
int tile_dropcount(int id, int data) {
    (void)data;
    switch (id) {
        case LAPISORE:
            return 4 + RNDI(5);
        case GLOWSTONE:
            return 2 + RNDI(3);
        case MELON:
            return 3 + RNDI(5);
        case CLAY:
        case SNOW:
            return 4;
        case BOOKSHELF:
            return 3;
        case DSLAB:
            return 2;
        case LEAVES:
            return RNDI(20) == 0 ? 1 : 0;
        case GLASS:
        case GLASSPANE:
        case ICE:
        case SNOWLAYER:
            return 0;
    }
    return 1;
}
int tile_dropaux(int id, int data) {
    switch (id) {
        case LAPISORE:
            return 4;
        case SAPLING:
        case LEAVES:
            return data & 3;
        case SLAB:
        case DSLAB:
            return data & 7;
        case LOG:
        case WOOL:
        case STONEBRICK:
        case SANDSTONE:
        case QUARTZ:
            return data;
    }
    return 0;
}
int tile_solidblock(int id) {
    int m = T_mat[id];
    if (m == M_LEAVES || m == M_GLASS || m == M_EXPLO || m == M_ICE || m == M_CACTUS)
        return 0;
    if (m == M_AIR || m == M_WATER || m == M_LAVA || m == M_PLANT || m == M_DECOR)
        return 0;
    if (m == M_WEB)
        return 0;
    return T_shape[id] == SH_CUBE || id == DSLAB;
}
const char* tile_name(int id) { return NAMES[id] ? NAMES[id] : "?"; }
const char* item_name(int id, int aux) {
    (void)aux;
    if (id < 256)
        return tile_name(id);
    return INAMES[id] ? INAMES[id] : "?";
}
const char* tile_stepsnd(int id) {
    static const char* n[] = {"stone", "wood", "gravel", "grass", "glass", "cloth", "gravel"};
    return n[T_sound[id]];
}
int item_icon(int id, int aux) {
    if (id == 351)
        return (14 + ((aux >> 3) & 1)) + (4 + (aux & 7)) * 16;
    if (id < 256)
        return tile_tex(id, 2, aux);
    return I_icon[id];
}
fx item_speed(int item, int tile) {
    if (item < 256)
        return FX(1);
    int k = I_tool[item];
    static const int speeds[] = {2, 4, 6, 8, 12};
    fx sp = FXI(speeds[I_tier[item]]);
    int m = T_mat[tile];
    if (k == 1) {
        int sh[] = {GRASS, DIRT, SAND, GRAVEL, SNOWLAYER, SNOW, CLAY, FARMLAND, 0};
        for (int i = 0; sh[i]; i++)
            if (tile == sh[i])
                return sp;
        return FX(1);
    }
    if (k == 2) {
        if (m == M_STONE || m == M_METAL)
            return sp;
        return FX(1);
    }
    if (k == 3) {
        if (m == M_WOOD)
            return sp;
        return FX(1);
    }
    if (k == 4)
        return tile == WEB ? FX(15) : FX(1.5);
    if (k == 6) {
        if (tile == LEAVES || tile == WEB)
            return FX(15);
        if (tile == WOOL)
            return FX(5);
    }
    return FX(1);
}
int item_canharvest(int item, int tile) {
    int m = T_mat[tile];
    if (m != M_STONE && m != M_METAL && m != M_SNOW)
        return 1;
    if (item < 256)
        return 0;
    if (I_tool[item] == 1)
        return tile == SNOWLAYER || tile == SNOW;
    if (I_tool[item] == 2) {
        int lvl = (int[]){0, 1, 2, 3, 0}[I_tier[item]];
        if (tile == OBSIDIAN)
            return lvl == 3;
        if (tile == DIAMONDBLK || tile == DIAMONDORE || tile == GOLDBLK || tile == GOLDORE)
            return lvl >= 2;
        if (tile == IRONBLK || tile == IRONORE || tile == LAPISBLK || tile == LAPISORE)
            return lvl >= 1;
        if (tile == REDSTONEORE || tile == REDSTONELIT)
            return lvl >= 2;
        return m == M_STONE || m == M_METAL;
    }
    return 0;
}
int item_attack(int item) {
    if (item < 256)
        return 1;
    int b = (int[]){0, 1, 2, 3, 0}[I_tier[item]];
    switch (I_tool[item]) {
        case 1:
            return 1 + b;
        case 2:
            return 2 + b;
        case 3:
            return 3 + b;
        case 4:
            return 4 + b;
    }
    return 1;
}

/* collision boxes per shape; returns count, out = x0,y0,z0,x1,y1,z1 (world fx) */
static void box(fx* o, int* n, fx x, fx y, fx z, fx a, fx b, fx c, fx d, fx e, fx f) {
    fx* p = o + (*n) * 6;
    p[0] = x + a;
    p[1] = y + b;
    p[2] = z + c;
    p[3] = x + d;
    p[4] = y + e;
    p[5] = z + f;
    (*n)++;
}
int tile_boxes(int id, int data, int x, int y, int z, fx out[18]) {
    int n = 0;
    fx X = FXI(x), Y = FXI(y), Z = FXI(z);
    if (id == AIR || T_shape[id] == SH_CROSS || id == TORCH || id == LADDER || id == REEDS ||
        id == WATER || id == STILLWATER || id == LAVA || id == STILLLAVA || id == CROPS ||
        id == MELONSTEM || id == WEB)
        return 0;
    switch (T_shape[id]) {
        case SH_SLAB:
            box(out, &n, X, Y, Z, 0, (data & 8) ? FX(0.5) : 0, 0, FX(1),
                (data & 8) ? FX(1) : FX(0.5), FX(1));
            break;
        case SH_FARM:
            box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(0.9375), FX(1));
            break;
        case SH_CACTUS:
            box(out, &n, X, Y, Z, FX(0.0625), 0, FX(0.0625), FX(0.9375), FX(0.9375), FX(0.9375));
            break;
        case SH_SNOW:
            box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(0.125 * ((data & 7) + 1)), FX(1));
            break;
        case SH_CHEST:
            box(out, &n, X, Y, Z, FX(0.0625), 0, FX(0.0625), FX(0.9375), FX(0.875), FX(0.9375));
            break;
        case SH_FENCE:
            box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(1.5), FX(1));
            break;
        case SH_GATE:
            if (!(data & 4))
                box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(1.5), FX(1));
            break;
        case SH_STAIR: {
            box(out, &n, X, Y, Z, 0, (data & 4) ? FX(0.5) : 0, 0, FX(1),
                (data & 4) ? FX(1) : FX(0.5), FX(1));
            int d = data & 3;
            fx a = 0, b = 0, c = 0, e = FX(1), f = FX(1), g = FX(1);
            if (d == 0) {
                a = FX(0.5);
            } else if (d == 1) {
                e = FX(0.5);
            } else if (d == 2) {
                c = FX(0.5);
            } else {
                f = FX(0.5);
            }
            box(out, &n, X, Y, Z, a, (data & 4) ? 0 : FX(0.5), c, e, (data & 4) ? FX(0.5) : FX(1),
                f);
            (void)b;
            (void)g;
            break;
        }
        case SH_DOOR: {
            int d = data & 3;
            int open = data & 4;
            fx t = FX(0.1875);
            if (d == 0)
                box(out, &n, X, Y, Z, 0, 0, 0, open ? FX(1) : t, FX(1), open ? t : FX(1));
            else if (d == 1)
                box(out, &n, X, Y, Z, open ? FX(1) - t : 0, 0, 0, FX(1), FX(1), open ? FX(1) : t);
            else if (d == 2)
                box(out, &n, X, Y, Z, 0, 0, open ? FX(1) - t : 0, open ? t : FX(1), FX(1), FX(1));
            else
                box(out, &n, X, Y, Z, 0, 0, 0, open ? FX(1) : t, FX(1), FX(1));
            break;
        }
        case SH_TRAP: {
            fx t = FX(0.1875);
            if (data & 4) {
                int d = data & 3;
                if (d == 0)
                    box(out, &n, X, Y, Z, 0, 0, FX(1) - t, FX(1), FX(1), FX(1));
                else if (d == 1)
                    box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(1), t);
                else if (d == 2)
                    box(out, &n, X, Y, Z, FX(1) - t, 0, 0, FX(1), FX(1), FX(1));
                else
                    box(out, &n, X, Y, Z, 0, 0, 0, t, FX(1), FX(1));
            } else
                box(out, &n, X, Y, Z, 0, 0, 0, FX(1), t, FX(1));
            break;
        }
        case SH_PANE:
            box(out, &n, X, Y, Z, FX(0.375), 0, FX(0.375), FX(0.625), FX(1), FX(0.625));
            break;
        default:
            box(out, &n, X, Y, Z, 0, 0, 0, FX(1), FX(1), FX(1));
    }
    return n;
}
