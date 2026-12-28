#include "look_reeds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "hash.h"
#include "reed_beds.h"

#define CLUMPS_MAX 6000
#define SEEN_M 60.0f
/* how deep the water is where they stand; below 0: so much the ground is higher */
#define DEEPEST_M 0.45f
#define DRIEST_M 0.18f
#define STILL_MPS 0.12f
#define SHARE 0.75f /* of the posts in a bed */
#define LOW_M 1.5f
#define HIGH_M 2.5f
#define PLUMED 0.6f /* of the stems */
#define TO_M (LOOK_DEEP_M / 32767)
#define TO_MPS (LOOK_FAST_MPS / 32767)

static void make(LookReeds *look, const LookLand *land);
static bool stands_at(const LookLand *land, int32_t x, int32_t y);

void look_reeds_collect(LookReeds *look, const ReedsSeen *seen) {
    if (look->made_for != seen->land->made) {
        make(look, seen->land);
    }
    const float day = (float)seen->day_of_year;
    look->dry = day < 200 ? 1 - clampf((day - 100) / 25, 0, 1) : clampf((day - 290) / 40, 0, 1);
    look->plumes = day < 200 ? PLUMED * look->dry : PLUMED * clampf((day - 225) / 30, 0, 1);
    const OrbitView *camera = seen->camera;
    look->seen_count = 0;
    for (int32_t i = 0; i < look->count; i++) {
        const Vec4 foot = look->all[i].foot;
        const Vec3 way = { foot.x - camera->eye.x, foot.y - camera->eye.y,
                           foot.z + 0.5f * foot.w - camera->eye.z };
        if (seen->boat->is_there && /* it lies on them */
            boat_has_deck(boat_local(&seen->boat->pose, (Vec2){ foot.x, foot.y }))) {
            continue;
        }
        const float ahead = vec3_dot(way, camera->fwd), over = camera->half_view;
        if (hypotf(foot.x - seen->about.x, foot.y - seen->about.y) < SEEN_M && ahead > -foot.w &&
            fabsf(vec3_dot(way, camera->right)) < over * seen->aspect * ahead + foot.w &&
            fabsf(vec3_dot(way, camera->up)) < over * ahead + foot.w) {
            look->seen[look->seen_count++] = (ReedClump){ { foot.x - seen->origin.x,
                                                            foot.y - seen->origin.y,
                                                            foot.z - seen->origin.z, foot.w } };
        }
    }
}

void look_reeds_free(LookReeds *look) {
    free(look->all);
    free(look->seen);
    *look = (LookReeds){ 0 };
}

static void make(LookReeds *look, const LookLand *land) {
    if (!look->all) {
        look->all = malloc(CLUMPS_MAX * sizeof *look->all);
        look->seen = malloc(CLUMPS_MAX * sizeof *look->seen);
        if (!look->all || !look->seen) {
            fprintf(stderr, "look: no memory for the reeds\n");
            look_reeds_free(look);
        }
    }
    look->count = 0;
    look->made_for = land->made;
    for (int32_t i = 0; look->all && land->water && i < land->cols * land->rows; i++) {
        const int32_t x = i % land->cols, y = i / land->cols;
        if (look->count == CLUMPS_MAX || !stands_at(land, x, y)) {
            continue;
        }
        const uint32_t own = hash2_u32(x, y, REEDS_SEED);
        look->all[look->count++].foot = (Vec4){
            (float)x + unit_from_u32(hash_u32(own + 1)) - 0.5f,
            (float)y + unit_from_u32(hash_u32(own + 2)) - 0.5f, land->height[i],
            lerpf(LOW_M, HIGH_M, unit_from_u32(hash_u32(own + 3)))
        };
    }
}

static bool stands_at(const LookLand *land, int32_t x, int32_t y) {
    const LookWater *water = &land->water[x + y * land->cols];
    const float depth_m = (float)water->depth * TO_M;
    return depth_m < DEEPEST_M && depth_m > -DRIEST_M && water->way == 0 &&
           hypotf((float)water->flow_x, (float)water->flow_y) * TO_MPS < STILL_MPS &&
           look_land_has_water_within(land, (Vec2){ (float)x, (float)y }, 2) &&
           reed_bed_at((Vec2){ (float)x, (float)y }) &&
           hash_unit(x, y, REEDS_SEED + 9) < SHARE;
}
