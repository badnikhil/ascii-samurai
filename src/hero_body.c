#include "hero_body.h"

/* clang-format off */
/* a joint, or a place beside one that turns with a part of the trunk */
#define ON(joint)                  { joint, joint, 0, TURNS_NEVER, { 0, 0, 0 } }
#define BY(joint, turn, ...)       { joint, joint, 0, turn, { __VA_ARGS__ } }
#define ALONG(from, to, share)     { from, to, share, TURNS_NEVER, { 0, 0, 0 } }
#define ALONG_BY(from, to, share, turn, ...) { from, to, share, turn, { __VA_ARGS__ } }

const BodyRod BODY_RODS[] = {
    { ON(JOINT_NECK), ON(JOINT_HEAD), 0.040f, 0.038f, STUFF_SKIN, false },
    { BY(JOINT_NECK, TURNS_WITH_CHEST, 0, 0, -0.010f), ON(JOINT_SHOULDER),
      0.022f, 0.036f, STUFF_SHIRT, true },
    { ON(JOINT_SHOULDER), ON(JOINT_ELBOW), 0.038f, 0.029f, STUFF_SLEEVE, true },
    { ON(JOINT_ELBOW), ON(JOINT_WRIST), 0.032f, 0.036f, STUFF_SLEEVE, true },
    { ON(JOINT_WRIST), ALONG(JOINT_WRIST, JOINT_HAND, 0.75f), 0.025f, 0.018f, STUFF_SKIN, true },
    { ON(JOINT_HIP), ON(JOINT_KNEE), 0.090f, 0.050f, STUFF_LEGGINGS, true },
    /* the calf lies behind the bone and is fullest in its upper third */
    { ON(JOINT_KNEE), ALONG_BY(JOINT_KNEE, JOINT_ANKLE, 0.3f, TURNS_WITH_PELVIS, -0.014f, 0, 0),
      0.048f, 0.052f, STUFF_LEGGINGS, true },
    { ALONG_BY(JOINT_KNEE, JOINT_ANKLE, 0.3f, TURNS_WITH_PELVIS, -0.014f, 0, 0), ON(JOINT_ANKLE),
      0.052f, 0.030f, STUFF_LEGGINGS, true },
    /* the ball and the toes are on the ground, their middle lies above it */
    { ON(JOINT_ANKLE),
      BY(JOINT_BALL, TURNS_NEVER, 0, 0, 0.028f), 0.036f, 0.030f, STUFF_SHOE, true },
    { BY(JOINT_BALL, TURNS_NEVER, 0, 0, 0.028f),
      ALONG_BY(JOINT_BALL, JOINT_TOE, 0.7f, TURNS_NEVER, 0, 0, 0.022f),
      0.030f, 0.022f, STUFF_SHOE, true },
    { BY(JOINT_HEAD, TURNS_WITH_HEAD, -0.095f, 0, 0.055f),
      BY(JOINT_HEAD, TURNS_WITH_HEAD, -0.150f, 0, 0.030f),
      0.026f, 0.036f, STUFF_TAIL, false },
    /* her throat in the opening of the kimono, and the edges of that, crossed over the breast */
    { BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.040f, 0, 0.235f),
      BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.090f, 0, 0.170f),
      0.036f, 0.018f, STUFF_SKIN, false },
    { BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.030f, 0.050f, 0.225f),
      BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.102f, 0.014f, 0.150f),
      0.012f, 0.012f, STUFF_COLLAR, true },
    { BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.102f, 0.014f, 0.150f),
      BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.080f, -0.046f, 0.010f),
      0.012f, 0.012f, STUFF_COLLAR, false },
    /* in the sash at her left hip, the hilt forward and up */
    { BY(JOINT_PELVIS, TURNS_WITH_PELVIS, 0.10f, 0.150f, 0.185f),
      BY(JOINT_PELVIS, TURNS_WITH_PELVIS, -0.45f, 0.235f, -0.250f),
      0.020f, 0.014f, STUFF_SHEATH, false },
    { BY(JOINT_PELVIS, TURNS_WITH_PELVIS, 0.28f, 0.100f, 0.340f),
      BY(JOINT_PELVIS, TURNS_WITH_PELVIS, 0.10f, 0.150f, 0.185f),
      0.018f, 0.018f, STUFF_HILT, false },
};
const int32_t BODY_ROD_COUNT = sizeof BODY_RODS / sizeof BODY_RODS[0];

const BodyOval BODY_OVALS[] = {
    { BY(JOINT_WAIST, TURNS_WITH_CHEST, 0.066f, 0.058f, 0.115f),    /* bust */
      { 0.058f, 0.060f, 0.060f }, STUFF_SHIRT, true },
    { BY(JOINT_PELVIS, TURNS_WITH_PELVIS, -0.045f, 0.070f, -0.010f), /* seat */
      { 0.085f, 0.085f, 0.085f }, STUFF_LEGGINGS, true },
    { BY(JOINT_PELVIS, TURNS_WITH_PELVIS, 0, 0, 0.185f),            /* sash */
      { 0.092f, 0.116f, 0.050f }, STUFF_SASH, false },
    { BY(JOINT_HEAD, TURNS_WITH_HEAD, 0.018f, 0, -0.012f),          /* face */
      { 0.086f, 0.060f, 0.104f }, STUFF_SKIN, false },
    { BY(JOINT_HEAD, TURNS_WITH_HEAD, -0.030f, 0, 0.006f),          /* hair */
      { 0.090f, 0.094f, 0.112f }, STUFF_HAIR, false },
    { BY(JOINT_HEAD, TURNS_WITH_HEAD, -0.118f, 0, 0.055f),          /* ribbon */
      { 0.030f, 0.045f, 0.036f }, STUFF_SASH, false },
};
const int32_t BODY_OVAL_COUNT = sizeof BODY_OVALS / sizeof BODY_OVALS[0];

static const BodySlice HIP_SLICES[] = {
    { -0.06f, 0.150f, 0.090f, -0.005f }, { -0.02f, 0.176f, 0.108f, -0.014f },
    { 0.03f, 0.174f, 0.112f, -0.016f },  { 0.09f, 0.150f, 0.100f, -0.010f },
    { 0.15f, 0.112f, 0.079f, 0.000f }, /* the shirt is tucked in under the sash */
};
static const BodySlice CHEST_SLICES[] = {
    { -0.06f, 0.097f, 0.070f, 0.004f }, { 0.02f, 0.104f, 0.076f, 0.006f },
    { 0.09f, 0.119f, 0.086f, 0.008f },  { 0.15f, 0.121f, 0.084f, 0.004f },
    { 0.19f, 0.086f, 0.064f, 0.000f },  { 0.225f, 0.042f, 0.042f, -0.004f },
};
/* clang-format on */
#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))
const BodyStack BODY_STACKS[BODY_STACK_COUNT] = {
    { JOINT_PELVIS, TURNS_WITH_PELVIS, HIP_SLICES, COUNT(HIP_SLICES), STUFF_LEGGINGS },
    { JOINT_WAIST, TURNS_WITH_CHEST, CHEST_SLICES, COUNT(CHEST_SLICES), STUFF_SHIRT },
};

/* The axes of the trunk come from the joints, so they lie between two steps as those do. */
BodyPose body_pose_at(const Skeleton *skeleton, float alpha) {
    BodyPose pose;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        pose.joint[i] = skeleton_joint_at(skeleton, (Joint)i, alpha);
    }
    const Vec3 *j = pose.joint;
    pose.axes[TURNS_WITH_PELVIS] =
        body_axes_from(vec3_sub(j[JOINT_HIP + SIDE_LEFT], j[JOINT_HIP + SIDE_RIGHT]),
                       vec3_sub(j[JOINT_WAIST], j[JOINT_PELVIS]));
    pose.axes[TURNS_WITH_CHEST] =
        body_axes_from(vec3_sub(j[JOINT_SHOULDER + SIDE_LEFT], j[JOINT_SHOULDER + SIDE_RIGHT]),
                       vec3_sub(j[JOINT_NECK], j[JOINT_WAIST]));
    pose.axes[TURNS_WITH_HEAD] = skeleton_head_at(skeleton, alpha);
    pose.axes[TURNS_NEVER] = (BodyAxes){ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    return pose;
}

Vec3 body_point(const BodyPose *pose, const BodyPoint *point, int32_t side) {
    const Vec3 from = pose->joint[point->from + (point->from >= JOINT_SHOULDER ? side : 0)];
    const Vec3 to = pose->joint[point->to + (point->to >= JOINT_SHOULDER ? side : 0)];
    const Vec3 at = { point->at.x, point->at.y * side_sign(side), point->at.z };
    return vec3_add(vec3_lerp(from, to, point->share),
                    body_axes_vector(&pose->axes[point->turn], at));
}
