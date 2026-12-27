/* What one leaf is like, and how it stands in the air at a moment. */
#include <math.h>

#include "leaves_parts.h"
#include "physics_constants.h"

#define SHRINKS 10.0f /* a leaf that is left out is smaller over a tenth of the share */
#define OUT_OF_SIGHT 1.04f
#define TO_LENS_FROM_M 4.5f
#define TO_LENS_LAST_M 0.27f
#define TO_LENS_FROM_MM 40
#define TO_LENS_LONG_MM 110 /* a giant, or it would have to come nearer than the camera sees */
#define TO_LENS_SWINGS_RAD 9.0f
#define TO_LENS_TIPS_RAD 6.0f

/* Measures of real ones; how they fall: maple keys and plates of paper of that size, by eye from
 * films. A swing goes like a pendulum on the arc it draws: its time follows from its breadth. */
Leaf leaf_new(LeafKind kind, Vec3 at, int32_t day_of_year, uint32_t own) {
    static const struct {
        float least_m, most_m, rolls, rolls_radps, falls_mps;
        const char *signs;
    } SORT[LEAF_KINDS] = {
        [LEAF_MAPLE] = { 0.045f, 0.075f, 0.35f, 9, 0.95f, "*YXwyvkW" },
        [LEAF_CHERRY] = { 0.055f, 0.080f, 0.45f, 10, 0.95f, "%Q&9e*6x" },
        [LEAF_BAMBOO] = { 0.080f, 0.120f, 0.75f, 13, 1.0f, "l|/l)(!l" },
        [LEAF_PETAL] = { 0.022f, 0.030f, 0.45f, 11, 0.55f, "*c&v%0*8" },
    };
#define ANY(n) hash_unit((n), 0, own)
    const float swing_m = lerpf(0.05f, 0.14f, ANY(0)), tilt = lerpf(0.55f, 0.95f, ANY(1));
    const bool rolls = ANY(2) < SORT[kind].rolls;
    const float way = ANY(3) < 0.5f ? -1.0f : 1.0f;
    Leaf leaf = {
        .at = at,
        .prev = at,
        .heading_rad = TAU_F * ANY(4),
        .turns_radps = lerpf(-1.4f, 1.4f, ANY(5)),
        .phase_rad = TAU_F * ANY(6),
        .rate_radps = way * (rolls ? SORT[kind].rolls_radps * lerpf(0.7f, 1.3f, ANY(7))
                                   : 1.35f * sqrtf(GRAVITY_MPS2 * tanf(tilt) / swing_m) * 0.8f),
        .swing_m = rolls ? 0 : swing_m,
        .steep = tanf(tilt),
        .yaw_rad = rolls ? PI_F / 2 + 0.5f * (ANY(14) - 0.5f) : TAU_F * ANY(14),
        .falls_mps = SORT[kind].falls_mps * lerpf(0.8f, 1.25f, ANY(8)),
        .free = 1,
        .prev_free = 1,
        .rests_m = -INFINITY,
        .rests = { 0, 0, 1 },
        .kind = kind,
        .own = own,
    };
    const float length_m = lerpf(SORT[kind].least_m, SORT[kind].most_m, ANY(9));
    const Vec3 colour = leaf_colour(kind, day_of_year, own, false);
    leaf.mark.normal[3] = (int8_t)(1000 * length_m);
    leaf.mark.look[0] = (uint8_t)(255 * sqrtf(fminf(colour.x, 1)));
    leaf.mark.look[1] = (uint8_t)(255 * sqrtf(fminf(colour.y, 1)));
    leaf.mark.look[2] = (uint8_t)(255 * sqrtf(fminf(colour.z, 1)));
    leaf.mark.look[3] = (uint8_t)(SORT[kind].signs[(int32_t)(8 * ANY(10))] - ' ');
#undef ANY
    return leaf;
}

void leaves_show(Leaves *leaves, const LeafSight *sight) {
    leaves->shown_count = 0;
    for (int32_t i = 0; i < leaves->flying_count; i++) {
        const Leaf *leaf = &leaves->flying[i];
        const float left = (sight->share - unit_from_u32(leaf->own)) * SHRINKS + 1;
        const Vec4 at = mat4_point(sight->to_screen, vec3_sub(leaf->at, sight->origin));
        const float edge = OUT_OF_SIGHT * at.w;
        if (left <= 0 || fabsf(at.x) > edge || fabsf(at.y) > edge) {
            continue;
        }
        LeafMark *mark = &leaves->shown[leaves->shown_count++];
        *mark = leaf_mark_at(leaf, sight->back_s);
        mark->at.z -= leaf->state == LEAF_ON_HER ? sight->her_lower_m : 0;
        mark->normal[3] = (int8_t)((float)mark->normal[3] * fminf(left, 1));
    }
    if (leaves->to_lens.along[3] != 0 && leaves->shown_count < LEAVES_FLYING_MAX) {
        leaves->shown[leaves->shown_count++] = leaves->to_lens;
    }
}

void leaves_petal_to_lens(Leaves *leaves, Vec3 eye, Vec3 to, float share) {
    const Vec3 ahead = vec3_norm(vec3_sub(to, eye));
    const Vec3 right = vec3_norm(vec3_cross(ahead, (Vec3){ 0, 0, 1 }));
    const Vec3 up = vec3_cross(right, ahead);
    const float far = 1 - share, off_m = TO_LENS_FROM_M * far * lerpf(0.12f, 1, far) + TO_LENS_LAST_M;
    /* it swings from side to side and turns over, and faces the lens just as it fills it */
    const float swings = sinf(TO_LENS_SWINGS_RAD * far), aside_m = 0.10f * off_m * swings;
    const float turn = 0.9f * swings, tips = 1.1f * sinf(TO_LENS_TIPS_RAD * far);
    const Vec3 tall = vec3_add(vec3_scale(up, cosf(turn)), vec3_scale(right, sinf(turn)));
    const Vec3 along = vec3_add(vec3_scale(tall, cosf(tips)), vec3_scale(ahead, sinf(tips)));
    const Vec3 normal = vec3_sub(vec3_scale(tall, sinf(tips)), vec3_scale(ahead, cosf(tips)));
    const Vec3 at = vec3_add(eye, vec3_scale(ahead, off_m));
    leaves->to_lens = (LeafMark){
        .at = vec3_add(at, vec3_add(vec3_scale(right, aside_m),
                                    vec3_scale(up, 0.22f * off_m * far))),
        .along = { (int8_t)(127 * along.x), (int8_t)(127 * along.y), (int8_t)(127 * along.z),
                   LEAF_TO_LENS },
        .normal = { (int8_t)(127 * normal.x), (int8_t)(127 * normal.y), (int8_t)(127 * normal.z),
                    (int8_t)lerpf(TO_LENS_LONG_MM, TO_LENS_FROM_MM, far) },
        .look = { 255, 172, 196, '@' - ' ' }
    };
}

/* A swing runs on an arc: at both ends the leaf is highest and stands steepest, its outer edge up;
 * then it slides back down. A roll turns it over and over about a level axis across its way. */
LeafMark leaf_mark_at(const Leaf *leaf, float back_s) {
    const float part_ = 1 - back_s / SIM_DT_S;
    const float free = lerpf(leaf->prev_free, leaf->free, part_);
    const float heading = leaf->heading_rad - leaf->turns_radps * back_s;
    const float phase = leaf->phase_rad - leaf->rate_radps * back_s;
    const Vec2 way = { cosf(heading), sinf(heading) };
    LeafMark mark = leaf->mark;
    mark.at = vec3_lerp(leaf->prev, leaf->at, part_);
    Vec3 normal = leaf->rests;
    const float yaw = heading + leaf->yaw_rad;
    if (leaf->state == LEAF_FALLS) {
        const float s = sinf(phase);
        if (leaf->swing_m > 0) {
            const float steep = leaf->steep, out_m = leaf->swing_m * s * free;
            mark.at = vec3_add(mark.at, (Vec3){ way.x * out_m, way.y * out_m,
                                                0.5f * steep * s * out_m });
            normal = vec3_norm((Vec3){ -steep * s * way.x, -steep * s * way.y, 1 });
        } else {
            normal = (Vec3){ way.x * s, way.y * s, cosf(phase) };
        }
        const float side = vec3_dot(normal, leaf->rests) < 0 ? -1.0f : 1.0f;
        normal = vec3_norm(vec3_lerp(vec3_scale(leaf->rests, side), normal, free));
    }
    const Vec3 level = { cosf(yaw), sinf(yaw), 0 };
    const Vec3 along = vec3_norm(vec3_sub(level, vec3_scale(normal, vec3_dot(level, normal))));
    mark.along[0] = (int8_t)(127 * along.x);
    mark.along[1] = (int8_t)(127 * along.y);
    mark.along[2] = (int8_t)(127 * along.z);
    float flies = (leaf->is_fresh ? LEAF_FREE : LEAF_STIRRED) * free;
    if (leaf->state == LEAF_FLOATS) {
        flies = lerpf(LEAF_FREE, LEAF_AFLOAT, fminf(leaf->age_s / LEAF_GATHERS_S, 1));
    }
    mark.along[3] = (int8_t)(mark.along[3] + (int32_t)flies);
    mark.normal[0] = (int8_t)(127 * normal.x);
    mark.normal[1] = (int8_t)(127 * normal.y);
    mark.normal[2] = (int8_t)(127 * normal.z);
    return mark;
}
