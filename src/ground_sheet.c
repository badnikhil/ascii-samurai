#include "ground_sheet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "noise.h"

#define HEIGHT_COLS (GROUND_LOOK_COLS + 2) /* one more on each side, for the slope */
#define NO_POST INT32_MIN                  /* and no row */
#define POST_ROWS 4                        /* one south of the near post, two north of it */
#define BROOK_REACH 2 /* posts south and north of the nearest one: one to blend, one to bend */
#define BROOK_ROWS (2 * BROOK_REACH + 1)
#define BEND_SIZE_M 9.0f /* the streams wind a little between the posts they run along */
#define BEND_M 3.0f      /* times noise that is 0.5 +- 0.16, */
#define BEND_MOST_M 1.0f /* but no more than this */
#define SALT_BEND 0x62656e64u
#define SALT_SOIL 0x736f696cu
#define ROOT_OF_CATCHMENT_STEP 0.12598816f /* 1 / sqrt(CATCHMENT_STEPS_PER_M) */

typedef struct { /* the ground along some columns, on its way from south to north */
    const Terrain *terrain;
    const Biomes *biomes;
    LookLattice lattice;
    int32_t col, cols, stride; /* the first column worked out, how many, and from one to the next */
    int32_t near_post;         /* the terrain row of posts[1] */
    int32_t brook_post;        /* the terrain row of brooks[BROOK_REACH] */
    float posts[POST_ROWS][HEIGHT_COLS];          /* heights on some terrain rows, */
    float post_rise[POST_ROWS][GROUND_LOOK_COLS]; /* and how far they rise over a metre east */
    float brooks[BROOK_ROWS][GROUND_LOOK_COLS];   /* 4th roots of the catchments on some of them */
    float bend_m[GROUND_LOOK_COLS];               /* how far north the streams are moved */
    float heights[3][HEIGHT_COLS];                /* of three rows of cells */
    float rise_north[GROUND_LOOK_COLS], rise_east[GROUND_LOOK_COLS];
    float stream_root_m[GROUND_LOOK_COLS];
    int32_t soil[GROUND_LOOK_COLS];
    LookMemory memory;
} Swath;

typedef struct { /* how much each of three posts counts at a point between them */
    float before, middle, after;
} Blend;

static void cover(GroundSheet *sheet, const SheetSource *source, SheetRect rect,
                  const MappedLand *land);
static bool same_source(const SheetSource *a, const SheetSource *b);
static SheetRect overlap(SheetRect a, SheetRect b);
static bool is_empty(SheetRect rect);
static void work_out(GroundSheet *sheet, const MappedLand *land, SheetRect rect);
static void work_out_cut(GroundSheet *sheet, SheetRect rect);
static int32_t stride_of(const LookLattice *lattice);
static void work_out_swath(GroundSheet *sheet, const MappedLand *land, SheetRect rect);
static void lay_heights(Swath *swath, int32_t row, float *out_heights);
static void lay_posts(Swath *swath, int32_t near_post);
static void lay_rise(Swath *swath, int32_t row);
static void lay_streams(Swath *swath, int32_t row);
static void lay_soil(void *from, int32_t row, const int32_t *wanted);
static void lay_brooks(const Swath *swath, int32_t post, float *out_brooks);
static float brook_at(const Terrain *t, int32_t post, float at_x);
static Blend blend_at(float from_middle);
static float ground_y(const Swath *swath, int32_t row);
static float bend_at(float along_m);

GroundPlace ground_place_at(MappedLand land, Vec2 at_m, uint32_t bits) {
    const Terrain *t = land.terrain;
    const float x = terrain_clamp(at_m.x, t->last_x_m), y = terrain_clamp(at_m.y, t->last_y_m);
    const Vec2 rise = { terrain_height(t, x + 0.5f, y) - terrain_height(t, x - 0.5f, y),
                        terrain_height(t, x, y + 0.5f) - terrain_height(t, x, y - 0.5f) };
    float root = 0;
    if (t->catchment) { /* as lay_streams does it */
        const float bent = y + bend_at(x);
        const int32_t post = floor_to_i32(bent + 0.5f);
        const Blend by = blend_at(bent - (float)post);
        root = by.before * brook_at(t, post - 1, x + bend_at((float)(post - 1))) +
               by.middle * brook_at(t, post, x + bend_at((float)post)) +
               by.after * brook_at(t, post + 1, x + bend_at((float)(post + 1)));
    }
    return (GroundPlace){ terrain_height(t, x, y) - t->sea_level_m, vec2_len(rise), root * root,
                          BIOME_GROUND[biomes_spot(land.biomes, at_m, bits)] };
}

bool ground_sheet_init(GroundSheet *sheet, int32_t screen_cols) {
    *sheet = (GroundSheet){ .cols = 1, .rows = GROUND_SHEET_ROWS };
    while (sheet->cols < screen_cols + 2) {
        sheet->cols *= 2;
    }
    const size_t cells = (size_t)sheet->cols * (size_t)sheet->rows;
    sheet->height_m = malloc(cells * sizeof *sheet->height_m);
    sheet->code = malloc(cells * sizeof *sheet->code);
    if (!sheet->height_m || !sheet->code) {
        fprintf(stderr, "ground sheet: cannot allocate %dx%d cells\n", sheet->cols, sheet->rows);
        ground_sheet_free(sheet);
        return false;
    }
    return true;
}

void ground_sheet_free(GroundSheet *sheet) {
    free(sheet->height_m);
    free(sheet->code);
    *sheet = (GroundSheet){ 0 };
}

void ground_sheet_cover(GroundSheet *sheet, MappedLand land, const LookLattice *lattice,
                        SheetRect rect) {
    const Terrain *t = land.terrain;
    const SheetSource source = { *lattice,           t->height,     t->catchment,
                                 land.biomes->biome, t->posts_hash, biomes_hash(land.biomes),
                                 t->sea_level_m };
    cover(sheet, &source, rect, &land);
}

void ground_sheet_cover_cut(GroundSheet *sheet, const LookLattice *lattice, SheetRect rect) {
    cover(sheet, &(SheetSource){ .lattice = *lattice }, rect, NULL);
}

/* land: NULL for a cut */
static void cover(GroundSheet *sheet, const SheetSource *source, SheetRect rect,
                  const MappedLand *land) {
    if (!same_source(source, &sheet->source)) {
        sheet->source = *source;
        sheet->known = (SheetRect){ 0 };
    }
    const SheetRect kept = overlap(sheet->known, rect);
    if (is_empty(kept)) {
        work_out(sheet, land, rect);
    } else {
        work_out(sheet, land, (SheetRect){ rect.col0, rect.row0, rect.col1, kept.row0 });
        work_out(sheet, land, (SheetRect){ rect.col0, kept.row1, rect.col1, rect.row1 });
        work_out(sheet, land, (SheetRect){ rect.col0, kept.row0, kept.col0, kept.row1 });
        work_out(sheet, land, (SheetRect){ kept.col1, kept.row0, rect.col1, kept.row1 });
    }
    sheet->known = rect;
}

static bool same_source(const SheetSource *a, const SheetSource *b) {
    return a->height == b->height && a->catchment == b->catchment &&
           a->posts_hash == b->posts_hash && a->biome == b->biome &&
           a->biomes_hash == b->biomes_hash && a->sea_level_m == b->sea_level_m &&
           a->lattice.m_per_col == b->lattice.m_per_col &&
           a->lattice.m_per_row == b->lattice.m_per_row &&
           a->lattice.offset_m.x == b->lattice.offset_m.x &&
           a->lattice.offset_m.y == b->lattice.offset_m.y;
}

static SheetRect overlap(SheetRect a, SheetRect b) {
    return (SheetRect){ a.col0 > b.col0 ? a.col0 : b.col0, a.row0 > b.row0 ? a.row0 : b.row0,
                        a.col1 < b.col1 ? a.col1 : b.col1, a.row1 < b.row1 ? a.row1 : b.row1 };
}

static bool is_empty(SheetRect rect) {
    return rect.col1 <= rect.col0 || rect.row1 <= rect.row0;
}

/* a swath of columns at a time, so that all scratch is small and of a fixed size */
static void work_out(GroundSheet *sheet, const MappedLand *land, SheetRect rect) {
    if (is_empty(rect)) {
        return;
    }
    for (int32_t col = rect.col0; col < rect.col1; col += GROUND_LOOK_COLS) {
        const int32_t end = col + GROUND_LOOK_COLS < rect.col1 ? col + GROUND_LOOK_COLS : rect.col1;
        const SheetRect swath = { col, rect.row0, end, rect.row1 };
        if (land) {
            work_out_swath(sheet, land, swath);
        } else {
            work_out_cut(sheet, swath);
        }
    }
}

static void work_out_cut(GroundSheet *sheet, SheetRect rect) {
    LookMemory memory;
    memory.row = NO_POST;
    for (int32_t row = rect.row1 - 1; row >= rect.row0; row--) {
        CutCode codes[GROUND_LOOK_COLS];
        const LookSpan span = { rect.col0, row, rect.col1 - rect.col0, 1 };
        ground_cut_row(&sheet->source.lattice, span, &memory, codes);
        for (int32_t i = 0; i < span.count; i++) {
            sheet->code[ground_sheet_index(sheet, rect.col0 + i, row)] = codes[i];
        }
    }
}

/* While the zoom glides, all of the ground is worked out anew in every frame. Then only every other
 * column is, and stands for two: nobody can tell in the 0.3 s that it lasts.
 * PERF: bare rock 1.6 -> 0.9 ms a frame. */
static int32_t stride_of(const LookLattice *lattice) {
    return lattice->offset_m.x != 0 || lattice->offset_m.y != 0 ? 2 : 1;
}

static void work_out_swath(GroundSheet *sheet, const MappedLand *land, SheetRect rect) {
    Swath swath;
    const int32_t stride = stride_of(&sheet->source.lattice);
    swath.terrain = land->terrain;
    swath.biomes = land->biomes;
    swath.lattice = sheet->source.lattice;
    swath.stride = stride;
    swath.col = rect.col0 & ~(stride - 1); /* the same ones wherever the picture begins */
    swath.cols = (rect.col1 - swath.col + stride - 1) / stride;
    swath.near_post = swath.brook_post = swath.memory.row = NO_POST;
    for (int32_t i = 0; i < swath.cols; i++) {
        swath.bend_m[i] = bend_at(look_x(&swath.lattice, swath.col + i * stride));
    }
    memset(swath.soil, 0, sizeof swath.soil); /* GROUND_EARTH, where there is no map */
    float *south = swath.heights[0], *here = swath.heights[1], *north = swath.heights[2];
    lay_heights(&swath, rect.row1, south);
    lay_heights(&swath, rect.row1 - 1, here);
    for (int32_t row = rect.row1 - 1; row >= rect.row0; row--) {
        lay_rise(&swath, row); /* before the posts go on to the next row */
        lay_heights(&swath, row - 1, north);
        lay_streams(&swath, row);
        const LookRelief relief = { south,           here,
                                    north,           swath.rise_north,
                                    swath.rise_east, swath.stream_root_m,
                                    swath.soil,      land->biomes->biome ? lay_soil : NULL,
                                    &swath };
        LookCode codes[GROUND_LOOK_COLS];
        ground_look_row(&swath.lattice, swath.terrain->sea_level_m,
                        (LookSpan){ swath.col, row, swath.cols, stride }, &relief, &swath.memory,
                        codes);
        for (int32_t col = rect.col0; col < rect.col1; col++) {
            const int32_t at = ground_sheet_index(sheet, col, row), i = (col - swath.col) / stride;
            const float past = (float)((col - swath.col) % stride) / (float)stride;
            sheet->height_m[at] = lerpf(here[i + 1], here[i + 2], past);
            sheet->code[at] = codes[i];
        }
        float *recycled = south;
        south = here;
        here = north;
        north = recycled;
    }
}

/* The same bilinear sample as terrain_height, split in two: the two rows of posts around y are
 * resampled along x once and reused by every row of cells between them (4 to 16 of them).
 * PERF: 0.100 ms -> 0.040 ms for a whole picture against calling terrain_height per cell. */
static void lay_heights(Swath *swath, int32_t row, float *out_heights) {
    const float y = ground_y(swath, row);
    lay_posts(swath, (int32_t)y);
    const float along = y - (float)swath->near_post;
    for (int32_t i = 0; i < swath->cols + 2; i++) {
        out_heights[i] = lerpf(swath->posts[1][i], swath->posts[2][i], along);
    }
}

static void lay_posts(Swath *swath, int32_t near_post) {
    if (near_post == swath->near_post) {
        return;
    }
    int32_t known = 0;
    /* the rows go north one at a time, so most of the posts are usually known */
    if (near_post == swath->near_post + 1) {
        known = POST_ROWS - 1;
        memmove(swath->posts[0], swath->posts[1], (size_t)known * sizeof swath->posts[0]);
        memmove(swath->post_rise[0], swath->post_rise[1],
                (size_t)known * sizeof swath->post_rise[0]);
    }
    for (int32_t k = known; k < POST_ROWS; k++) {
        const float y = (float)(near_post - 1 + k);
        for (int32_t i = 0; i < swath->cols + 2; i++) {
            const float x = look_x(&swath->lattice, swath->col + (i - 1) * swath->stride);
            swath->posts[k][i] = terrain_height(swath->terrain, x, y);
        }
        for (int32_t i = 0; i < swath->cols && !look_is_map(&swath->lattice); i++) {
            const float x = look_x(&swath->lattice, swath->col + i * swath->stride);
            swath->post_rise[k][i] = terrain_height(swath->terrain, x + 0.5f, y) -
                                     terrain_height(swath->terrain, x - 0.5f, y);
        }
    }
    swath->near_post = near_post;
}

/* From half a metre south to half a metre north, and the same from west to east, like the cut of
 * the side view. From one cell to the next the slope would jump at every post, and with it the
 * border of the rock would run straight along them. */
static void lay_rise(Swath *swath, int32_t row) {
    if (look_is_map(&swath->lattice)) { /* a cell is wider than that */
        memset(swath->rise_north, 0, sizeof swath->rise_north);
        memset(swath->rise_east, 0, sizeof swath->rise_east);
        return;
    }
    const float y = ground_y(swath, row);
    lay_posts(swath, (int32_t)y);
    const float along = y - (float)swath->near_post;
    const int32_t south = along < 0.5f ? 0 : 1; /* the first of the three posts round here */
    const float part = along < 0.5f ? along + 0.5f : along - 0.5f;
    float (*posts)[HEIGHT_COLS] = &swath->posts[south];
    for (int32_t i = 0; i < swath->cols; i++) {
        swath->rise_north[i] =
            lerpf(posts[1][i + 1] - posts[0][i + 1], posts[2][i + 1] - posts[1][i + 1], part);
        swath->rise_east[i] = lerpf(swath->post_rise[1][i], swath->post_rise[2][i], along);
    }
}

/* A stream is a chain of posts, so between posts it would have corners. Three by three of them
 * are blended to round it, and their 4th roots, so that a large stream is not many times as wide
 * as a small one. Where the chain runs straight along the posts it is bent a little. */
static void lay_streams(Swath *swath, int32_t row) {
    if (!swath->terrain->catchment || look_is_map(&swath->lattice)) {
        memset(swath->stream_root_m, 0, sizeof swath->stream_root_m);
        return;
    }
    const float y = ground_y(swath, row);
    const int32_t post = (int32_t)(y + 0.5f);
    if (post != swath->brook_post) {
        int32_t known = 0;
        if (post == swath->brook_post + 1) {
            known = BROOK_ROWS - 1;
            memmove(swath->brooks[0], swath->brooks[1], (size_t)known * sizeof swath->brooks[0]);
        }
        for (int32_t i = known; i < BROOK_ROWS; i++) {
            lay_brooks(swath, post - BROOK_REACH + i, swath->brooks[i]);
        }
        swath->brook_post = post;
    }
    for (int32_t i = 0; i < swath->cols; i++) {
        const float bent = y - (float)post + swath->bend_m[i]; /* -1.5 .. 1.5 posts */
        const int32_t nearest = floor_to_i32(bent + 0.5f), middle = BROOK_REACH + nearest;
        const Blend by = blend_at(bent - (float)nearest);
        const float root = by.before * swath->brooks[middle - 1][i] +
                           by.middle * swath->brooks[middle][i] +
                           by.after * swath->brooks[middle + 1][i];
        swath->stream_root_m[i] = root * root;
    }
}

/* see LookRelief */
static void lay_soil(void *from, int32_t row, const int32_t *wanted) {
    Swath *swath = from;
    const float y = ground_y(swath, row);
    const uint32_t row_key = hash_u32((uint32_t)row + SALT_SOIL * HASH_SALT_MUL);
    const bool is_map = look_is_map(&swath->lattice);
    for (int32_t i = 0; i < swath->cols; i++) {
        if (!wanted[i]) {
            continue;
        }
        const int32_t col = swath->col + i * swath->stride;
        const float x = look_x(&swath->lattice, col);
        if (is_map) {
            swath->soil[i] = GROUND_ON_MAP + (int32_t)biomes_at(swath->biomes, x, y);
        } else {
            const uint32_t bits = hash_u32((uint32_t)col + row_key);
            swath->soil[i] = BIOME_GROUND[biomes_spot(swath->biomes, (Vec2){ x, y }, bits)];
        }
    }
}

static void lay_brooks(const Swath *swath, int32_t post, float *out_brooks) {
    const float bend_m = bend_at((float)post);
    for (int32_t i = 0; i < swath->cols; i++) {
        const float x = look_x(&swath->lattice, swath->col + i * swath->stride);
        out_brooks[i] = brook_at(swath->terrain, post, x + bend_m);
    }
}

/* the 4th root of the catchment, blended over three posts of a row */
static float brook_at(const Terrain *t, int32_t post, float at_x) {
    const int32_t row = post < 0 ? 0 : post < t->posts_y ? post : t->posts_y - 1;
    const uint16_t *catchment = t->catchment + (ptrdiff_t)row * t->posts_x;
    const float x = clampf(at_x, 1, t->last_x_m - 1);
    const int32_t middle = (int32_t)(x + 0.5f);
    const Blend by = blend_at(x - (float)middle);
    const float before = sqrtf(catchment[middle - 1]), at = sqrtf(catchment[middle]);
    const float after = sqrtf(catchment[middle + 1]);
    return (by.before * before + by.middle * at + by.after * after) * ROOT_OF_CATCHMENT_STEP;
}

/* a quadratic B-spline; from_middle: -0.5 .. 0.5 posts */
static Blend blend_at(float from_middle) {
    const float before = 0.5f - from_middle, after = 0.5f + from_middle;
    const Blend blend = { before * before / 2, 0, after * after / 2 };
    return (Blend){ blend.before, 1 - blend.before - blend.after, blend.after };
}

static float ground_y(const Swath *swath, int32_t row) {
    return clampf(look_y(&swath->lattice, row), 0, swath->terrain->last_y_m);
}

/* how far a stream is moved to the side at `along_m` of its way */
static float bend_at(float along_m) {
    const float noise = noise2(along_m / BEND_SIZE_M, 0.5f, SALT_BEND) - 0.5f;
    return clampf(noise * BEND_M, -BEND_MOST_M, BEND_MOST_M);
}
