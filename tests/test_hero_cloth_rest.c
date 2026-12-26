#include "check.h"

#include "hero_body.h"
#include "hero_cloth_fixture.h"
#include "rng.h"
#include "sim.h"

static void go_to_pose(Dancer *dancer, const Skeleton *body);
static float speed_in_pose(Dancer *dancer, Skeleton *body, int32_t seconds);
static void lay(Dancer *dancer, OutfitPart part, int32_t node, Vec3 from_pelvis);
static float hem_unevenness_m(const HeroCloth *outfit);

FIXTURE(Dancer, dancer_setup, dancer_teardown)

TEST_F(Dancer, everything_comes_to_rest_in_still_air) {
    dance(fixture, 1, (Vec2){ 1, 0 });
    dance(fixture, 6, (Vec2){ 0, 0 });
    static HeroCloth before;
    before = fixture->sim.outfit;
    dance(fixture, 1, (Vec2){ 0, 0 });
    const Cloth *cloth = &fixture->sim.outfit.cloth;
    CHECK(fastest_mps(cloth) < 0.02f);
    for (int32_t i = 0; i < cloth->node_count; i++) { /* a sixth of a character of her */
        CHECK(vec3_len(vec3_sub(cloth->pos[i], before.cloth.pos[i])) < 0.004f);
    }
}

/* She stands still often, and the legs she stops with are never twice the same: a pleat that has
 * been folded the wrong way or lies on a knee would stay there. */
TEST_F(Dancer, every_stop_ends_in_the_same_even_hem) {
    Rng rng;
    rng_seed(&rng, 99);
    const int32_t stops = test_share(20);
    for (int32_t stop = 0; stop < stops; stop++) {
        fixture->input.held[ACT_RUN] = rng_unit(&rng) < 0.6f;
        for (int32_t leg = 0; leg < 2; leg++) {
            const float way_rad = rng_unit(&rng) * 2 * PI_F;
            dance(fixture, 0.3f + rng_unit(&rng), (Vec2){ cosf(way_rad), sinf(way_rad) });
        }
        dance(fixture, 8, (Vec2){ 0, 0 });
        CHECK(fastest_mps(&fixture->sim.outfit.cloth) < 0.02f);
        CHECK(hem_unevenness_m(&fixture->sim.outfit) < 0.06f);
    }
}

/* One stop in thousands left her so: a pleat behind her had gone through the one beside it, and
 * that side of the hem hung 7 cm high for as long as she stood. (forward, left, up) from her
 * pelvis. */
TEST_F(Dancer, a_pleat_that_is_folded_over_the_next_one_opens) {
    static const Vec3 FOLDED[4 * 12] = {
        { 0.117f, 0.009f, -0.076f },   { 0.122f, 0.094f, -0.072f },   { 0.076f, 0.175f, -0.068f },
        { -0.012f, 0.194f, -0.070f },  { -0.075f, 0.149f, -0.075f },  { -0.142f, 0.097f, -0.066f },
        { -0.207f, 0.001f, -0.046f },  { -0.128f, -0.083f, -0.073f }, { -0.076f, -0.147f, -0.076f },
        { -0.007f, -0.184f, -0.074f }, { 0.077f, -0.152f, -0.074f },  { 0.111f, -0.076f, -0.076f },
        { 0.157f, 0.017f, -0.310f },   { 0.165f, 0.126f, -0.303f },   { 0.093f, 0.208f, -0.300f },
        { -0.009f, 0.214f, -0.303f },  { -0.087f, 0.157f, -0.309f },  { -0.111f, 0.034f, -0.292f },
        { -0.144f, -0.107f, -0.248f }, { -0.174f, -0.073f, -0.305f }, { -0.044f, -0.138f, -0.308f },
        { 0.003f, -0.189f, -0.307f },  { 0.082f, -0.150f, -0.309f },  { 0.125f, -0.074f, -0.312f },
        { 0.179f, 0.023f, -0.547f },   { 0.189f, 0.144f, -0.538f },   { 0.108f, 0.236f, -0.533f },
        { -0.006f, 0.241f, -0.535f },  { -0.113f, 0.153f, -0.543f },  { -0.211f, 0.005f, -0.505f },
        { -0.150f, -0.059f, -0.480f }, { -0.159f, -0.134f, -0.533f }, { -0.056f, -0.159f, -0.542f },
        { 0.020f, -0.206f, -0.540f },  { 0.091f, -0.153f, -0.543f },  { 0.143f, -0.074f, -0.549f },
        { 0.198f, 0.030f, -0.784f },   { 0.202f, 0.155f, -0.774f },   { 0.119f, 0.256f, -0.766f },
        { -0.004f, 0.266f, -0.768f },  { -0.168f, 0.147f, -0.771f },  { -0.226f, 0.062f, -0.734f },
        { -0.171f, -0.030f, -0.715f }, { -0.177f, -0.124f, -0.769f }, { -0.079f, -0.171f, -0.775f },
        { 0.015f, -0.224f, -0.773f },  { 0.105f, -0.163f, -0.778f },  { 0.168f, -0.075f, -0.784f },
    };
    dance(fixture, 3, (Vec2){ 0, 0 });
    for (int32_t i = COLS; i < HAKAMA_ROWS * COLS; i++) {
        const float down = fmaxf(4.0f * (float)(i / COLS) / HEM_ROW - 1, 0);
        const int32_t col = i % COLS / 2, next = (i % COLS + 1) / 2 % 12;
        const int32_t row = down < 3 ? (int32_t)down : 2;
        const Vec3 above = vec3_lerp(FOLDED[col + 12 * row], FOLDED[next + 12 * row], 0.5f);
        const Vec3 below =
            vec3_lerp(FOLDED[col + 12 * row + 12], FOLDED[next + 12 * row + 12], 0.5f);
        lay(fixture, OUTFIT_HAKAMA, i, vec3_lerp(above, below, down - (float)row));
    }
    dance(fixture, 5, (Vec2){ 0, 0 });
    CHECK(hem_unevenness_m(&fixture->sim.outfit) < 0.04f);
}

/* A kilometre off a float counts in 0.06 mm, more than a node falls in a substep. */
TEST_F(Dancer, it_comes_to_rest_far_from_the_origin_too) {
    dance(fixture, 1, (Vec2){ 1, 0 });
    dance(fixture, 1, (Vec2){ 0, 0 });
    HeroCloth *outfit = &fixture->sim.outfit;
    Skeleton body = fixture->sim.gait.body;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        body.joint[i].x += 1024;
    }
    outfit->origin.x += 1024;
    CHECK(speed_in_pose(fixture, &body, 6) < 0.02f);
}

/* as in a stance with the sword: nothing holds a pleat where two demands on it disagree */
TEST_F(Dancer, it_comes_to_rest_in_a_lunge) {
    for (float stride_m = 0.3f; stride_m < 1; stride_m += 0.2f) {
        dance(fixture, 1, (Vec2){ 0, 0 });
        Skeleton body = fixture->sim.gait.body;
        for (int32_t i = 0; i < JOINT_KNEE; i++) {
            body.joint[i].z -= 0.25f * stride_m;
        }
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            Vec3 *ankle = &body.joint[JOINT_ANKLE + side];
            ankle->x += (side == SIDE_LEFT ? 0.5f : -0.5f) * stride_m;
            body.joint[JOINT_KNEE + side] =
                limb_middle_joint(body.joint[JOINT_HIP + side], *ankle,
                                  (LimbLengths){ THIGH_M, SHANK_M }, (Vec3){ 1, 0, 0 });
        }
        go_to_pose(fixture, &body);
        CHECK(speed_in_pose(fixture, &body, 6) < 0.02f);
    }
}

/* in a fifth of a second from how she stands */
static void go_to_pose(Dancer *dancer, const Skeleton *body) {
    const Sim *sim = &dancer->sim;
    Skeleton between = sim->gait.body;
    for (int32_t step = 1; step <= SIM_HZ / 5; step++) {
        skeleton_begin_step(&between);
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            between.joint[i] = vec3_lerp(sim->gait.body.joint[i], body->joint[i],
                                         (float)step / (float)(SIM_HZ / 5));
        }
        hero_cloth_step(&dancer->sim.outfit, &between, &sim->wind, &sim->terrain, SIM_DT_S);
    }
}

/* how fast the fastest node still is after so long in one pose */
static float speed_in_pose(Dancer *dancer, Skeleton *body, int32_t seconds) {
    const Sim *sim = &dancer->sim;
    skeleton_begin_step(body);
    for (int32_t i = 0; i < seconds * SIM_HZ; i++) {
        hero_cloth_step(&dancer->sim.outfit, body, &sim->wind, &sim->terrain, SIM_DT_S);
    }
    return fastest_mps(&sim->outfit.cloth);
}

/* puts a node of her clothes there and lets go */
static void lay(Dancer *dancer, OutfitPart part, int32_t node, Vec3 from_pelvis) {
    const BodyPose pose = body_pose_at(&dancer->sim.gait.body, 1);
    Cloth *cloth = &dancer->sim.outfit.cloth;
    node += cloth->pieces[part].first;
    const Vec3 pelvis = vec3_sub(pose.joint[JOINT_PELVIS], dancer->sim.outfit.origin);
    cloth->pos[node] =
        vec3_add(pelvis, body_axes_vector(&pose.axes[TURNS_WITH_PELVIS], from_pelvis));
    cloth->vel_mps[node] = (Vec3){ 0 };
}

/* From the lowest node of the hem to the highest. The folds between her legs hang as they come. */
static float hem_unevenness_m(const HeroCloth *outfit) {
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + HEM_ROW * COLS;
    float least = INFINITY, most = -INFINITY;
    for (int32_t i = first; i < first + COLS; i++) {
        const int32_t from_seam = (i - first) % (COLS / 2);
        if (from_seam < 3 || from_seam > COLS / 2 - 3) {
            continue;
        }
        least = fminf(least, outfit->cloth.pos[i].z);
        most = fmaxf(most, outfit->cloth.pos[i].z);
    }
    return most - least;
}
