/* The table of her body: what is listed for the left side lies mirrored on the right, everything
 * hangs where a body has it. How it looks is in test_hero_draw.c. */
#include "check.h"

#include "hero_body.h"
#include "hero_gait.h"

typedef struct {
    Terrain ground;
    HeroGait gait;
} Standing;

static bool standing_setup(Standing *fixture);
static void standing_teardown(Standing *fixture);
static BodyPose level_pose(const Standing *fixture);

FIXTURE(Standing, standing_setup, standing_teardown)

/* she faces north, so left is west: the mirror is the plane x = 10 */
TEST_F(Standing, parts_she_has_twice_are_mirrored) {
    const BodyPose pose = level_pose(fixture);
    int32_t pairs = 0;
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        if (BODY_RODS[i].twice) {
            const Vec3 left = body_point(&pose, &BODY_RODS[i].b, SIDE_LEFT);
            const Vec3 right = body_point(&pose, &BODY_RODS[i].b, SIDE_RIGHT);
            CHECK(left.x < 10);
            CHECK_NEAR(right.x - 10, 10 - left.x, 1e-4);
            CHECK_NEAR(right.y, left.y, 1e-4);
            CHECK_NEAR(right.z, left.z, 1e-4);
            pairs++;
        }
    }
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) { /* these stand beside a joint in the middle */
        if (BODY_OVALS[i].twice) {
            const Vec3 left = body_point(&pose, &BODY_OVALS[i].middle, SIDE_LEFT);
            const Vec3 right = body_point(&pose, &BODY_OVALS[i].middle, SIDE_RIGHT);
            CHECK(left.x < 10 - 0.05f);
            CHECK_NEAR(right.x - 10, 10 - left.x, 1e-4);
        }
    }
    CHECK(pairs >= 8); /* two of the arm, one of the hand, three of the leg, two of the foot */
}

/* a point may turn with a part of the trunk: the ponytail hangs behind the head whichever way */
TEST_F(Standing, points_turn_with_their_part) {
    BodyPose pose = level_pose(fixture);
    const BodyPoint behind = { JOINT_HEAD, JOINT_HEAD, 0, TURNS_WITH_HEAD, { -0.2f, 0.1f, 0.3f } };
    pose.joint[JOINT_HEAD] = (Vec3){ 1, 2, 3 };
    pose.axes[TURNS_WITH_HEAD] = body_axes((Vec3){ 0, 0, 1 }, 0, 0); /* facing east */
    const Vec3 at = body_point(&pose, &behind, SIDE_LEFT);
    CHECK_NEAR(at.x, 0.8, 1e-5);
    CHECK_NEAR(at.y, 2.1, 1e-5);
    CHECK_NEAR(at.z, 3.3, 1e-5);
}

/* hers against 121 women of her height and build: hips 32.7 cm broad, waist 26.7, chest 25.5; she
 * is drawn a little more shapely than the mean. A sheath and a belt lie close to the waist. */
TEST(trunk_has_a_waist) {
    const float waist_m = 2 * BODY_STACKS[1].slices[0].half_left_m;
    float hips_m = 0, chest_m = 0;
    for (int32_t i = 0; i < BODY_STACKS[0].count; i++) {
        hips_m = fmaxf(hips_m, 2 * BODY_STACKS[0].slices[i].half_left_m);
    }
    for (int32_t i = 0; i < BODY_STACKS[1].count; i++) {
        chest_m = fmaxf(chest_m, 2 * BODY_STACKS[1].slices[i].half_left_m);
    }
    CHECK_NEAR(hips_m, 0.34, 0.02);
    CHECK_NEAR(chest_m, 0.25, 0.02);
    CHECK(waist_m < 0.7f * hips_m && waist_m < 0.9f * chest_m);
}

/* thick enough to be there, thin enough to be hers */
TEST(rods_have_the_thickness_of_limbs) {
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        const BodyRod *rod = &BODY_RODS[i];
        CHECK(rod->radius_a_m > 0.01f && rod->radius_a_m < 0.1f);
        CHECK(rod->radius_b_m > 0.01f && rod->radius_b_m < 0.1f);
    }
}

static bool standing_setup(Standing *fixture) {
    if (!terrain_init(&fixture->ground, 32, 32)) {
        return false;
    }
    const HeroMotion motion = {
        .pos = { 10, 12, 0 }, .facing_rad = PI_F / 2, .heading_rad = PI_F / 2, .grounded = true
    };
    hero_gait_stand(&fixture->gait, &motion, &(EntitySurroundings){ &fixture->ground, NULL });
    return true;
}

static void standing_teardown(Standing *fixture) {
    terrain_shutdown(&fixture->ground);
}

/* her standing pose with the right side made the mirror of the left */
static BodyPose level_pose(const Standing *fixture) {
    Skeleton body = fixture->gait.body;
    for (int32_t i = 0; i < JOINT_SHOULDER; i++) {
        body.joint[i].x = 10;
    }
    for (int32_t i = JOINT_SHOULDER; i < JOINT_COUNT; i += SIDE_COUNT) {
        const Vec3 left = body.joint[i];
        body.joint[i + SIDE_RIGHT] = (Vec3){ 20 - left.x, left.y, left.z };
    }
    return body_pose_at(&body, 1);
}
