#include "ground_sheet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEIGHT_COLS (GROUND_LOOK_COLS + 2) /* one more on each side, for the slope */
#define NO_POST INT32_MIN                  /* and no row */
#define ROOT_OF_CATCHMENT_STEP 0.12598816f /* 1 / sqrt(CATCHMENT_STEPS_PER_M) */

typedef struct { /* the ground along some columns, on its way from south to north */
    const Terrain *terrain;
    LookLattice lattice;
    int32_t col, cols;                 /* the first column and how many */
    int32_t near_post;                 /* the terrain row of posts[0] */
    int32_t brook_post;                /* the terrain row of brooks[1] */
    float posts[2][HEIGHT_COLS];       /* heights on two terrain rows */
    float brooks[3][GROUND_LOOK_COLS]; /* 4th roots of the catchments on three of them */
    float heights[3][HEIGHT_COLS];     /* of three rows of cells */
    float stream_root_m[GROUND_LOOK_COLS];
    LookMemory memory;
} Swath;

typedef struct { /* how much each of three posts counts at a point between them */
    float before, middle, after;
} Blend;

static void cover(GroundSheet *sheet, const SheetSource *source, SheetRect rect, const Terrain *t);
static bool same_source(const SheetSource *a, const SheetSource *b);
static SheetRect overlap(SheetRect a, SheetRect b);
static bool is_empty(SheetRect rect);
static void work_out(GroundSheet *sheet, const Terrain *t, SheetRect rect);
static void work_out_cut(GroundSheet *sheet, SheetRect rect);
static void work_out_swath(GroundSheet *sheet, const Terrain *t, SheetRect rect);
static void lay_heights(Swath *swath, int32_t row, float *out_heights);
static void lay_posts(const Swath *swath, int32_t post, float *out_heights);
static void lay_streams(Swath *swath, int32_t row);
static void lay_brooks(const Swath *swath, int32_t post, float *out_brooks);
static Blend blend_at(float from_middle);
static float ground_y(const Swath *swath, int32_t row);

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

void ground_sheet_cover(GroundSheet *sheet, const Terrain *t, const LookLattice *lattice,
                        SheetRect rect) {
    const SheetSource source = { *lattice, t->height, t->catchment, t->posts_hash, t->sea_level_m };
    cover(sheet, &source, rect, t);
}

void ground_sheet_cover_cut(GroundSheet *sheet, const LookLattice *lattice, SheetRect rect) {
    cover(sheet, &(SheetSource){ .lattice = *lattice }, rect, NULL);
}

/* t: NULL for a cut */
static void cover(GroundSheet *sheet, const SheetSource *source, SheetRect rect, const Terrain *t) {
    if (!same_source(source, &sheet->source)) {
        sheet->source = *source;
        sheet->known = (SheetRect){ 0 };
    }
    const SheetRect kept = overlap(sheet->known, rect);
    if (is_empty(kept)) {
        work_out(sheet, t, rect);
    } else {
        work_out(sheet, t, (SheetRect){ rect.col0, rect.row0, rect.col1, kept.row0 });
        work_out(sheet, t, (SheetRect){ rect.col0, kept.row1, rect.col1, rect.row1 });
        work_out(sheet, t, (SheetRect){ rect.col0, kept.row0, kept.col0, kept.row1 });
        work_out(sheet, t, (SheetRect){ kept.col1, kept.row0, rect.col1, kept.row1 });
    }
    sheet->known = rect;
}

static bool same_source(const SheetSource *a, const SheetSource *b) {
    return a->height == b->height && a->catchment == b->catchment &&
           a->posts_hash == b->posts_hash && a->sea_level_m == b->sea_level_m &&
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
static void work_out(GroundSheet *sheet, const Terrain *t, SheetRect rect) {
    if (is_empty(rect)) {
        return;
    }
    for (int32_t col = rect.col0; col < rect.col1; col += GROUND_LOOK_COLS) {
        const int32_t end = col + GROUND_LOOK_COLS < rect.col1 ? col + GROUND_LOOK_COLS : rect.col1;
        const SheetRect swath = { col, rect.row0, end, rect.row1 };
        if (t) {
            work_out_swath(sheet, t, swath);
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
        const LookSpan span = { rect.col0, row, rect.col1 - rect.col0 };
        ground_cut_row(&sheet->source.lattice, span, &memory, codes);
        for (int32_t i = 0; i < span.count; i++) {
            sheet->code[ground_sheet_index(sheet, rect.col0 + i, row)] = codes[i];
        }
    }
}

static void work_out_swath(GroundSheet *sheet, const Terrain *t, SheetRect rect) {
    Swath swath;
    swath.terrain = t;
    swath.lattice = sheet->source.lattice;
    swath.col = rect.col0;
    swath.cols = rect.col1 - rect.col0;
    swath.near_post = swath.brook_post = swath.memory.row = NO_POST;
    float *south = swath.heights[0], *here = swath.heights[1], *north = swath.heights[2];
    lay_heights(&swath, rect.row1, south);
    lay_heights(&swath, rect.row1 - 1, here);
    for (int32_t row = rect.row1 - 1; row >= rect.row0; row--) {
        lay_heights(&swath, row - 1, north);
        lay_streams(&swath, row);
        const LookRelief relief = { south, here, north, swath.stream_root_m };
        LookCode codes[GROUND_LOOK_COLS];
        ground_look_row(&swath.lattice, t->sea_level_m, (LookSpan){ rect.col0, row, swath.cols },
                        &relief, &swath.memory, codes);
        for (int32_t i = 0; i < swath.cols; i++) {
            const int32_t at = ground_sheet_index(sheet, rect.col0 + i, row);
            sheet->height_m[at] = here[i + 1];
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
    const int32_t near_post = (int32_t)y;
    if (near_post != swath->near_post) {
        /* the rows go north one at a time, so the far posts usually become the near ones */
        if (near_post == swath->near_post + 1) {
            memcpy(swath->posts[0], swath->posts[1], sizeof swath->posts[0]);
        } else {
            lay_posts(swath, near_post, swath->posts[0]);
        }
        lay_posts(swath, near_post + 1, swath->posts[1]);
        swath->near_post = near_post;
    }
    const float along = y - (float)near_post;
    for (int32_t i = 0; i < swath->cols + 2; i++) {
        out_heights[i] = lerpf(swath->posts[0][i], swath->posts[1][i], along);
    }
}

static void lay_posts(const Swath *swath, int32_t post, float *out_heights) {
    for (int32_t i = 0; i < swath->cols + 2; i++) {
        const float x = look_x(&swath->lattice, swath->col - 1 + i);
        out_heights[i] = terrain_height(swath->terrain, x, (float)post);
    }
}

/* A stream is a chain of posts, so between posts it would have corners. Three by three of them
 * are blended to round it, and their 4th roots, so that a large stream is not many times as wide
 * as a small one. */
static void lay_streams(Swath *swath, int32_t row) {
    if (!swath->terrain->catchment || look_is_map(&swath->lattice)) {
        memset(swath->stream_root_m, 0, sizeof swath->stream_root_m);
        return;
    }
    const float y = ground_y(swath, row);
    const int32_t post = (int32_t)(y + 0.5f);
    if (post != swath->brook_post) {
        if (post == swath->brook_post + 1) {
            memmove(swath->brooks[0], swath->brooks[1], 2 * sizeof swath->brooks[0]);
        } else {
            lay_brooks(swath, post - 1, swath->brooks[0]);
            lay_brooks(swath, post, swath->brooks[1]);
        }
        lay_brooks(swath, post + 1, swath->brooks[2]);
        swath->brook_post = post;
    }
    const Blend by = blend_at(y - (float)post);
    for (int32_t i = 0; i < swath->cols; i++) {
        const float root = by.before * swath->brooks[0][i] + by.middle * swath->brooks[1][i] +
                           by.after * swath->brooks[2][i];
        swath->stream_root_m[i] = root * root;
    }
}

static void lay_brooks(const Swath *swath, int32_t post, float *out_brooks) {
    const Terrain *t = swath->terrain;
    const int32_t row = post < 0 ? 0 : post < t->posts_y ? post : t->posts_y - 1;
    const uint16_t *catchment = t->catchment + (ptrdiff_t)row * t->posts_x;
    for (int32_t i = 0; i < swath->cols; i++) {
        const float x = clampf(look_x(&swath->lattice, swath->col + i), 1, t->last_x_m - 1);
        const int32_t middle = (int32_t)(x + 0.5f);
        const Blend by = blend_at(x - (float)middle);
        const float before = sqrtf(catchment[middle - 1]), at = sqrtf(catchment[middle]);
        const float after = sqrtf(catchment[middle + 1]);
        out_brooks[i] =
            (by.before * before + by.middle * at + by.after * after) * ROOT_OF_CATCHMENT_STEP;
    }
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
