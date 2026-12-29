#include "yumi.h"

#include "arrows.h"

/* The rest goes into the limbs, the string and the hum. TASTE between 0.6 and 0.8, the usual range
 * of wooden bows; it gives 57 m/s, as a yumi of this weight has. */
#define EFFICIENCY 0.69f
#define BEND_MOST_RAD 2.0f
#define BEND_ROUNDS 16

typedef struct { /* metres back from the grip and up from it */
    float back, up;
} LimbPlace;

/* A limb is an arc that leaves the grip upright; bend_rad: how far its end is turned. */
static LimbPlace on_limb(float long_m, float bend_rad, float share) {
    const float turn = fmaxf(bend_rad, 1e-3f) * share, round_m = long_m / fmaxf(bend_rad, 1e-3f);
    return (LimbPlace){ round_m * (1 - cosf(turn)), round_m * sinf(turn) };
}

/* the short lower limb is bent more, so that both ends come back equally far */
static float bend_of_lower(float upper_rad) {
    return upper_rad * YUMI_UPPER_M / YUMI_LOWER_M;
}

/* from one end of the bow over the hand to the other */
static float string_long_m(float bend_rad, float string_m) {
    const LimbPlace over = on_limb(YUMI_UPPER_M, bend_rad, 1);
    const LimbPlace under = on_limb(YUMI_LOWER_M, bend_of_lower(bend_rad), 1);
    return hypotf(string_m - over.back, over.up) + hypotf(string_m - under.back, under.up);
}

/* a string does not stretch: the limbs bend until it reaches */
static float bend_for(float string_m) {
    const float brace_rad = 2 * YUMI_BRACE_M / YUMI_UPPER_M;
    const float long_m = string_long_m(brace_rad, YUMI_BRACE_M);
    float less = 0, more = BEND_MOST_RAD;
    for (int32_t i = 0; i < BEND_ROUNDS; i++) {
        const float middle = 0.5f * (less + more);
        *(string_long_m(middle, string_m) > long_m ? &less : &more) = middle;
    }
    return less;
}

Vec3 yumi_nock(const YumiPlace *place, float string_m) {
    return vec3_add(place->grip, vec3_sub(vec3_scale(place->up, YUMI_REST_M),
                                          vec3_scale(place->ahead, string_m)));
}

YumiShape yumi_bent(const YumiPlace *place, float string_m) {
    const float bend_rad = bend_for(string_m);
    YumiShape shape;
    for (int32_t i = 0; i < YUMI_LIMB_PLACES; i++) {
        const float share = (float)i / (YUMI_LIMB_PLACES - 1);
        const LimbPlace over = on_limb(YUMI_UPPER_M, bend_rad, share);
        const LimbPlace under = on_limb(YUMI_LOWER_M, bend_of_lower(bend_rad), share);
        shape.upper[i] = vec3_add(place->grip, vec3_sub(vec3_scale(place->up, over.up),
                                                        vec3_scale(place->ahead, over.back)));
        shape.lower[i] = vec3_sub(place->grip, vec3_add(vec3_scale(place->up, under.up),
                                                        vec3_scale(place->ahead, under.back)));
    }
    shape.nock = yumi_nock(place, string_m);
    return shape;
}

/* a spring: half its pull times its way is the work her arm has put in */
float yumi_speed_mps(float string_m) {
    const float whole_m = YUMI_DRAW_M - YUMI_BRACE_M, drawn_m = string_m - YUMI_BRACE_M;
    const float work_j = 0.5f * YUMI_FULL_N * drawn_m * drawn_m / whole_m;
    return sqrtf(2 * EFFICIENCY * work_j / ARROW_KG);
}
