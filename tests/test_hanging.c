/* Cloth that hangs: by its weight, in the wind, wet, and round her as she walks through. */
#include <stdlib.h>

#include "check.h"

#include "clock.h"
#include "hanging.h"
#include "scene.h"

#define ROWS 8 /* of a breadth of the curtain */

static const Hanging CURTAIN = {
    .kind = HANGING_CURTAIN, .at = { 50, 60, 2.2f }, .half_m = 1, .open = 1, .seed = 1
};
static const Hanging BANNER = {
    .kind = HANGING_BANNER, .at = { 50, 60, 0 }, .tall_m = 4.2f, .open = 1, .seed = 2
};

typedef struct {
    WindField wind;
    HungCloth hung;
    HangingAir air;
} Yard;

static bool yard_setup(Yard *yard) {
    wind_init(&yard->wind, 7, (Vec2){ 50, 60 }, (Vec2){ 0, 0 });
    wind_set_mean(&yard->wind, (Vec2){ 0, 0 });
    yard->air = (HangingAir){ .wind = &yard->wind };
    return true;
}
static void yard_teardown(Yard *yard) {
    (void)yard;
}
FIXTURE(Yard, yard_setup, yard_teardown)

static void step_n(Yard *yard, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        wind_step(&yard->wind, (Vec2){ 50, 60 }, yard->wind.mean_mps, SIM_DT_S);
        hanging_step(&yard->hung, &yard->air, SIM_DT_S);
    }
}

/* how far the hem of the second breadth is before the rod; the rod lies east and west */
static float hem_out_m(const HungCloth *hung) {
    const ClothPiece *piece = &hung->cloth.pieces[1];
    const int32_t middle = piece->first + (ROWS - 1) * piece->cols + piece->cols / 2;
    return hung->cloth.pos[middle].y + hung->origin.y - hung->what.at.y;
}

TEST_F(Yard, a_curtain_that_is_let_go_comes_to_rest_in_three_swings) {
    hanging_wake(&fixture->hung, &CURTAIN, &fixture->air, 0);
    Cloth *cloth = &fixture->hung.cloth;
    for (int32_t i = 0; i < cloth->node_count; i++) { /* held out by 25 degrees */
        const float down_m = CURTAIN.at.z - fixture->hung.origin.z - cloth->pos[i].z;
        cloth->pos[i].y += down_m * sinf(0.44f);
        cloth->pos[i].z += down_m * (1 - cosf(0.44f));
    }
    float most_m = 0;
    int32_t passes = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ && passes < 6; i++) {
        const float before = hem_out_m(&fixture->hung);
        step_n(fixture, 1);
        passes += (before > 0) != (hem_out_m(&fixture->hung) > 0);
    }
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step_n(fixture, 1);
        most_m = fmaxf(most_m, fabsf(hem_out_m(&fixture->hung)));
    }
    CHECK(passes >= 3);    /* it swings, it is no honey */
    CHECK(most_m < 0.06f); /* 0.48 at first */
}

TEST_F(Yard, wet_cloth_leans_less) {
    float lean_m[2];
    for (int32_t i = 0; i < 2; i++) {
        REQUIRE(yard_setup(fixture));
        wind_set_mean(&fixture->wind, (Vec2){ 0, 5 });
        fixture->air.wet = (float)i;
        hanging_wake(&fixture->hung, &CURTAIN, &fixture->air, 0);
        lean_m[i] = 0;
        for (int32_t k = 0; k < 10 * SIM_HZ; k++) {
            step_n(fixture, 1);
            lean_m[i] += hem_out_m(&fixture->hung) / (10 * SIM_HZ);
        }
    }
    CHECK(lean_m[0] > 0.1f);
    CHECK(lean_m[1] < 0.8f * lean_m[0]);
}

TEST_F(Yard, a_banner_hangs_slack_and_streams_away_from_its_pole) {
    hanging_wake(&fixture->hung, &BANNER, &fixture->air, 6 * SIM_HZ);
    const Cloth *cloth = &fixture->hung.cloth;
    const int32_t low_corner = cloth->node_count - 1;
    CHECK_NEAR(vec2_len(fixture->hung.tip_m), 0, 0.01);
    wind_set_mean(&fixture->wind, (Vec2){ 0, 9 });
    Vec2 mean = { 0, 0 };
    float tip_m = 0;
    step_n(fixture, 5 * SIM_HZ);
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        step_n(fixture, 1);
        const Vec3 out = vec3_sub(cloth->pos[low_corner], cloth->pos[14]);
        mean = vec2_add(mean, (Vec2){ out.x / (10 * SIM_HZ), out.y / (10 * SIM_HZ) });
        tip_m += fixture->hung.tip_m.y / (10 * SIM_HZ);
        REQUIRE(vec3_len(out) < 0.80f); /* it does not stretch: 0.62 wide */
    }
    CHECK(mean.y > 0.3f);
    CHECK(tip_m > 0.02f); /* the pole gives a little */
    CHECK(tip_m < 0.40f);
}

/* level, 0.6 m under the rod, in five steps from one side to the other */
TEST_F(Yard, a_cut_through_a_curtain_lets_its_lower_half_fall) {
    hanging_wake(&fixture->hung, &CURTAIN, &fixture->air, 0);
    for (int32_t i = 0; i < 5; i++) {
        const float x = 48.9f + 0.45f * (float)i;
        const CutSweep sweep = { .from = { { x, 59.5f, 1.6f }, { x, 60.5f, 1.6f } },
                                 .to = { { x + 0.45f, 59.5f, 1.6f }, { x + 0.45f, 60.5f, 1.6f } },
                                 .min = { x, 59.5f, 1.6f },
                                 .max = { x + 0.45f, 60.5f, 1.6f } };
        fixture->air.cut = &sweep;
        step_n(fixture, 1);
    }
    fixture->air.cut = NULL;
    step_n(fixture, 2 * SIM_HZ);
    const Cloth *cloth = &fixture->hung.cloth;
    REQUIRE(cloth->piece_count == 8);
    for (int32_t i = 0; i < cloth->node_count; i++) {
        const float up_m = cloth->pos[i].z + fixture->hung.origin.z;
        CHECK(up_m > 1.5f || up_m < 0.7f);
    }
}

/* the way of scene cloth, in and out */
TEST(she_walks_through_a_curtain_and_it_falls_back) {
    Scene *scene = calloc(1, sizeof *scene);
    REQUIRE(scene);
    const SceneConfig config = { .def = scene_find("cloth"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    REQUIRE(scene_init(scene, &config));
    wind_set_mean(&scene->sim.wind, (Vec2){ 0, 0 });
    Hanging what = CURTAIN;
    what.at = (Vec3){ 62.0f, 66.25f, 2.24f }; /* LANE_CURTAIN */
    HangingAir air = { .wind = &scene->sim.wind, .body = &scene->sim.gait.body };
    HungCloth *hung = malloc(sizeof *hung);
    REQUIRE(hung);
    hanging_wake(hung, &what, &air, 0);
    float fastest_mps = 0, pushed_m = 0, most_apart_m = 0, longest = 0, from_y = 99, to_y = 0;
    for (int32_t i = 0; i < 17 * SIM_HZ; i++) {
        Input in;
        scene_script(scene, &in);
        scene_step(scene, &in);
        hanging_step(hung, &air, SIM_DT_S);
        const Cloth *cloth = &hung->cloth;
        const ClothPiece *left = &cloth->pieces[1], *right = &cloth->pieces[2];
        pushed_m = fmaxf(pushed_m, fabsf(hem_out_m(hung)));
        for (int32_t row = 1; row < ROWS; row++) { /* the gap between the middle breadths */
            most_apart_m =
                fmaxf(most_apart_m,
                      vec3_len(vec3_sub(cloth->pos[right->first + row * right->cols],
                                        cloth->pos[left->first + (row + 1) * left->cols - 1])));
        }
        for (int32_t k = 0; k < cloth->node_count; k++) {
            fastest_mps = fmaxf(fastest_mps, vec3_len(cloth->vel_mps[k]));
        }
        for (int32_t k = 0; k < cloth->link_count; k++) {
            const ClothLink link = cloth->links[k];
            if (link.longest_m < INFINITY) {
                longest = fmaxf(longest,
                                vec3_len(vec3_sub(cloth->pos[link.a], cloth->pos[link.b])) /
                                    link.longest_m);
            }
        }
        from_y = fminf(from_y, scene->sim.gait.body.joint[JOINT_PELVIS].y);
        to_y = fmaxf(to_y, scene->sim.gait.body.joint[JOINT_PELVIS].y);
    }
    CHECK(from_y < 65.4f && to_y > 66.4f); /* she did go through */
    CHECK(pushed_m > 0.25f);
    CHECK(most_apart_m > 0.15f);
    CHECK(longest < 1.35f);
    CHECK(fastest_mps < 9); /* it slides off her, it is not shot off */
    CHECK(fabsf(hem_out_m(hung)) < 0.05f);
    free(hung);
    scene_shutdown(scene);
    free(scene);
}

TEST(what_hangs_in_the_village_keeps_out_of_the_houses) {
    Scene *scene = calloc(1, sizeof *scene);
    REQUIRE(scene);
    const SceneConfig config = { .def = scene_find("island"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    REQUIRE(scene_init(scene, &config));
    const Village *village = &scene->sim.village;
    int32_t kinds[HANGING_KINDS] = { 0 };
    for (int32_t i = 0; i < village->hanging_count; i++) {
        const Hanging *what = &village->hangings[i];
        kinds[what->kind]++;
        for (int32_t h = 0; h < village->house_count; h++) {
            CHECK(plot_gap(&village->houses[h].walls, (Vec2){ what->at.x, what->at.y }) > 0.3f);
        }
    }
    CHECK(kinds[HANGING_CURTAIN] >= 3);
    CHECK(kinds[HANGING_BANNER] >= 8);
    CHECK_INT(kinds[HANGING_TENT], 1);
    CHECK(kinds[HANGING_WASHING] >= 1);
    CHECK_INT(kinds[HANGING_ROPE], village->has_torii);
    scene_shutdown(scene);
    free(scene);
}
