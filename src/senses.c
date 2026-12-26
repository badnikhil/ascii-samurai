#include "senses.h"

#define NEAREST_M 1.0f    /* nothing is noticed better than from here */
#define STILL_SHARE 0.02f /* of somebody who walks: what the eye makes of one who stands */
#define ASIDE_SOFT_RAD 0.35f
#define SOUND_PER_MPS 0.07f /* a wind of 1 m/s carries sound so much farther, or less far */
#define SOUND_WIND_MOST 0.55f
#define CALM_MPS 0.4f /* less wind than this only stirs the scent about */
#define CALM_SMELL_M 9.0f
#define PLUME_SPREAD 0.24f /* half breadth of a plume over its length: wandering air */
#define PLUME_FOOT_M 1.0f
#define LIGHT_WIND_MPS 3.0f
#define STEP_LOUD_M 7.0f /* at a walk through grass */

static float clear_at(float far_m, float reach_m);
static bool is_hidden(const Watcher *who, Vec3 there);

/* An eye notices what moves over it: the 1.5th power of the speed lets a slow creep come to half
 * the distance of a walk, and a run be seen from twice as far. */
float sense_sight(const Watcher *who, const Stimulus *what) {
    const Vec3 way = vec3_sub(what->at_m, who->eye_m);
    const float aside_rad = fabsf(remainderf(atan2f(way.y, way.x) - who->facing_rad, TAU_F));
    const float in_view =
        clampf((who->half_view_rad + ASIDE_SOFT_RAD - aside_rad) / ASIDE_SOFT_RAD, 0, 1);
    const float share = in_view * who->attention * who->light;
    if (share <= 0 || is_hidden(who, what->at_m)) {
        return 0;
    }
    const float moves = vec2_len(what->vel_mps) / SENSE_WALK_MPS;
    return share * (STILL_SHARE + moves * sqrtf(moves)) * clear_at(vec3_len(way), SENSE_SIGHT_M);
}

float sense_hearing(const Watcher *who, const Stimulus *what, Vec2 wind_mps) {
    const Vec3 way = vec3_sub(who->eye_m, what->at_m);
    const float towards_mps = vec2_dot(wind_mps, vec2_norm((Vec2){ way.x, way.y }));
    const float carries =
        1 + clampf(SOUND_PER_MPS * towards_mps, -SOUND_WIND_MOST, SOUND_WIND_MOST);
    return clear_at(vec3_len(way), what->loud_m * carries);
}

/* ponytail: the plume is there at once and as wide as the mean of minutes; carry puffs along with
 * the wind field when somebody has to smell where she stood a while ago. */
float sense_smell(const Watcher *who, const Stimulus *what, Vec2 wind_mps) {
    if (!what->smells) {
        return 0;
    }
    const Vec2 way = { who->eye_m.x - what->at_m.x, who->eye_m.y - what->at_m.y };
    const float wind = vec2_len(wind_mps);
    if (wind < CALM_MPS) {
        return clear_at(vec2_len(way), CALM_SMELL_M);
    }
    const Vec2 along = vec2_scale(wind_mps, 1 / wind);
    const float down_m = vec2_dot(way, along);
    if (down_m <= 0) {
        return 0;
    }
    const float across_m = way.x * along.y - way.y * along.x;
    const float half_m = PLUME_FOOT_M + PLUME_SPREAD * down_m;
    const float thins = sqrtf(LIGHT_WIND_MPS / fmaxf(wind, LIGHT_WIND_MPS));
    return thins * clear_at(down_m, SENSE_SMELL_M) *
           expf(-0.5f * (across_m / half_m) * (across_m / half_m));
}

float footsteps_loud_m(float speed_mps) {
    const float paces = speed_mps / SENSE_WALK_MPS;
    return STEP_LOUD_M * paces * sqrtf(paces);
}

static float clear_at(float far_m, float reach_m) {
    const float part = reach_m / fmaxf(far_m, NEAREST_M);
    return SENSE_CLEAR * part * part;
}

static bool is_hidden(const Watcher *who, Vec3 there) {
    const Vec3 by = vec3_sub(there, who->eye_m);
    const int32_t steps = 1 + (int32_t)(vec3_len(by) / 4.0f);
    for (int32_t i = 1; i < steps; i++) { /* a rise of the land between them */
        const Vec3 at = vec3_add(who->eye_m, vec3_scale(by, (float)i / (float)steps));
        if (terrain_height(who->terrain, at.x, at.y) > at.z) {
            return true;
        }
    }
    ColliderHit hit;
    const ShapePath sight = { who->eye_m, by, 0 };
    return who->colliders && colliders_sweep(who->colliders, &sight, 0, &hit);
}
