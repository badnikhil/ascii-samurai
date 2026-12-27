#include "terrain_side.h"

#include <float.h>
#include <math.h>

#include "hash.h"
#include "noise.h"

#define HIDDEN_VALLEY_M 1.5f /* land that comes back into sight after this has a ridge before */
#define PROFILE_EVERY_M 4    /* a line along the land where y is a multiple of this .. */
#define PROFILE_M 2.5f       /* .. broken into pieces of about this length */
#define PROFILE_CPM 16.0f    /* longer when the zoom is wider than this */
#define PROFILE_ABOVE 0.47f  /* noise */
#define TUFTS_TO_M 10.0f     /* farther behind the cut nothing single can be seen on the land */
#define TUFT_SHARE 0.12f
#define DOT_SHARE 0.05f
#define FRAY_SLOPE 0.15f
/* the light on the land behind: from the west, and on what is steep and so faces the viewer */
#define WEST_TONES 5.0f
#define STEEP_TONES 5.0f
#define LEVEL_TONE 2.0f
#define TONE_STEPS 256 /* in fixed point */
#define SALT_BEHIND 0x62656869u
#define SALT_PROFILE 0x70726f66u

typedef struct { /* columns that lie between the same two posts, `west` and the one east of it */
    int32_t first, end, west;
    float lowest_m; /* the lowest of the highest things so far in them */
} PostGap;

typedef struct { /* one row of posts behind the cut, for some columns */
    float y;
    const float *part;   /* see find_gaps */
    const float *pieces; /* noise: above PROFILE_ABOVE a line runs along the land */
    uint32_t key; /* for its random numbers; these are the shares of them, see random_below: */
    uint32_t paler_below;             /* of cells that are drawn as if a metre farther off */
    uint32_t dots_below, tufts_below; /* of single things on turf */
    const FlaggedCell (*looks)[BEHIND_MARKS], (*paler)[BEHIND_MARKS]; /* [paper][mark] */
} PostRow;

typedef struct { /* a point of the land behind the cut and how it climbs there, per metre */
    Vec3 at;
    float to_east, to_north;
    uint32_t key;     /* for this place's own random numbers */
    bool has_profile; /* one of the lines along the land runs here */
} LandBehind;

static int32_t find_gaps(const SidePass *pass, const SideColumns *c, PostGap *out_gaps,
                         float *out_part);
static void draw_gap(const SidePass *pass, SideColumns *c, PostGap *gap, const PostRow *row);
static PostRow post_row_at(const SidePass *pass, float y, const float *part, const float *pieces);
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, const PostRow *row,
                    LandBehind land);
static void fill_behind(const SidePass *pass, const SideColumns *c, int32_t i, const PostRow *row,
                        LandBehind land, int32_t top);
static uint32_t random_below(float share);
static void lay_profile(const SidePass *pass, const SideColumns *c, float y, float *out_noise);
static void draw_crest(const SidePass *pass, const SideColumns *c, int32_t i);

/* The land that rises above the cut further back, near to far, so a hill hides who stands behind
 * it. Between two rows of posts the height is linear in y, so its highest points are at the
 * posts: one sample per metre misses no ridge. A cell takes the depth of the first land to reach
 * it.
 * PERF: about 30 rows of posts a frame and most samples are not higher, so that is one float
 * compare before any projection. */
void terrain_draw_behind(const SidePass *pass, SideColumns *c) {
    const float near_y = ceilf(pass->frame->focus.y), far_y = pass->frame->slab_far_y_m;
    const float sea_level_m = pass->terrain->sea_level_m;
    for (int32_t i = 0; i < c->count; i++) { /* land under water behind the cut is not seen */
        if (c->surface_m[i] < sea_level_m) {
            c->highest_m[i] = sea_level_m;
            c->top_row[i] = floor_to_i32(side_row_of(pass->frame, sea_level_m));
        }
    }
    PostGap gaps[GROUND_LOOK_COLS];
    float part[GROUND_LOOK_COLS];
    const int32_t gap_count = find_gaps(pass, c, gaps, part);
    for (float y = near_y; y <= far_y; y++) {
        float pieces[GROUND_LOOK_COLS] = { 0 };
        if ((int32_t)y % PROFILE_EVERY_M == 0) {
            lay_profile(pass, c, y, pieces);
        }
        const PostRow row = post_row_at(pass, y, part, pieces);
        for (int32_t i = 0; i < gap_count; i++) {
            draw_gap(pass, c, &gaps[i], &row);
        }
    }
    for (int32_t i = 0; i < c->count; i++) {
        draw_crest(pass, c, i);
    }
}

/* returns how many; out_part: 0..1, where each column lies on the way to the post east of it */
static int32_t find_gaps(const SidePass *pass, const SideColumns *c, PostGap *out_gaps,
                         float *out_part) {
    int32_t gaps = 0;
    for (int32_t i = 0; i < c->count; i++) {
        const float x = terrain_clamp(c->x[i], pass->terrain->last_x_m);
        const int32_t west = (int32_t)x;
        out_part[i] = x - (float)west;
        if (gaps == 0 || out_gaps[gaps - 1].west != west) {
            out_gaps[gaps++] = (PostGap){ i, i, west, c->highest_m[i] };
        }
        PostGap *gap = &out_gaps[gaps - 1];
        gap->end = i + 1;
        gap->lowest_m = fminf(gap->lowest_m, c->highest_m[i]);
    }
    return gaps;
}

/* PERF: between two posts no land is higher than the higher one, so most gaps are done with one
 * compare; with the early way out of rise_to 0.30 -> 0.27 ms for the side view of a meadow. */
static void draw_gap(const SidePass *pass, SideColumns *c, PostGap *gap, const PostRow *row) {
    const Terrain *t = pass->terrain;
    const int32_t post = (int32_t)clampf(row->y, 0, (float)(t->posts_y - 1));
    const float *posts = t->height + (ptrdiff_t)post * t->posts_x + gap->west;
    if (posts[0] <= gap->lowest_m && posts[1] <= gap->lowest_m) {
        return;
    }
    const float *south = post > 0 ? posts - t->posts_x : posts;
    const float rise = posts[1] - posts[0], south_rise = south[1] - south[0];
    /* blended from the slopes at the two posts, or the light would jump at every post */
    const float slope_west = gap->west > 0 ? (posts[1] - posts[-1]) / 2 : rise;
    const float slope_east = gap->west + 2 < t->posts_x ? (posts[2] - posts[0]) / 2 : rise;
    const uint32_t first_col = (uint32_t)(pass->frame->origin_col + c->col);
    gap->lowest_m = FLT_MAX;
    for (int32_t i = gap->first; i < gap->end; i++) {
        const float part = row->part[i], land_m = posts[0] + rise * part;
        if (land_m > c->highest_m[i]) {
            rise_to(pass, c, i, row,
                    (LandBehind){ .at = { c->x[i], row->y, land_m },
                                  .to_east = lerpf(slope_west, slope_east, part),
                                  .to_north = land_m - (south[0] + south_rise * part),
                                  .key = hash_u32(row->key + first_col + (uint32_t)i),
                                  .has_profile = row->pieces[i] > PROFILE_ABOVE });
        }
        gap->lowest_m = c->highest_m[i] < gap->lowest_m ? c->highest_m[i] : gap->lowest_m;
    }
}

static PostRow post_row_at(const SidePass *pass, float y, const float *part, const float *pieces) {
    const float behind_m = y - pass->frame->focus.y;
    /* none far off, or a hill looks like a sky of stars */
    const float near = 1 - behind_m / TUFTS_TO_M;
    const int32_t far_m = (int32_t)behind_m < BEHIND_MAX_M ? (int32_t)behind_m : BEHIND_MAX_M - 1;
    return (PostRow){ .y = y,
                      .part = part,
                      .pieces = pieces,
                      .key = hash_u32((uint32_t)y + SALT_BEHIND * HASH_SALT_MUL),
                      .paler_below = random_below(behind_m - (float)far_m),
                      .dots_below = random_below(DOT_SHARE * near),
                      .tufts_below = random_below((DOT_SHARE + TUFT_SHARE) * near),
                      .looks = pass->behind->cells[far_m],
                      .paler = pass->behind->cells[far_m + 1] };
}

/* Fills column i with land up to the point `land`. Often that is less than a row higher than the
 * land before it, and then there is nothing to fill. */
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, const PostRow *row,
                    LandBehind land) {
    const int32_t edge = side_edge_of(pass->frame, land.at.z), top = side_full_row_under(edge);
    if (land.at.y - c->last_y[i] > HIDDEN_VALLEY_M) {
        draw_crest(pass, c, i);
    }
    if (top < c->top_row[i]) {
        const float slope = sqrtf(land.to_east * land.to_east + land.to_north * land.to_north);
        const float frayed = slope + (unit_from_u32(land.key) - 0.5f) * FRAY_SLOPE;
        const Vec2 at_m = { land.at.x, land.at.y };
        /* PERF: rock whatever the map says, so it is not asked */
        const int32_t soil = frayed > GROUND_ROCK_SLOPE
                                 ? GROUND_EARTH
                                 : BIOME_GROUND[biomes_spot(pass->biomes, at_m, land.key)];
        const GroundPlace place = { land.at.z - pass->terrain->sea_level_m, frayed, 0, soil };
        c->paper[i] = side_far_paper(ground_material_at(place));
        fill_behind(pass, c, i, row, land, top);
        c->top_row[i] = top;
    }
    c->highest_m[i] = land.at.z;
    c->edge[i] = edge;
    c->last_y[i] = land.at.y;
    if (land.has_profile) {
        const Cell line = row->looks[c->paper[i]][BEHIND_PROFILE].cell;
        const int32_t col = FINE_SCALE * (c->col + i);
        side_put_line(pass, (CellPos){ col, edge - 1 }, land.at.y, line);
        side_put_line(pass, (CellPos){ col + 1, edge - 1 }, land.at.y, line);
    }
}

/* The rows from `top` to those that are full already. Each cell takes its next colour at a moment
 * of its own, or all the land would turn a shade paler in the same frame, once for every metre she
 * walks.
 * PERF: the random bits are compared as numbers, no float is made per cell. */
static void fill_behind(const SidePass *pass, const SideColumns *c, int32_t i, const PostRow *row,
                        LandBehind land, int32_t top) {
    Grid *g = pass->grid;
    const float tone = LEVEL_TONE + WEST_TONES * land.to_east + STEEP_TONES * land.to_north;
    const int32_t tone_steps = (int32_t)(clampf(tone, 0, BEHIND_TONES - 1) * TONE_STEPS);
    const bool is_turf = c->paper[i] == GROUND_TURF;
    const uint32_t tufts_below = is_turf ? row->tufts_below : 0;
    const uint32_t dots_below = is_turf ? row->dots_below : 0;
    const FlaggedCell *looks = row->looks[c->paper[i]], *paler = row->paler[c->paper[i]];
    const uint32_t key = land.key + (uint32_t)pass->frame->origin_row;
    const int32_t last = c->top_row[i] < g->rows ? c->top_row[i] : g->rows;
    for (int32_t at_row = top < 0 ? 0 : top; at_row < last; at_row++) {
        const uint32_t bits = hash_u32(key + (uint32_t)at_row), other_bits = ~bits;
        int32_t mark = (tone_steps + (int32_t)(bits & (TONE_STEPS - 1))) / TONE_STEPS;
        mark = other_bits < tufts_below ? BEHIND_TUFT : mark;
        mark = other_bits < dots_below ? BEHIND_DOT : mark;
        const FlaggedCell cell = (bits < row->paler_below ? paler : looks)[mark];
        const int32_t at = c->col + i + at_row * g->cols;
        g->cells[at] = cell.cell;
        g->flags[at] = cell.flags;
        g->depth_m[at] = land.at.y;
    }
}

/* all random numbers below it are that share of them */
static uint32_t random_below(float share) {
    return (uint32_t)(clampf(share, 0, UNIT_MAX) * (float)(1 << UNIT_BITS)) << (32 - UNIT_BITS);
}

/* The lines run along the land from west to east every few metres, as the furrows of a field would,
 * so they rise and fall with it and lie closer where it is farther off or flatter. The noise says
 * where there is a piece of one. */
static void lay_profile(const SidePass *pass, const SideColumns *c, float y, float *out_noise) {
    const float cells = PROFILE_M * fmaxf(pass->frame->cpm, PROFILE_CPM); /* long */
    noise2_row(out_noise, c->count,
               (NoiseRow){ c->x[0] * pass->frame->cpm / cells, y, 1 / cells, SALT_PROFILE });
}

/* the line along the upper edge of the land that column i shows last */
static void draw_crest(const SidePass *pass, const SideColumns *c, int32_t i) {
    if (c->edge[i] == NO_EDGE) {
        return;
    }
    const float behind_m = c->last_y[i] - pass->frame->focus.y;
    const Cell line = side_look_behind(pass, behind_m, c->paper[i], BEHIND_CREST).cell;
    for (int32_t k = 0; k < FINE_SCALE; k++) {
        const int32_t col = FINE_SCALE * (c->col + i) + k;
        side_put_line(pass, (CellPos){ col, c->edge[i] - 1 }, c->last_y[i], line);
        side_fill_half_row(pass, (CellPos){ col, c->edge[i] }, c->top_row[i], c->last_y[i]);
    }
}
