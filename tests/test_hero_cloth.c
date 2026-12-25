/* Her hair and clothes on her while she stands, runs, stops, turns and jumps: they come to rest,
 * stay outside her, keep their length and stream with the wind. */
#include "check.h"

#include <string.h>

#include "cloth_body.h"
#include "rng.h"
#include "sim.h"
#include "view_grounds.h"

#define COLS 12 /* of the hakama */
#define LEGS STUFF_BIT(STUFF_LEGGINGS)

typedef struct {
    Sim sim;
    Input input;
} Dancer;

typedef struct {      /* what went wrong in a dance */
    float inside_m;   /* the deepest that a node was inside a part it lies on */
    float stretch;    /* the most: of a strand, or of one column of the hakama */
    int32_t steps;    /* of these: */
    int32_t torn;     /* something was more than 3 % too long */
    int32_t legs_out; /* a leg was outside a row of the hakama */
} Faults;

static bool dancer_setup(Dancer *fixture);
static void dancer_teardown(Dancer *fixture);
static void dance(Dancer *dancer, float seconds, Vec2 move);
static void dance_all(Dancer *dancer, Faults *faults);
static void go_to_pose(Dancer *dancer, const Skeleton *body);
static float speed_in_pose(Dancer *dancer, Skeleton *body, int32_t seconds);
static void look(const Dancer *dancer, Faults *faults);
static float depth_in_body(const BodySolids *solids, uint32_t trunk, Vec3 at);
static float depth_in_ball(const SolidOval *oval, Vec3 at);
static float stretch_down(const Cloth *cloth, const ClothPiece *piece);
static bool leg_is_out(const Dancer *dancer, int32_t side, int32_t row);
static Vec3 leg_point(const Skeleton *body, int32_t side, float below_hip_m, Vec3 *up);
static Vec3 end_of(const Dancer *dancer, OutfitPart part);
static void lay(Dancer *dancer, OutfitPart part, int32_t node, Vec3 from_pelvis);
static float half_width(const HeroCloth *outfit, int32_t row);
static float hem_unevenness_m(const HeroCloth *outfit);
static float lowest_above_ground_m(const Dancer *dancer);
static float fastest_mps(const Cloth *cloth);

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
    static const Vec3 FOLDED[4 * COLS] = {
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
    for (int32_t i = 0; i < 4 * COLS; i++) {
        lay(fixture, OUTFIT_HAKAMA, COLS + i, FOLDED[i]);
    }
    CHECK(hem_unevenness_m(&fixture->sim.outfit) > 0.06f);
    dance(fixture, 5, (Vec2){ 0, 0 });
    CHECK(hem_unevenness_m(&fixture->sim.outfit) < 0.04f);
}

TEST_F(Dancer, the_ponytail_hangs_down_her_back_at_its_length) {
    dance(fixture, 5, (Vec2){ 0, 0 });
    const Cloth *cloth = &fixture->sim.outfit.cloth;
    const ClothPiece *tail = &cloth->pieces[OUTFIT_TAIL];
    const Vec3 band = cloth->pos[tail->first + 1], end = cloth->pos[tail->first + tail->rows - 1];
    CHECK_REL(band.z - end.z, 0.45, 0.03);
    CHECK_NEAR(end.x, band.x, 0.03);
    CHECK_NEAR(end.y, band.y, 0.01);
}

/* narrow at the waist, a little wider at the hem than at the hips */
TEST_F(Dancer, the_hakama_has_the_shape_of_an_a) {
    dance(fixture, 3, (Vec2){ 0, 0 });
    const HeroCloth *outfit = &fixture->sim.outfit;
    const float waist_m = half_width(outfit, 0), hips_m = half_width(outfit, 1);
    CHECK(waist_m < 0.7f * hips_m);
    CHECK(half_width(outfit, 4) > hips_m && half_width(outfit, 4) < 1.5f * hips_m);
}

/* Run, stop, run back, turn, jump, all of it in a wind. For a moment a thread is too long; nothing
 * is ever inside her and no leg outside the hakama. */
TEST_F(Dancer, nothing_goes_through_her_or_tears) {
    Faults faults = { 0 };
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 2 });
    dance_all(fixture, &faults);
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_NEAR(faults.stretch, 0, 0.08);
    CHECK_NEAR(faults.torn, 0, faults.steps / 20);
    CHECK_INT(faults.legs_out, 0);
}

/* draw cut, falling cut, rising cut, sheathed again: her hands go at up to 9 m/s, and the sleeves
 * hang on them */
TEST_F(Dancer, a_cut_does_not_pull_the_sleeves_through_her) {
    Faults faults = { 0 };
    dance(fixture, 1, (Vec2){ 0, 0 });
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        fixture->input.pressed[ACT_ATTACK] = i < 3 * SIM_HZ && i % SIM_HZ == 0;
        fixture->input.pressed[ACT_SHEATHE] = i == 3 * SIM_HZ;
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        look(fixture, &faults);
    }
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_NEAR(faults.stretch, 0, 0.08);
    CHECK_INT(faults.legs_out, 0);
}

/* on a slope the ground is higher under one side of the hem than under her feet */
TEST_F(Dancer, nothing_hangs_into_the_ground) {
    ground_plane(&fixture->sim, 0.6f, 60, 0);
    sim_set_hero(&fixture->sim,
                 world_add_entity(&fixture->sim.world, (Vec3){ 60, 50, 0 }, 0.3f, 1.7f));
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ i < SIM_HZ, 0 });
        /* the ground is looked up where a node was before the step */
        CHECK(lowest_above_ground_m(fixture) > -0.03f);
    }
    CHECK_NEAR(lowest_above_ground_m(fixture), 0, 0.002);
}

TEST_F(Dancer, a_wind_streams_her_hair_and_sleeves_downwind_and_they_flutter) {
    dance(fixture, 3, (Vec2){ 0, 0 });
    const Vec3 tail = end_of(fixture, OUTFIT_TAIL), ribbon = end_of(fixture, OUTFIT_RIBBON_LEFT);
    const Vec3 sleeve = end_of(fixture, OUTFIT_SLEEVE_LEFT);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 6 }); /* from her right */
    dance(fixture, 2, (Vec2){ 0, 0 });
    float least = INFINITY, most = -INFINITY, tail_sum = 0, sleeve_sum = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const float off_m = end_of(fixture, OUTFIT_RIBBON_LEFT).y - ribbon.y;
        least = fminf(least, off_m);
        most = fmaxf(most, off_m);
        tail_sum += (end_of(fixture, OUTFIT_TAIL).y - tail.y) / (4 * SIM_HZ);
        sleeve_sum += (end_of(fixture, OUTFIT_SLEEVE_LEFT).y - sleeve.y) / (4 * SIM_HZ);
    }
    CHECK(tail_sum > 0.08f);
    CHECK(sleeve_sum > 0.04f);
    CHECK(least > 0 && most - least > 0.02f);
}

/* She stops and it swings past where it hangs, and hardly a third time. */
TEST_F(Dancer, the_ponytail_swings_forward_when_she_stops_and_settles) {
    dance(fixture, 5, (Vec2){ 0, 0 });
    const float hangs_m = end_of(fixture, OUTFIT_TAIL).x;
    dance(fixture, 2, (Vec2){ 1, 0 });
    CHECK(end_of(fixture, OUTFIT_TAIL).x < hangs_m - 0.04f);
    float forward_m = 0, late_m = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const float off_m = end_of(fixture, OUTFIT_TAIL).x - hangs_m;
        forward_m = fmaxf(forward_m, off_m);
        late_m = i > 5 * SIM_HZ / 2 ? fmaxf(late_m, fabsf(off_m)) : late_m;
    }
    CHECK(forward_m > 0.06f);
    CHECK(late_m < 0.05f);
}

/* half of its height up, all of it down: the hem goes out only on the way down */
TEST_F(Dancer, the_hakama_opens_when_she_comes_down) {
    dance(fixture, 2, (Vec2){ 0, 0 });
    fixture->input.pressed[ACT_JUMP] = true;
    float up_m = 0, down_m = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const Entity *hero = &fixture->sim.world.ents[0];
        float hem_m = 0;
        for (int32_t col = 0; col < COLS; col++) {
            const Vec3 at =
                fixture->sim.outfit.cloth
                    .pos[fixture->sim.outfit.cloth.pieces[OUTFIT_HAKAMA].first + col + 4 * COLS];
            const Vec3 pelvis =
                vec3_sub(fixture->sim.gait.body.joint[JOINT_PELVIS], fixture->sim.outfit.origin);
            hem_m += hypotf(at.x - pelvis.x, at.y - pelvis.y) / COLS;
        }
        up_m = fabsf(hero->vel.z) < 0.4f && hero->pos.z > 0.3f ? hem_m : up_m;
        down_m = hero->vel.z < -2 ? fmaxf(down_m, hem_m) : down_m;
    }
    CHECK(up_m > 0 && down_m > 1.25f * up_m);
}

/* Whipped into the corner between shoulder and trunk, the way out of the one leads into the other.
 */
TEST_F(Dancer, hair_between_shoulder_and_trunk_gets_out_of_both) {
    dance(fixture, 1, (Vec2){ 0, 0 });
    HeroCloth *outfit = &fixture->sim.outfit;
    Cloth *cloth = &outfit->cloth;
    const ClothPiece *tail = &cloth->pieces[OUTFIT_TAIL];
    const BodyPose pose = body_pose_at(&fixture->sim.gait.body, 1);
    BodySolids solids;
    body_solids_at(&solids, &pose, outfit->origin, STUFF_BIT(STUFF_SHIRT));
    const ClothUnder under = { STUFF_BIT(STUFF_SHIRT), 0.02f };
    Rng rng;
    rng_seed(&rng, 8);
    float deepest_m = 0;
    for (int32_t i = 0; i < 4000; i++) {
        const Vec3 off = { 0.2f * (rng_unit(&rng) - 0.5f), 0.2f * (rng_unit(&rng) - 0.5f),
                           0.2f * (rng_unit(&rng) - 0.5f) };
        const Vec3 shoulder = vec3_sub(pose.joint[JOINT_SHOULDER + i % SIDE_COUNT], outfit->origin);
        const int32_t node = tail->first + tail->rows - 1;
        cloth->pos[node] = cloth->before[node] = vec3_add(shoulder, off);
        cloth_keep_out(cloth, tail, under, &solids, &solids);
        deepest_m = fmaxf(deepest_m, depth_in_body(&solids, under.stuffs, cloth->pos[node]));
    }
    CHECK_NEAR(deepest_m, 0, 0.001);
}

/* any keys at all, the sword's too, in gusts, for a minute (20 in a soak); then she stands still */
TEST_F(Dancer, a_minute_of_anything_leaves_it_whole_and_outside_her) {
    Rng rng;
    rng_seed(&rng, 5);
    Faults faults = { 0 };
    const HeroCloth *outfit = &fixture->sim.outfit;
    const int32_t rounds = test_share(200);
    for (int32_t i = 0; i < rounds; i++) {
        const Vec2 move = { rng_unit(&rng) * 2 - 1, rng_unit(&rng) * 2 - 1 };
        wind_set_mean(&fixture->sim.wind,
                      (Vec2){ rng_unit(&rng) * 30 - 15, rng_unit(&rng) * 30 - 15 });
        fixture->input.held[ACT_RUN] = rng_unit(&rng) < 0.6f;
        fixture->input.pressed[ACT_JUMP] = rng_unit(&rng) < 0.3f;
        fixture->input.pressed[ACT_ATTACK] = rng_unit(&rng) < 0.4f;
        fixture->input.pressed[ACT_SHEATHE] = rng_unit(&rng) < 0.1f;
        for (int32_t step = 0; step < 18; step++) {
            dance(fixture, SIM_DT_S, vec2_len(move) < 0.4f ? (Vec2){ 0, 0 } : vec2_norm(move));
            look(fixture, &faults);
        }
        const Vec3 pelvis = vec3_sub(fixture->sim.gait.body.joint[JOINT_PELVIS], outfit->origin);
        float farthest_m = 0;
        for (int32_t node = 0; node < outfit->cloth.node_count; node++) {
            const float away_m = vec3_len(vec3_sub(outfit->cloth.pos[node], pelvis));
            farthest_m = away_m <= farthest_m ? farthest_m : away_m; /* takes a NaN too */
        }
        CHECK(farthest_m < 1.6f);
    }
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_INT(faults.legs_out, 0);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    dance(fixture, 8, (Vec2){ 0, 0 });
    CHECK(fastest_mps(&outfit->cloth) < 0.02f);
}

/* put down somewhere else, she wears it there */
TEST_F(Dancer, it_goes_along_when_she_is_put_elsewhere) {
    dance(fixture, 1, (Vec2){ 1, 0 });
    sim_place_hero(&fixture->sim, (Vec2){ 90, 40 });
    dance(fixture, 1, (Vec2){ 0, 0 });
    const HeroCloth *outfit = &fixture->sim.outfit;
    const Vec3 pelvis = fixture->sim.gait.body.joint[JOINT_PELVIS];
    for (int32_t i = 0; i < outfit->cloth.node_count; i++) {
        CHECK(vec3_len(vec3_sub(hero_cloth_at(outfit, i, 0), pelvis)) < 1.3f);
    }
    CHECK(fastest_mps(&outfit->cloth) < 0.5f);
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

TEST_F(Dancer, the_same_dance_ends_in_the_same_folds) {
    Faults faults = { 0 };
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 2 });
    dance_all(fixture, &faults);
    CHECK_GOLDEN("after_the_dance", hero_cloth_hash(&fixture->sim.outfit));
}

static bool dancer_setup(Dancer *fixture) {
    ground_level(&fixture->sim, 0);
    fixture->input = (Input){ 0 };
    fixture->input.held[ACT_RUN] = true;
    sim_set_hero(&fixture->sim,
                 world_add_entity(&fixture->sim.world, (Vec3){ 60, 50, 0 }, 0.3f, 1.7f));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    return true;
}

static void dancer_teardown(Dancer *fixture) {
    sim_shutdown(&fixture->sim);
}

static void dance(Dancer *dancer, float seconds, Vec2 move) {
    dancer->input.move = move;
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ + 0.5f); i++) {
        sim_step(&dancer->sim, &dancer->input);
        memset(dancer->input.pressed, 0, sizeof dancer->input.pressed);
    }
}

static void dance_all(Dancer *dancer, Faults *faults) {
    static const struct {
        float seconds;
        Vec2 move;
        bool jump;
    } DANCE[] = {
        { 1.5f, { 0, 0 }, false }, { 2, { 1, 0 }, false }, { 1, { 0, 0 }, false },
        { 1, { -1, 0 }, false },   { 1, { 1, 0 }, false }, { 0.6f, { 0, 1 }, false },
        { 1.5f, { 0, -1 }, true }, { 1, { 0, 0 }, true },  { 1.5f, { 0, 0 }, false },
    };
    for (size_t k = 0; k < sizeof DANCE / sizeof DANCE[0]; k++) {
        dancer->input.pressed[ACT_JUMP] = DANCE[k].jump;
        for (int32_t i = 0; i < (int32_t)(DANCE[k].seconds * SIM_HZ); i++) {
            dance(dancer, SIM_DT_S, DANCE[k].move);
            look(dancer, faults);
        }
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

static void look(const Dancer *dancer, Faults *faults) {
    static const struct { /* what each part lies on */
        OutfitPart part;
        uint32_t limbs, trunk; /* a sleeve is held inside its own arm, so not against that */
    } LIES_ON[] = {
        { OUTFIT_TAIL, STUFF_BIT(STUFF_SHIRT), STUFF_BIT(STUFF_SHIRT) },
        { OUTFIT_RIBBON_LEFT, STUFF_BIT(STUFF_HAIR), 0 },
        { OUTFIT_RIBBON_RIGHT, STUFF_BIT(STUFF_HAIR), 0 },
        { OUTFIT_SLEEVE_LEFT, LEGS, STUFF_BIT(STUFF_SHIRT) | LEGS },
        { OUTFIT_SLEEVE_RIGHT, LEGS, STUFF_BIT(STUFF_SHIRT) | LEGS },
        { OUTFIT_SASH_LEFT, LEGS, LEGS },
        { OUTFIT_SASH_RIGHT, LEGS, LEGS },
        { OUTFIT_HAKAMA, LEGS, LEGS },
    };
    const HeroCloth *outfit = &dancer->sim.outfit;
    const Cloth *cloth = &outfit->cloth;
    const BodyPose pose = body_pose_at(&dancer->sim.gait.body, 1);
    for (size_t k = 0; k < sizeof LIES_ON / sizeof LIES_ON[0]; k++) {
        const ClothPiece *piece = &cloth->pieces[LIES_ON[k].part];
        BodySolids solids;
        body_solids_at(&solids, &pose, outfit->origin, LIES_ON[k].limbs);
        const int32_t nodes = piece->cols * piece->rows;
        for (int32_t i = piece->held_rows * piece->cols; i < nodes; i++) {
            const Vec3 at = cloth->pos[piece->first + i];
            faults->inside_m =
                fmaxf(faults->inside_m, depth_in_body(&solids, LIES_ON[k].trunk, at));
        }
    }
    float stretch = 0;
    for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
        const ClothPiece *piece = &cloth->pieces[part];
        if (piece->cols == 1 || piece->closed) {
            stretch = fmaxf(stretch, stretch_down(cloth, piece));
        }
    }
    faults->stretch = fmaxf(faults->stretch, stretch);
    faults->torn += stretch > 0.03f;
    bool is_out = false;
    for (int32_t i = 0; i < SIDE_COUNT * 3; i++) {
        is_out |= leg_is_out(dancer, i % SIDE_COUNT, 2 + i / SIDE_COUNT);
    }
    faults->steps++;
    faults->legs_out += is_out;
}

/* below the skin of its rods and ovals and of the slices of `trunk` */
static float depth_in_body(const BodySolids *solids, uint32_t trunk, Vec3 at) {
    float depth_m = 0;
    for (int32_t i = 0; i < solids->rod_count; i++) {
        const SolidRod *rod = &solids->rods[i];
        const Vec3 along = vec3_sub(rod->b, rod->a), from_a = vec3_sub(at, rod->a);
        const float share = clampf(vec3_dot(from_a, along) / vec3_dot(along, along), 0, 1);
        const float off_m = vec3_len(vec3_sub(from_a, vec3_scale(along, share)));
        depth_m = fmaxf(depth_m, lerpf(rod->radius_a_m, rod->radius_b_m, share) - off_m);
    }
    for (int32_t i = 0; i < solids->oval_count; i++) {
        depth_m = fmaxf(depth_m, depth_in_ball(&solids->ovals[i], at));
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        const BodyStack *stack = &BODY_STACKS[i];
        const BodyAxes *axes = &solids->stack_axes[i];
        const Vec3 off = vec3_sub(at, solids->stack_foot[i]);
        const float up_m = vec3_dot(off, axes->up);
        for (int32_t k = 0; k + 1 < stack->count && (trunk & STUFF_BIT(stack->stuff)); k++) {
            const BodySlice a = stack->slices[k], b = stack->slices[k + 1];
            if (up_m < a.up_m || up_m >= b.up_m) {
                continue;
            }
            const float t = (up_m - a.up_m) / (b.up_m - a.up_m);
            const float fwd_m = vec3_dot(off, axes->fwd) - lerpf(a.fwd_m, b.fwd_m, t);
            const float half_fwd_m = lerpf(a.half_fwd_m, b.half_fwd_m, t);
            const float half_left_m = lerpf(a.half_left_m, b.half_left_m, t);
            const float out = hypotf(fwd_m / half_fwd_m, vec3_dot(off, axes->left) / half_left_m);
            depth_m = fmaxf(depth_m, (1 - out) * fminf(half_fwd_m, half_left_m));
        }
    }
    return depth_m;
}

static float depth_in_ball(const SolidOval *oval, Vec3 at) {
    const Vec3 off = vec3_sub(at, oval->centre);
    const Vec3 ball = { vec3_dot(off, oval->axes.fwd) / oval->half.x,
                        vec3_dot(off, oval->axes.left) / oval->half.y,
                        vec3_dot(off, oval->axes.up) / oval->half.z };
    return (1 - vec3_len(ball)) * fminf(fminf(oval->half.x, oval->half.y), oval->half.z);
}

/* The column that is longest, all its links from row to row together, as a share of their length;
 * 0 if every one is slack. */
static float stretch_down(const Cloth *cloth, const ClothPiece *piece) {
    float now_m[COLS] = { 0 }, open_m[COLS] = { 0 }, most = 0;
    for (int32_t i = 0; i < cloth->link_count; i++) {
        const ClothLink link = cloth->links[i];
        const int32_t end = piece->first + piece->cols * piece->rows;
        if (link.b == link.a + piece->cols && link.a >= piece->first && link.b < end &&
            link.shortest_m > 0 && link.longest_m <= link.shortest_m) {
            const int32_t col = (link.a - piece->first) % piece->cols;
            now_m[col] += vec3_len(vec3_sub(cloth->pos[link.b], cloth->pos[link.a]));
            open_m[col] += link.longest_m;
        }
    }
    for (int32_t col = 0; col < piece->cols; col++) {
        most = fmaxf(most, now_m[col] / open_m[col] - 1);
    }
    return most;
}

/* seen along the leg, the row does not go round it */
static bool leg_is_out(const Dancer *dancer, int32_t side, int32_t row) {
    const HeroCloth *outfit = &dancer->sim.outfit;
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + row * COLS;
    Vec3 up;
    const Vec3 leg = leg_point(&dancer->sim.gait.body, side, 0.225f * (float)row - 0.17f, &up);
    const Vec3 ahead = vec3_norm(vec3_cross(up, (Vec3){ 0.3f, 0.9f, 0.1f }));
    const Vec3 aside = vec3_cross(up, ahead);
    float turned_rad = 0;
    for (int32_t col = 0; col < COLS; col++) {
        Vec2 ends[2];
        for (int32_t k = 0; k < 2; k++) {
            const Vec3 off = vec3_sub(hero_cloth_at(outfit, first + (col + k) % COLS, 1), leg);
            ends[k] = (Vec2){ vec3_dot(off, ahead), vec3_dot(off, aside) };
        }
        turned_rad +=
            atan2f(ends[0].x * ends[1].y - ends[0].y * ends[1].x, vec2_dot(ends[0], ends[1]));
    }
    return fabsf(turned_rad) < PI_F;
}

static Vec3 leg_point(const Skeleton *body, int32_t side, float below_hip_m, Vec3 *up) {
    const int32_t from = (below_hip_m < THIGH_M ? JOINT_HIP : JOINT_KNEE) + side;
    const int32_t to = (below_hip_m < THIGH_M ? JOINT_KNEE : JOINT_ANKLE) + side;
    const float share =
        below_hip_m < THIGH_M ? below_hip_m / THIGH_M : (below_hip_m - THIGH_M) / SHANK_M;
    *up = vec3_norm(vec3_sub(body->joint[from], body->joint[to]));
    return vec3_lerp(body->joint[from], body->joint[to], share);
}

/* the last node of a part, from where she stands */
static Vec3 end_of(const Dancer *dancer, OutfitPart part) {
    const HeroCloth *outfit = &dancer->sim.outfit;
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    return vec3_sub(hero_cloth_at(outfit, piece->first + piece->cols * piece->rows - 1, 1),
                    dancer->sim.world.ents[0].pos);
}

/* of the hakama from side to side: she looks east */
static float half_width(const HeroCloth *outfit, int32_t row) {
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + row * COLS;
    float least = INFINITY, most = -INFINITY;
    for (int32_t i = first; i < first + COLS; i++) {
        least = fminf(least, outfit->cloth.pos[i].y);
        most = fmaxf(most, outfit->cloth.pos[i].y);
    }
    return (most - least) / 2;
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

/* from the lowest node of the hem to the highest */
static float hem_unevenness_m(const HeroCloth *outfit) {
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + 4 * COLS;
    float least = INFINITY, most = -INFINITY;
    for (int32_t i = first; i < first + COLS; i++) {
        least = fminf(least, outfit->cloth.pos[i].z);
        most = fmaxf(most, outfit->cloth.pos[i].z);
    }
    return most - least;
}

static float lowest_above_ground_m(const Dancer *dancer) {
    float least_m = INFINITY;
    for (int32_t i = 0; i < dancer->sim.outfit.cloth.node_count; i++) {
        const Vec3 at = hero_cloth_at(&dancer->sim.outfit, i, 1);
        least_m = fminf(least_m, at.z - terrain_height(&dancer->sim.terrain, at.x, at.y));
    }
    return least_m;
}

static float fastest_mps(const Cloth *cloth) {
    float most = 0;
    for (int32_t i = 0; i < cloth->node_count; i++) {
        most = fmaxf(most, vec3_len(vec3_sub(cloth->pos[i], cloth->prev[i])) * SIM_HZ);
    }
    return most;
}
