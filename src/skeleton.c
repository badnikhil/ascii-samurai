#include "skeleton.h"

#include <string.h>

typedef struct {
    Joint from, to;
    float mass; /* fraction of the body */
    float com;  /* where its centre lies, as a part of the way from `from` to `to` */
} Segment;

/* Winter, table 4.1 (after Dempster), limbs once per side. The trunk's row runs from the hips to
 * the shoulders with its centre halfway; JOINT_NECK lies at that upper end. */
static const Segment TRUNK_AND_HEAD[] = {
    { JOINT_PELVIS, JOINT_NECK, 0.497f, 0.50f },
    { JOINT_NECK, JOINT_HEAD, 0.081f, 1.0f },
};
static const Segment LIMBS[] = {
    { JOINT_SHOULDER, JOINT_ELBOW, 0.028f, 0.436f }, { JOINT_ELBOW, JOINT_WRIST, 0.016f, 0.430f },
    { JOINT_WRIST, JOINT_HAND, 0.006f, 0.506f },     { JOINT_HIP, JOINT_KNEE, 0.100f, 0.433f },
    { JOINT_KNEE, JOINT_ANKLE, 0.0465f, 0.433f },    { JOINT_ANKLE, JOINT_BALL, 0.0145f, 0.50f },
};
enum {
    TRUNK_SEGMENTS = sizeof TRUNK_AND_HEAD / sizeof TRUNK_AND_HEAD[0],
    LIMB_SEGMENTS = sizeof LIMBS / sizeof LIMBS[0]
};

static Vec3 segment_moment(const Skeleton *s, Segment segment, int32_t side);

void skeleton_begin_step(Skeleton *s) {
    memcpy(s->prev, s->joint, sizeof s->prev);
    s->head_prev = s->head;
}

BodyAxes skeleton_head_at(const Skeleton *s, float alpha) {
    return body_axes_from(vec3_lerp(s->head_prev.left, s->head.left, alpha),
                          vec3_lerp(s->head_prev.up, s->head.up, alpha));
}

BodyAxes body_axes_from(Vec3 to_left, Vec3 up) {
    const Vec3 left = vec3_norm(to_left);
    const Vec3 fwd = vec3_norm(vec3_cross(left, up));
    return (BodyAxes){ fwd, left, vec3_cross(fwd, left) };
}

BodyAxes body_axes(Vec3 up, float heading_rad, float roll_rad) {
    Vec3 spine = vec3_norm(up);
    Vec3 facing = { cosf(heading_rad), sinf(heading_rad), 0 };
    Vec3 fwd = vec3_norm(vec3_sub(facing, vec3_scale(spine, vec3_dot(facing, spine))));
    Vec3 left = vec3_cross(spine, fwd);
    float c = cosf(roll_rad), s = sinf(roll_rad);
    return (BodyAxes){ .fwd = fwd,
                       .left = vec3_add(vec3_scale(left, c), vec3_scale(spine, s)),
                       .up = vec3_sub(vec3_scale(spine, c), vec3_scale(left, s)) };
}

/* the triangle of the two bones and the line from root to end, by the law of cosines */
Vec3 limb_middle_joint(Vec3 root, Vec3 end, LimbLengths bones, Vec3 pole) {
    Vec3 line = vec3_sub(end, root);
    float reach_m = vec3_len(line);
    Vec3 along = vec3_norm(line);
    float longest_m = bones.upper_m + bones.lower_m;
    float shortest_m = fabsf(bones.upper_m - bones.lower_m);
    float span_m = fmaxf(clampf(reach_m, shortest_m, longest_m), 1e-6f);
    float along_m =
        (span_m * span_m + bones.upper_m * bones.upper_m - bones.lower_m * bones.lower_m) /
        (2 * span_m);
    float aside_m = sqrtf(fmaxf(bones.upper_m * bones.upper_m - along_m * along_m, 0));
    Vec3 aside = vec3_norm(vec3_sub(pole, vec3_scale(along, vec3_dot(pole, along))));
    return vec3_add(root, vec3_add(vec3_scale(along, along_m), vec3_scale(aside, aside_m)));
}

Vec3 skeleton_com(const Skeleton *s) {
    Vec3 sum = { 0 };
    for (int32_t i = 0; i < TRUNK_SEGMENTS; i++) {
        sum = vec3_add(sum, segment_moment(s, TRUNK_AND_HEAD[i], SIDE_LEFT));
    }
    for (int32_t i = 0; i < LIMB_SEGMENTS; i++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            sum = vec3_add(sum, segment_moment(s, LIMBS[i], side));
        }
    }
    return sum; /* the masses add up to 1 */
}

static Vec3 segment_moment(const Skeleton *s, Segment segment, int32_t side) {
    Vec3 from = s->joint[joint_of(segment.from, side)], to = s->joint[joint_of(segment.to, side)];
    return vec3_scale(vec3_lerp(from, to, segment.com), segment.mass);
}
