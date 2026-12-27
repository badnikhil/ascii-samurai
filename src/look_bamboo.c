#include "look_bamboo.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "clock.h"

#define GROUP_MAX 2500 /* culms; from 40 m, in the thickest grove, some 900 are in sight */
#define REACH_M 60.0f  /* no picture shows ground farther from her */
/* Leaves and litter reach so far from an upright culm. The top of one that leans is some metres
 * farther out: from 11 to 40 m away none was found missing for it. */
#define CROWN_M 1.9f
#define STUMPS_MAX 1000
#define PIECES_FAR_M 45.0f  /* what lies farther from her is in no picture */
#define LONGEST_SHADOW 5.0f /* times the height; longer ones are too faint to miss */

typedef struct { /* what a culm is, told by three points: foot, top, end of its shadow */
    Vec3 points[3];
} Reach;

typedef struct { /* what is the same for every culm of a picture */
    const BambooSight *sight;
    Vec2 shadow;            /* of a metre of culm, on level ground */
    Vec3 map_right, map_up; /* the sides of the sharp shadow map */
} Picture;

static Picture picture_of(const BambooSight *sight);
static bool are_seen(const BambooSight *sight, const Vec3 *points, int32_t count);
static bool shades_near(const Picture *picture, const Reach *reach);
static Reach reach_of(const BambooCulm *culm, Vec2 shadow);
static void put(LookBamboo *look, BambooGroup group, const LookCulm *culm);
static LookCulm culm_of(const Bamboo *bamboo, int32_t i, const BambooSight *sight);
static void put_stump(LookBamboo *look, const Bamboo *bamboo, int32_t i, const BambooSight *sight);
static void put_parts(LookBamboo *look, const Bamboo *bamboo, const BambooSight *sight);
static LookCutCulm piece_of(const BambooCulm *culm, Vec2 lean, const BambooSight *sight);
static void lay_face(LookCutCulm *piece, int32_t end, Vec3 face);

bool look_bamboo_init(LookBamboo *look) {
    memset(look, 0, sizeof *look);
    look->culms = malloc(BAMBOO_GROUPS * GROUP_MAX * sizeof *look->culms);
    look->pieces = malloc((STUMPS_MAX + BAMBOO_PARTS) * sizeof *look->pieces);
    return look->culms && look->pieces;
}

void look_bamboo_shutdown(LookBamboo *look) {
    free(look->culms);
    free(look->pieces);
    memset(look, 0, sizeof *look);
}

void look_bamboo_collect(LookBamboo *look, const Bamboo *bamboo, const BambooSight *sight) {
    const Picture picture = picture_of(sight);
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
    look->stump_count = 0;
    /* the camera looks north-east: from the south on, so that the near ones are drawn first */
    for (int32_t row = y0; row <= y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        for (int32_t i = run.from; i < run.to; i++) {
            if (bamboo_is_shoot(&bamboo->culms[i]) && !bamboo->shoots_stand) {
                continue;
            }
            if (bamboo->culms[i].cut_m > 0) {
                put_stump(look, bamboo, i, sight);
                continue;
            }
            const Reach reach = reach_of(&bamboo->culms[i], picture.shadow);
            /* the light passes through all that lies between foot, top and the end of the shadow */
            const bool shades_far = are_seen(sight, reach.points, 3);
            const bool is_near = shades_near(&picture, &reach);
            if (!shades_far && !is_near) {
                continue;
            }
            const LookCulm culm = culm_of(bamboo, i, sight);
            if (is_near) {
                put(look, BAMBOO_SHADES_NEAR, &culm);
            }
            if (shades_far) {
                put(look, BAMBOO_SHADES_FAR, &culm);
            }
            if (shades_far && are_seen(sight, reach.points, 2)) {
                put(look, BAMBOO_IN_SIGHT, &culm);
            }
        }
    }
    put_parts(look, bamboo, sight);
}

static void put_stump(LookBamboo *look, const Bamboo *bamboo, int32_t i, const BambooSight *sight) {
    const BambooCulm *culm = &bamboo->culms[i];
    const Vec2 off = { culm->x_m - sight->her.x, culm->y_m - sight->her.y };
    if (vec2_len(off) > PIECES_FAR_M || look->stump_count == STUMPS_MAX) {
        return;
    }
    const Vec2 lean = { bamboo->lean_x[i], bamboo->lean_y[i] };
    LookCutCulm *piece = &look->pieces[look->stump_count++];
    *piece = piece_of(culm, lean, sight);
    piece->to = culm->cut_m / culm->height_m;
    lay_face(piece, 1, culm->cut_face);
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        const float s = piece->to * (float)n / (BAMBOO_PART_NODES - 1);
        const Vec3 at = vec3_add(piece->foot, bamboo_axis(culm, lean, s));
        piece->node[n] = (Vec4){ at.x, at.y, at.z, piece->node[n].w };
    }
}

static void put_parts(LookBamboo *look, const Bamboo *bamboo, const BambooSight *sight) {
    const float back = sight->back_s / SIM_DT_S;
    look->piece_count = look->stump_count;
    for (int32_t i = 0; i < bamboo_parts_count(bamboo); i++) {
        const BambooPart *part = &bamboo->parts[i];
        const Vec3 low = bamboo_part_at(part, 0);
        const Vec2 off = { low.x - sight->her.x, low.y - sight->her.y };
        if (vec2_len(off) > PIECES_FAR_M) {
            continue;
        }
        LookCutCulm *piece = &look->pieces[look->piece_count++];
        *piece = piece_of(&part->culm, part->lean, sight);
        piece->from = part->from;
        piece->to = part->to;
        piece->low_mps = part->vel[0];
        piece->high_mps = part->vel[BAMBOO_PART_NODES - 1];
        lay_face(piece, 0, part->culm.cut_face);
        lay_face(piece, 1, part->top_face);
        for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
            const Vec3 at = vec3_add(vec3_lerp(part->at[n], part->was[n], back), piece->foot);
            piece->node[n] = (Vec4){ at.x, at.y, at.z, piece->node[n].w };
        }
    }
}

static LookCutCulm piece_of(const BambooCulm *culm, Vec2 lean, const BambooSight *sight) {
    return (LookCutCulm){ .foot = vec3_sub((Vec3){ culm->x_m, culm->y_m, culm->ground_m },
                                           sight->origin),
                          .height_m = culm->height_m,
                          .lean = lean,
                          .to = 1,
                          .radius_m = culm->radius_m,
                          .leaf_from = culm->leaf_from,
                          .seed = culm->seed,
                          .has_leaves = !bamboo_is_shoot(culm) };
}

/* end: 0 the lower, 1 the upper */
static void lay_face(LookCutCulm *piece, int32_t end, Vec3 face) {
    piece->node[3 * end].w = face.x;
    piece->node[3 * end + 1].w = face.y;
    piece->node[3 * end + 2].w = face.z;
}

static void put(LookBamboo *look, BambooGroup group, const LookCulm *culm) {
    LookCulms *into = &look->group[group];
    if (into->count < GROUP_MAX) {
        look->culms[into->first + into->count++] = *culm;
    }
}

static Picture picture_of(const BambooSight *sight) {
    const Vec3 to = sight->to_light;
    const float level = fmaxf(vec2_len((Vec2){ to.x, to.y }), 1e-3f);
    const float long_ = fminf(level / fmaxf(to.z, 1e-3f), LONGEST_SHADOW);
    const Vec3 hint = fabsf(to.z) > 0.95f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 right = vec3_norm(vec3_cross(vec3_scale(to, -1), hint));
    return (Picture){ sight,
                      { -to.x / level * long_, -to.y / level * long_ },
                      right,
                      vec3_cross(right, vec3_scale(to, -1)) };
}

static Reach reach_of(const BambooCulm *culm, Vec2 shadow) {
    const Vec3 foot = { culm->x_m, culm->y_m, culm->ground_m };
    const float high_m = culm->height_m;
    return (Reach){ { foot,
                      { foot.x, foot.y, foot.z + high_m },
                      { foot.x + shadow.x * high_m, foot.y + shadow.y * high_m, foot.z } } };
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
static bool shades_near(const Picture *picture, const Reach *reach) {
    const BambooSight *sight = picture->sight;
    const float half_m = sight->shadow_near_m + CROWN_M;
    uint32_t beyond = 0xffu;
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 way = vec3_sub(reach->points[i], sight->her);
        const float x = vec3_dot(way, picture->map_right), y = vec3_dot(way, picture->map_up);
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
                       bamboo_is_shoot(culm) ? 0 : 1 + (sight->snow ? sight->snow[i] : 0) };
}
