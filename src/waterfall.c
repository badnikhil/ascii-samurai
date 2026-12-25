#include "waterfall.h"

#include <string.h>

#include "fall_site.h"
#include "fnv.h"
#include "land_survey.h"
#include "physics_constants.h"

#define PATH_CUT_M 0.05f    /* so little is no cut */
#define FREE_OF_ROCK_M 2.0f /* so far before the face the stream has to stay */

/* a small stream swells fast: assumed, not looked up */
#define FULLEST 3.0f
#define RAIN_FILLS_MM 25.0f

#define LEVEL_FOR_M 7.0f
#define BED_LEVEL 0.015f /* rise over run */
#define BED_STEEP 0.35f

/* the gorge */
#define SWELLS_M 24.0f /* from the spring on: over so many metres it gets as broad as it is */
#define SPRING_HALF_M 0.12f
#define SPRING_DEEP_M 0.05f
#define GATHERS_M 7.0f    /* over so many metres the stream spreads to the width of the lip */
#define BASIN_LONG_M 6.3f /* the rock stands in a bow round the pool: half its size */
#define BANKS_M 2.5f      /* so far into its banks the level of a stream goes on */
#define THRESHOLD_M 1.3f  /* the land drops so far behind the face that columns hide its slope */
#define POOL_SLOPE 0.30f  /* of its shores: her shoes hold on it everywhere, also under the fall */
#define STREAM_HALF_M 1.5f
#define FLOOR_HALF_M 4.6f /* level ground on both sides of the stream */
#define FLOOR_RISES 0.10f
#define WALL_SLOPE 1.25f
#define BANK_SLOPE 0.45f

typedef struct {
    Terrain *t;
    const Biomes *biomes;
    Waterfall *fall;
    int32_t x0, y0, x1, y1; /* the posts that may change */
} Digging;

static bool find_place(Waterfall *fall, const Terrain *t, const Biomes *biomes);
static bool runs_into_rock(const Waterfall *fall);
static bool cuts_a_path(const Waterfall *fall, const Terrain *t, const Biomes *biomes);
static void lay_line(Waterfall *fall, const Terrain *t, const FallSite *site);
static float bed_rise_m(float up_m);
static float deep_above_m(float up_m, float full);
static void lay_line_above(Waterfall *fall, const Terrain *t, const FallSite *site);
static void add_point(Waterfall *fall, FallLinePoint point);
static float flow_of(float root_m, float steep);
static Digging reach_of(Waterfall *fall, Terrain *t, const Biomes *biomes);
static bool is_dug_to_the_floor(Vec2 local);
static float dug_height(const Waterfall *fall, Vec2 at_m, float natural_m);
static float above_the_lip(const Waterfall *fall, Vec2 at_m, float natural_m);
static float basin_floor(const Waterfall *fall, Vec2 local);
static float gorge_height(const Waterfall *fall, Vec2 at_m);
static const FallLinePoint *nearest_on_line(const Waterfall *fall, Vec2 at_m, float *out_far_m);
static void dig(const Digging *digging);
static void note_water(const Digging *digging, Biomes *biomes);

void waterfall_make(Waterfall *fall, Terrain *t, Biomes *biomes) {
    memset(fall, 0, sizeof *fall);
    if (!t->catchment || !biomes->biome) {
        return;
    }
    if (!find_place(fall, t, biomes)) {
        memset(fall, 0, sizeof *fall);
        return;
    }
    fall->is_there = true;
    const Digging digging = reach_of(fall, t, biomes);
    dig(&digging);
    note_water(&digging, biomes);
    terrain_update_height_bounds(t);
    fall->fullness = 1;
    fall->hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &fall->lip, sizeof fall->lip);
    fall->hash = fnv1a_bytes(fall->hash, &fall->way, sizeof fall->way);
    fall->hash = fnv1a_bytes(fall->hash, &fall->high_m, sizeof fall->high_m);
    fall->hash = fnv1a_bytes(fall->hash, &t->posts_hash, sizeof t->posts_hash);
}

/* The best place whose stream, once it is laid, keeps out of the rock and off the paths. */
static bool find_place(Waterfall *fall, const Terrain *t, const Biomes *biomes) {
    FallRefused refused = { 0 };
    for (int32_t i = 0; i < FALL_TRIES; i++) {
        const FallSite site = fall_site_best(t, biomes, &refused);
        if (site.score <= 0) {
            return false;
        }
        memset(fall, 0, sizeof *fall);
        lay_line(fall, t, &site);
        if (!runs_into_rock(fall) && !cuts_a_path(fall, t, biomes)) {
            return true;
        }
        refused.lip[refused.count++] = fall_site_place(t, site.post);
    }
    return false;
}

static bool runs_into_rock(const Waterfall *fall) {
    for (int32_t i = 0; i < fall->line_count; i++) {
        const Vec2 local = waterfall_local(fall, fall->line[i].at);
        if (fall->line[i].along_m >= FALL_WAY_OVER_M && local.x < FALL_WALLS_M + 1 &&
            waterfall_before_face_m(local) < FREE_OF_ROCK_M) {
            return true;
        }
    }
    return false;
}

static bool cuts_a_path(const Waterfall *fall, const Terrain *t, const Biomes *biomes) {
    const PathSpan last = biomes->paths[PLACE_COUNT - 1];
    for (int32_t i = 0; i < last.first + last.count; i++) {
        const Vec2 at = biomes->path_points[i];
        const float height_m = terrain_height(t, at.x, at.y);
        const Vec2 off = { at.x - fall->lip.x, at.y - fall->lip.y };
        if (vec2_len(off) < 2 * FALL_GORGE_MOST_M &&
            dug_height(fall, at, height_m) < height_m - PATH_CUT_M) {
            return true;
        }
    }
    return false;
}

void waterfall_follow_rain(Waterfall *fall, float rain_mm) {
    fall->fullness = 1 + (FULLEST - 1) * (1 - expf(-rain_mm / RAIN_FILLS_MM));
}

/* the middle of the stream: down the old bed above the lip, straight through the pool, then along
 * the old bed again, but as low as the pool asks for, until the old one is lower */
static void lay_line(Waterfall *fall, const Terrain *t, const FallSite *site) {
    const float lip_m = t->height[site->post] - 0.05f;
    const Vec2 lip = fall_site_place(t, site->post);
    fall->lip = (Vec3){ lip.x, lip.y, lip_m };
    fall->way = site->way;
    fall->high_m = site->high_m;
    fall->level_m = lip_m - site->high_m;
    lay_line_above(fall, t, site);
    for (float down_m = 0; down_m < FALL_WAY_OVER_M; down_m += 1) {
        add_point(fall, (FallLinePoint){ vec2_add(lip, vec2_scale(site->way, down_m)),
                                         down_m > 0 ? fall->level_m -
                                                          FALL_SILL_M * clampf(down_m - 7, 0, 1)
                                                    : lip_m + 0.12f,
                                         down_m > 0 ? STREAM_HALF_M : FALL_LIP_HALF_M, down_m, 1 });
    }
    int32_t post = site->post;
    float steep = 0, along_m = 0;
    for (;;) {
        const int32_t next = fall_site_downstream(t, post);
        along_m += vec2_len(vec2_sub(fall_site_place(t, next), fall_site_place(t, post)));
        steep =
            along_m < FALL_WAY_OVER_M ? (t->height[site->post] - t->height[next]) / along_m : steep;
        post = next;
        const float level_m = fall->level_m - FALL_SILL_M - FALL_STREAM_FALLS * along_m;
        if (along_m >= FALL_WAY_OVER_M) {
            add_point(fall, (FallLinePoint){ fall_site_place(t, post), level_m, STREAM_HALF_M,
                                             along_m, 1 });
        }
        if (along_m > FALL_GORGE_MOST_M || t->height[post] < level_m - FALL_STREAM_DEEP_M) {
            break;
        }
    }
    fall->flow_m3s = flow_of(terrain_post_root_m(t, site->post), steep);
}

static void add_point(Waterfall *fall, FallLinePoint point) {
    if (fall->line_count < FALL_LINE_MAX) {
        fall->line[fall->line_count++] = point;
    }
}

/* It comes level over the columns, whose tops are as high as the lip, and is steep behind them. */
static float bed_rise_m(float up_m) {
    return BED_LEVEL * fminf(up_m, LEVEL_FOR_M) + BED_STEEP * fmaxf(up_m - LEVEL_FOR_M, 0);
}

/* how deep the stream is so far above the lip */
static float deep_above_m(float up_m, float full) {
    const float spread = clampf(1 - up_m / GATHERS_M, 0, 1);
    return lerpf(SPRING_DEEP_M, lerpf(0.20f, 0.12f, spread), full);
}

/* the old stream, which gathers to the width of the lip */
static void lay_line_above(Waterfall *fall, const Terrain *t, const FallSite *site) {
    const Vec2 lip = fall_site_place(t, site->post);
    const float lip_m = fall->lip.z;
    int32_t above[FALL_LINE_MAX / 4], count = 0;
    float along_m = 0;
    for (int32_t post = site->post; along_m < FALL_ABOVE_M && count < FALL_LINE_MAX / 4;) {
        const int32_t from = fall_site_upstream(t, post);
        if (from == post) {
            break;
        }
        along_m += vec2_len(vec2_sub(fall_site_place(t, from), fall_site_place(t, post)));
        above[count++] = post = from;
    }
    const float top_m =
        count > 0 ? vec2_len(vec2_sub(fall_site_place(t, above[count - 1]), lip)) : 0;
    for (int32_t i = count - 1; i >= 0; i--) {
        const Vec2 at = fall_site_place(t, above[i]);
        const float up_m = vec2_len(vec2_sub(at, lip));
        const float spread = clampf(1 - up_m / GATHERS_M, 0, 1);
        /* up there it wells out of the ground; it has cut in all the deeper the more it is */
        const float full = clampf((top_m - up_m) / SWELLS_M, 0, 1);
        const float ground_m = t->height[above[i]] - SPRING_DEEP_M;
        const float bed_m = lerpf(ground_m, fminf(ground_m, lip_m + bed_rise_m(up_m)), full);
        add_point(fall, (FallLinePoint){ at, bed_m + deep_above_m(up_m, full),
                                         lerpf(lerpf(SPRING_HALF_M, 1.1f, full), FALL_LIP_HALF_M,
                                               spread * spread),
                                         -up_m, full });
    }
}

/* Manning's formula for the bed of a small river of water_beds.c, on the slope the stream has
 * there; no faster than the wave of its own depth, for a bed of boulders is a row of small steps */
static float flow_of(float root_m, float steep) {
    const float n = 0.05f, depth_m = 0.2f, area_m2 = depth_m * (1.0f + depth_m / 0.3f);
    const float mps = cbrtf(depth_m * depth_m) * sqrtf(fmaxf(steep, 0)) / n;
    const float share = root_m / RIVER_ROOT_M;
    return area_m2 * fminf(mps, sqrtf(GRAVITY_MPS2 * depth_m)) * share * share * 1.6f;
}

static Digging reach_of(Waterfall *fall, Terrain *t, const Biomes *biomes) {
    Vec2 low = { 1e6f, 1e6f }, high = { 0, 0 };
    for (int32_t i = 0; i < fall->line_count; i++) {
        low = (Vec2){ fminf(low.x, fall->line[i].at.x), fminf(low.y, fall->line[i].at.y) };
        high = (Vec2){ fmaxf(high.x, fall->line[i].at.x), fmaxf(high.y, fall->line[i].at.y) };
    }
    const float beside_m = 20;
    return (Digging){ .t = t,
                      .biomes = biomes,
                      .fall = fall,
                      .x0 = (int32_t)fmaxf(low.x - beside_m, 0),
                      .y0 = (int32_t)fmaxf(low.y - beside_m, 0),
                      .x1 = (int32_t)fminf(high.x + beside_m, t->last_x_m),
                      .y1 = (int32_t)fminf(high.y + beside_m, t->last_y_m) };
}

float waterfall_before_face_m(Vec2 local) {
    const float back = fmaxf(BASIN_LONG_M - local.x, 0) / BASIN_LONG_M;
    const float side = fabsf(local.y) / FALL_BASIN_WIDE_M;
    return (1 - cbrtf(back * back * back + side * side * side)) * BASIN_LONG_M;
}

float waterfall_in_pool(Vec2 local) {
    const Vec2 at = { (local.x - FALL_POOL_AT_M) / FALL_POOL_LONG_M, local.y / FALL_POOL_WIDE_M };
    return 1 - vec2_len(at);
}

Vec2 waterfall_shore(const Waterfall *fall) {
    return waterfall_world(fall, (Vec2){ FALL_POOL_AT_M + FALL_POOL_LONG_M + 0.6f, -3.0f });
}

float waterfall_draws_the_eye(const Waterfall *fall, Vec2 at_m) {
    if (!fall->is_there) {
        return 0;
    }
    const Vec2 local = waterfall_local(fall, at_m);
    const float down = clampf((17 - local.x) / 6, 0, 1), before = clampf(local.x / 1.5f + 2, 0, 1);
    const float share = down * before * clampf((FALL_BASIN_WIDE_M + 3 - fabsf(local.y)) / 3, 0, 1);
    return share * share * (3 - 2 * share);
}

static void dig(const Digging *digging) {
    Terrain *t = digging->t;
    for (int32_t y = digging->y0; y <= digging->y1; y++) {
        for (int32_t x = digging->x0; x <= digging->x1; x++) {
            float *post = &t->height[x + y * t->posts_x];
            *post = fminf(*post, dug_height(digging->fall, (Vec2){ (float)x, (float)y }, *post));
        }
    }
}

/* before the face, or in the hollow behind the water */
static bool is_dug_to_the_floor(Vec2 local) {
    const bool is_cave = fabsf(local.y) < FALL_CAVE_HALF_M && local.x < 3;
    return waterfall_before_face_m(local) + (is_cave ? FALL_CAVE_M : 0) > -THRESHOLD_M;
}

static float dug_height(const Waterfall *fall, Vec2 at_m, float natural_m) {
    const Vec2 local = waterfall_local(fall, at_m);
    if (!is_dug_to_the_floor(local)) {
        return local.x < 0.5f * BASIN_LONG_M ? above_the_lip(fall, at_m, natural_m)
               : local.x < FALL_WALLS_M      ? natural_m
                                             : fminf(natural_m, gorge_height(fall, at_m));
    }
    const float floor_m = local.x < BASIN_LONG_M ? 1e6f : gorge_height(fall, at_m);
    return fminf(floor_m,
                 local.x < BASIN_LONG_M + FALL_POOL_LONG_M ? basin_floor(fall, local) : 1e6f);
}

/* the bed that brings the water to the lip */
static float above_the_lip(const Waterfall *fall, Vec2 at_m, float natural_m) {
    float far_m;
    const FallLinePoint *near = nearest_on_line(fall, at_m, &far_m);
    if (near->along_m > 0.5f) {
        return natural_m;
    }
    const float bed_m = near->level_m - deep_above_m(-near->along_m, near->full);
    return fminf(natural_m, bed_m + BANK_SLOPE * fmaxf(far_m - near->half_m, 0));
}

/* the pool, and the shore round it up to the foot of the rock */
static float basin_floor(const Waterfall *fall, Vec2 local) {
    const float in = waterfall_in_pool(local);
    if (in < 0) {
        const float off_m = -in * FALL_POOL_LONG_M;
        return fall->level_m + fminf(0.05f + 0.16f * off_m, 0.55f);
    }
    return fall->level_m + 0.05f -
           fminf(POOL_SLOPE * in * FALL_POOL_LONG_M, FALL_POOL_DEEP_M + 0.05f);
}

static float gorge_height(const Waterfall *fall, Vec2 at_m) {
    float far_m;
    const FallLinePoint *near = nearest_on_line(fall, at_m, &far_m);
    const float bed_m = near->level_m - FALL_STREAM_DEEP_M;
    const float bank_m = fmaxf(far_m - STREAM_HALF_M * 0.6f, 0);
    const float beach_m =
        fminf(BANK_SLOPE * bank_m, FALL_STREAM_DEEP_M + 0.06f + FLOOR_RISES * bank_m);
    /* next to the basin as broad as that is, then narrower */
    const float half_m =
        lerpf(FALL_BASIN_WIDE_M, FLOOR_HALF_M, clampf((near->along_m - FALL_WALLS_M) / 16, 0, 1));
    return bed_m + beach_m + WALL_SLOPE * fmaxf(far_m - half_m, 0);
}

static const FallLinePoint *nearest_on_line(const Waterfall *fall, Vec2 at_m, float *out_far_m) {
    const FallLinePoint *near = &fall->line[0];
    *out_far_m = INFINITY;
    for (int32_t i = 0; i < fall->line_count; i++) {
        const float far_m = vec2_len(vec2_sub(at_m, fall->line[i].at));
        if (far_m < *out_far_m) {
            *out_far_m = far_m;
            near = &fall->line[i];
        }
    }
    return near;
}

bool waterfall_level_at(const Waterfall *fall, Vec2 at_m, float *out_level_m) {
    if (!fall->is_there) {
        return false;
    }
    const Vec2 local = waterfall_local(fall, at_m);
    if (is_dug_to_the_floor(local) && local.x < FALL_POOL_AT_M + FALL_POOL_LONG_M) {
        *out_level_m = fall->level_m;
        return waterfall_in_pool(local) > -0.8f;
    }
    float far_m;
    const FallLinePoint *near = nearest_on_line(fall, at_m, &far_m);
    *out_level_m = near->level_m;
    /* the stream above ends at the face; the one below begins there and goes where it likes */
    const bool is_its_side = near->along_m <= 0 ? !is_dug_to_the_floor(local) : local.x > 0;
    return far_m < near->half_m + BANKS_M * near->full + 0.5f && is_its_side;
}

Vec2 waterfall_way_at(const Waterfall *fall, Vec2 at_m) {
    float far_m;
    const int32_t near = (int32_t)(nearest_on_line(fall, at_m, &far_m) - fall->line);
    const int32_t from = near > 1 ? near - 2 : 0;
    const int32_t to = near + 2 < fall->line_count ? near + 2 : fall->line_count - 1;
    return vec2_norm(vec2_sub(fall->line[to].at, fall->line[from].at));
}

/* nothing grows in the water, and it sounds and splashes like that of a river */
static void note_water(const Digging *digging, Biomes *biomes) {
    const Terrain *t = digging->t;
    for (int32_t y = digging->y0; y <= digging->y1; y++) {
        for (int32_t x = digging->x0; x <= digging->x1; x++) {
            const Vec2 at_m = { (float)x, (float)y };
            float level_m;
            if (waterfall_level_at(digging->fall, at_m, &level_m) &&
                level_m > t->height[x + y * t->posts_x] - 0.05f) {
                biomes->biome[x + y * t->posts_x] = BIOME_RIVER;
            }
        }
    }
}
