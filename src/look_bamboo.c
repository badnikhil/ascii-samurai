#include "look_bamboo.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GROUP_MAX 2500      /* culms; from 40 m, in the thickest grove, some 900 are in sight */
#define REACH_M 60.0f       /* no picture shows ground farther from her */
#define CROWN_M 1.9f        /* so far from the line foot to top leaves and what lies there reach */
#define LONGEST_SHADOW 5.0f /* times the height; longer ones are too faint to miss */

typedef struct { /* what a culm is, told by three points: foot, top, end of its shadow */
    Vec3 points[3];
} Reach;

typedef bool (*BambooAsk)(const BambooSight *sight, const Reach *reach);

static bool is_in_sight(const BambooSight *sight, const Reach *reach);
static bool shades_near(const BambooSight *sight, const Reach *reach);
static bool shades_sight(const BambooSight *sight, const Reach *reach);
static bool are_seen(const BambooSight *sight, const Vec3 *points, int32_t count);
static Reach reach_of(const BambooCulm *culm, Vec3 to_light);
static LookCulm culm_of(const Bamboo *bamboo, int32_t i, const BambooSight *sight);

bool look_bamboo_init(LookBamboo *look) {
    memset(look, 0, sizeof *look);
    look->culms = malloc(BAMBOO_GROUPS * GROUP_MAX * sizeof *look->culms);
    return look->culms != NULL;
}

void look_bamboo_shutdown(LookBamboo *look) {
    free(look->culms);
    memset(look, 0, sizeof *look);
}

void look_bamboo_collect(LookBamboo *look, const Bamboo *bamboo, const BambooSight *sight) {
    static const BambooAsk IS_IN[BAMBOO_GROUPS] = { is_in_sight, shades_near, shades_sight };
    const float tile_m = BAMBOO_TILE_M;
    const int32_t x0 = floor_to_i32((sight->her.x - REACH_M) / tile_m);
    const int32_t x1 = floor_to_i32((sight->her.x + REACH_M) / tile_m);
    const int32_t y0 = floor_to_i32((sight->her.y - REACH_M) / tile_m);
    const int32_t y1 = floor_to_i32((sight->her.y + REACH_M) / tile_m);
    look->fallen = bamboo->fallen;
    look->fallen_cols = bamboo->tiles_x * BAMBOO_TILE_M;
    look->fallen_rows = bamboo->tiles_y * BAMBOO_TILE_M;
    look->planted_hash = bamboo->planted_hash;
    for (int32_t group = 0; group < BAMBOO_GROUPS; group++) {
        look->group[group] = (LookCulms){ group * GROUP_MAX, 0 };
    }
    /* the camera looks north-east: from the south on, so that the near ones are drawn first */
    for (int32_t row = y0; row <= y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        for (int32_t i = run.from; i < run.to; i++) {
            const Reach reach = reach_of(&bamboo->culms[i], sight->to_light);
            for (int32_t group = 0; group < BAMBOO_GROUPS; group++) {
                LookCulms *into = &look->group[group];
                if (into->count < GROUP_MAX && IS_IN[group](sight, &reach)) {
                    look->culms[into->first + into->count++] = culm_of(bamboo, i, sight);
                }
            }
        }
    }
}

static Reach reach_of(const BambooCulm *culm, Vec3 to_light) {
    const Vec3 foot = { culm->x_m, culm->y_m, culm->ground_m };
    const float level = fmaxf(vec2_len((Vec2){ to_light.x, to_light.y }), 1e-3f);
    const float long_ = fminf(level / fmaxf(to_light.z, 1e-3f), LONGEST_SHADOW) * culm->height_m;
    const Vec3 shadow = { foot.x - to_light.x / level * long_, foot.y - to_light.y / level * long_,
                          foot.z };
    return (Reach){ { foot, { foot.x, foot.y, foot.z + culm->height_m }, shadow } };
}

static bool is_in_sight(const BambooSight *sight, const Reach *reach) {
    return are_seen(sight, reach->points, 2);
}

/* the light passes through all that lies between the three points */
static bool shades_sight(const BambooSight *sight, const Reach *reach) {
    return are_seen(sight, reach->points, 3);
}

/* false when all of them are beyond the same side of the picture */
static bool are_seen(const BambooSight *sight, const Vec3 *points, int32_t count) {
    const OrbitView *camera = &sight->camera;
    uint32_t beyond = 0xffu;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 way = vec3_sub(points[i], camera->eye);
        const float ahead = vec3_dot(way, camera->fwd);
        const float aside = vec3_dot(way, camera->right), up = vec3_dot(way, camera->up);
        const float half_wide = sight->across * ahead + CROWN_M * (1 + sight->across);
        const float half_high = sight->over * ahead + CROWN_M * (1 + sight->over);
        beyond &= (uint32_t)(aside > half_wide) | (uint32_t)(aside < -half_wide) << 1 |
                  (uint32_t)(up > half_high) << 2 | (uint32_t)(up < -half_high) << 3 |
                  (uint32_t)(ahead < -CROWN_M) << 4;
    }
    return beyond == 0;
}

/* The map is a square across the light: what lies beside it there throws nothing into it. */
static bool shades_near(const BambooSight *sight, const Reach *reach) {
    const Vec3 to = sight->to_light;
    const Vec3 hint = fabsf(to.z) > 0.95f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 right = vec3_norm(vec3_cross(vec3_scale(to, -1), hint));
    const Vec3 up = vec3_cross(right, vec3_scale(to, -1));
    const float half_m = sight->shadow_near_m + CROWN_M;
    uint32_t beyond = 0xffu;
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 way = vec3_sub(reach->points[i], sight->her);
        const float x = vec3_dot(way, right), y = vec3_dot(way, up);
        beyond &= (uint32_t)(x > half_m) | (uint32_t)(x < -half_m) << 1 |
                  (uint32_t)(y > half_m) << 2 | (uint32_t)(y < -half_m) << 3;
    }
    return beyond == 0;
}

static LookCulm culm_of(const Bamboo *bamboo, int32_t i, const BambooSight *sight) {
    const BambooCulm *culm = &bamboo->culms[i];
    const Vec2 rate = { bamboo->rate_x[i], bamboo->rate_y[i] };
    const Vec2 lean = { bamboo->lean_x[i] - sight->back_s * rate.x,
                        bamboo->lean_y[i] - sight->back_s * rate.y };
    return (LookCulm){ vec3_sub((Vec3){ culm->x_m, culm->y_m, culm->ground_m }, sight->origin),
                       culm->height_m,
                       lean,
                       rate,
                       culm->radius_m,
                       culm->leaf_from,
                       culm->seed,
                       culm->leaf_from < 1 };
}
