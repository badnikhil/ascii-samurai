#include "water_beds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "land_survey.h"
#include "noise.h"
#include "river_pool.h"

/* pond */
#define SHORE_WINDS_M 7.0f /* in and out, together */
#define SHORE_SIZE_M 9.0f
#define SHORE_SALT 13u
#define POND_DEPTH_M 2.2f
#define POND_SLOPE 0.2f       /* of its shore, above and below the water */
#define POND_ABOVE_SEA_M 0.3f /* its deepest place, at least */
#define RIM_M 4.0f            /* so wide is the ring of land that has to hold the water */
#define POND_REACH_M (POND_RADIUS_M + 12)

/* rivers */
#define RIVER_FULL_ROOT_M 240.0f /* of the largest ones; between, everything grows evenly */
#define SMALL_DEPTH_M 0.2f
#define LARGE_DEPTH_M 0.6f
#define SMALL_FLOOR_M 0.5f /* half the width of the level bottom */
#define LARGE_FLOOR_M 1.5f
#define RIVER_FREEBOARD_M 0.1f
#define BANK_SLOPE 0.3f
#define BANK_REACH_M 4.0f   /* from the edge of the bottom: beyond it the land stays as it is */
#define LEAST_FALL_M 0.001f /* from post to post */
#define SEALED_M 0.05f      /* over the water, where a low bank made the bed go deeper */
#define MOST_PASSES 8       /* two do on all islands looked at */
#define NO_RIVER (-1)

typedef struct {
    float depth_m, floor_m;
} RiverSize;

typedef struct {
    int32_t post;
    float natural_m, bed_m;
    RiverSize size;
} RiverPost;

typedef struct {
    Terrain *terrain;
    float *natural_m; /* the heights as they were */
    int32_t *nearest; /* for each post the RiverPost it is a bank of, or NO_RIVER */
    RiverPost *line;  /* from the highest to the lowest */
    int32_t count;
} RiverCut;

static RiverSize river_size(float root_m);
static bool is_river(const Terrain *t, int32_t post);
static int32_t find_line(RiverCut *cut);
static int by_height(const void *a, const void *b);
static void share_banks(RiverCut *cut);
static void share_bank_of(RiverCut *cut, int32_t index);
static float apart_m(const Terrain *t, int32_t a, int32_t b);
static void run_downhill(RiverCut *cut);
static int32_t downstream(const RiverCut *cut, int32_t post);
static void press(RiverCut *cut);
static int32_t seal(RiverCut *cut);

float pond_inside_m(const PondSite *site, Vec2 at_m) {
    const float winding =
        noise2(at_m.x / SHORE_SIZE_M, at_m.y / SHORE_SIZE_M, site->seed + SHORE_SALT) - 0.5f;
    return POND_RADIUS_M - SHORE_WINDS_M * winding - vec2_len(vec2_sub(at_m, site->at_m));
}

float water_beds_dig_pond(Terrain *t, const PondSite *site) {
    const int32_t x0 = (int32_t)fmaxf(site->at_m.x - POND_REACH_M, 0);
    const int32_t y0 = (int32_t)fmaxf(site->at_m.y - POND_REACH_M, 0);
    const int32_t x1 = (int32_t)fminf(site->at_m.x + POND_REACH_M, t->last_x_m);
    const int32_t y1 = (int32_t)fminf(site->at_m.y + POND_REACH_M, t->last_y_m);
    float rim_m = INFINITY;
    for (int32_t y = y0; y <= y1; y++) {
        for (int32_t x = x0; x <= x1; x++) {
            const float inside_m = pond_inside_m(site, (Vec2){ (float)x, (float)y });
            const bool is_rim = inside_m < 0 && inside_m > -RIM_M;
            rim_m = is_rim ? fminf(rim_m, t->height[x + y * t->posts_x]) : rim_m;
        }
    }
    const float level_m = rim_m - POND_FREEBOARD_M;
    const float depth_m = fminf(POND_DEPTH_M, level_m - t->sea_level_m - POND_ABOVE_SEA_M);
    const float to_floor_m = 2 * depth_m / POND_SLOPE; /* a parabola that starts with this slope */
    for (int32_t y = y0; y <= y1; y++) {
        for (int32_t x = x0; x <= x1; x++) {
            const float inside_m = pond_inside_m(site, (Vec2){ (float)x, (float)y });
            const float left = 1 - fminf(inside_m / to_floor_m, 1);
            const float bowl_m = inside_m < 0 ? level_m - POND_SLOPE * inside_m
                                              : level_m - depth_m * (1 - left * left);
            float *post = &t->height[x + y * t->posts_x];
            *post = fminf(*post, bowl_m);
        }
    }
    return level_m;
}

static RiverSize river_size(float root_m) {
    const float large = clampf((root_m - RIVER_ROOT_M) / (RIVER_FULL_ROOT_M - RIVER_ROOT_M), 0, 1);
    return (RiverSize){ lerpf(SMALL_DEPTH_M, LARGE_DEPTH_M, large),
                        lerpf(SMALL_FLOOR_M, LARGE_FLOOR_M, large) };
}

float river_half_width_m(float root_m) {
    const RiverSize size = river_size(root_m);
    return size.floor_m + size.depth_m / BANK_SLOPE;
}

float river_depth_m(float root_m) {
    return river_size(root_m).depth_m;
}

bool water_beds_cut_rivers(Terrain *t) {
    const size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    RiverCut cut = { .terrain = t,
                     .natural_m = malloc(posts * sizeof *cut.natural_m),
                     .nearest = malloc(posts * sizeof *cut.nearest) };
    if (cut.natural_m && cut.nearest) {
        memcpy(cut.natural_m, t->height, posts * sizeof *cut.natural_m);
        cut.line = malloc(((size_t)find_line(&cut) + 1) * sizeof *cut.line);
    }
    const bool has_memory = cut.line != NULL;
    if (has_memory) {
        find_line(&cut);
        qsort(cut.line, (size_t)cut.count, sizeof *cut.line, by_height);
        share_banks(&cut);
        for (int32_t pass = 0, low = 1; low > 0 && pass < MOST_PASSES; pass++) {
            run_downhill(&cut);
            press(&cut);
            low = seal(&cut);
        }
    } else {
        fprintf(stderr, "water beds: cannot allocate the rivers of %zu posts\n", posts);
    }
    free(cut.natural_m);
    free(cut.nearest);
    free(cut.line);
    return has_memory;
}

static bool is_river(const Terrain *t, int32_t post) {
    return terrain_post_root_m(t, post) >= RIVER_ROOT_M;
}

/* Counts the posts that rivers run through, and writes them down if there is room. The line ends
 * in the sea, where it is as deep as the river. */
static int32_t find_line(RiverCut *cut) {
    const Terrain *t = cut->terrain;
    cut->count = 0;
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        const RiverSize size = river_size(terrain_post_root_m(t, post));
        const float natural_m = cut->natural_m[post], mouth_m = t->sea_level_m - size.depth_m;
        if (!is_river(t, post) || natural_m < mouth_m) {
            continue;
        }
        if (cut->line) {
            const float bed_m =
                natural_m < t->sea_level_m ? mouth_m : natural_m - size.depth_m - RIVER_FREEBOARD_M;
            cut->line[cut->count] = (RiverPost){ post, natural_m, bed_m, size };
        }
        cut->count++;
    }
    return cut->count;
}

static int by_height(const void *a, const void *b) {
    const RiverPost *one = a, *other = b;
    if (one->natural_m != other->natural_m) {
        return one->natural_m > other->natural_m ? -1 : 1;
    }
    return one->post < other->post ? -1 : 1;
}

/* each post near a river belongs to the nearest post of its line, of equal ones to the highest */
static void share_banks(RiverCut *cut) {
    const Terrain *t = cut->terrain;
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        cut->nearest[post] = NO_RIVER;
    }
    for (int32_t index = 0; index < cut->count; index++) {
        share_bank_of(cut, index);
    }
}

static void share_bank_of(RiverCut *cut, int32_t index) {
    const Terrain *t = cut->terrain;
    const int32_t river = cut->line[index].post;
    const float reach_m = cut->line[index].size.floor_m + BANK_REACH_M;
    const int32_t around = (int32_t)reach_m;
    const int32_t col = river % t->posts_x, row = river / t->posts_x;
    for (int32_t y = row - around; y <= row + around; y++) {
        for (int32_t x = col - around; x <= col + around; x++) {
            const int32_t post = x + y * t->posts_x;
            if (x < 0 || y < 0 || x >= t->posts_x || y >= t->posts_y ||
                apart_m(t, post, river) > reach_m) {
                continue;
            }
            const int32_t old = cut->nearest[post];
            if (old == NO_RIVER ||
                apart_m(t, post, river) < apart_m(t, post, cut->line[old].post)) {
                cut->nearest[post] = index;
            }
        }
    }
}

static float apart_m(const Terrain *t, int32_t a, int32_t b) {
    const Vec2 apart = { (float)(a % t->posts_x - b % t->posts_x),
                         (float)(a / t->posts_x - b / t->posts_x) };
    return vec2_len(apart);
}

/* wherever a bed was lowered, what lies downstream follows */
static void run_downhill(RiverCut *cut) {
    for (int32_t index = 0; index < cut->count; index++) {
        const RiverPost *here = &cut->line[index];
        const int32_t next = downstream(cut, here->post);
        if (next != NO_RIVER) {
            cut->line[next].bed_m = fminf(cut->line[next].bed_m, here->bed_m - LEAST_FALL_M);
        }
    }
}

/* the neighbour that lies lowest for its distance and has at least as much water: a RiverPost, or
 * NO_RIVER where the line ends */
static int32_t downstream(const RiverCut *cut, int32_t post) {
    const Terrain *t = cut->terrain;
    const int32_t col = post % t->posts_x, row = post / t->posts_x;
    float steepest = 0;
    int32_t next = NO_RIVER;
    for (int32_t i = 0; i < 9; i++) {
        const int32_t x = col + i % 3 - 1, y = row + i / 3 - 1, there = x + y * t->posts_x;
        if (there == post || x < 0 || y < 0 || x >= t->posts_x || y >= t->posts_y ||
            t->catchment[there] < t->catchment[post]) {
            continue;
        }
        const float fall = (cut->natural_m[post] - cut->natural_m[there]) / apart_m(t, post, there);
        if (fall > steepest) {
            steepest = fall;
            next = there;
        }
    }
    /* the nearest post of the line is the post itself, if that is one */
    const int32_t index = next == NO_RIVER ? NO_RIVER : cut->nearest[next];
    return index != NO_RIVER && cut->line[index].post == next ? index : NO_RIVER;
}

/* From the natural land: a level bottom and banks that rise gently, but nowhere deeper than the
 * bed itself is cut, and less and less towards the end of the reach: so the sides of a valley keep
 * their shape. */
static void press(RiverCut *cut) {
    const Terrain *t = cut->terrain;
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        if (cut->nearest[post] == NO_RIVER) {
            continue;
        }
        const RiverPost *river = &cut->line[cut->nearest[post]];
        const float up_m = fmaxf(apart_m(t, post, river->post) - river->size.floor_m, 0);
        const float natural_m = cut->natural_m[post];
        const float deepest_m = (river->natural_m - river->bed_m) * (1 - up_m / BANK_REACH_M);
        const float bank_m = fmaxf(river->bed_m + BANK_SLOPE * up_m, natural_m - deepest_m);
        t->height[post] = fminf(natural_m, bank_m);
    }
}

/* Where water would still get over a bank, the bed goes deeper. Returns at how many posts. */
static int32_t seal(RiverCut *cut) {
    const Terrain *t = cut->terrain;
    int32_t low = 0;
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        if (cut->nearest[post] == NO_RIVER || is_river(t, post) ||
            t->height[post] < t->sea_level_m) {
            continue;
        }
        RiverPost *river = &cut->line[cut->nearest[post]];
        const float dry_from_m = river->size.floor_m + river->size.depth_m / BANK_SLOPE + 0.5f;
        const float over_m = river->bed_m + river->size.depth_m - t->height[post];
        if (apart_m(t, post, river->post) > dry_from_m && over_m > -SEALED_M / 2) {
            river->bed_m -= over_m + SEALED_M;
            low++;
        }
    }
    return low;
}

float river_level_m(const Terrain *t, Vec2 at_m) {
    const int32_t around = (int32_t)BANK_REACH_M + 1;
    const int32_t col = (int32_t)(at_m.x + 0.5f), row = (int32_t)(at_m.y + 0.5f);
    float nearest_m = INFINITY, level_m = t->sea_level_m;
    for (int32_t y = row - around; y <= row + around; y++) {
        for (int32_t x = col - around; x <= col + around; x++) {
            const int32_t post = x + y * t->posts_x;
            if (x < 0 || y < 0 || x >= t->posts_x || y >= t->posts_y || !is_river(t, post)) {
                continue;
            }
            const RiverSize size = river_size(terrain_post_root_m(t, post));
            const Vec2 there = { (float)x, (float)y };
            const float to_m = vec2_len(vec2_sub(there, at_m));
            const float here_m = t->height[post] + size.depth_m + river_pool_deeper_m(t, there);
            if (to_m <= size.floor_m + BANK_REACH_M &&
                (to_m < nearest_m || (to_m == nearest_m && here_m < level_m))) {
                nearest_m = to_m;
                level_m = here_m;
            }
        }
    }
    return fmaxf(level_m, t->sea_level_m);
}
