#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "clock.h"
#include "scene.h"
#include "skim_flight.h"

#define RAD (PI_F / 180)
#define HAND_M 0.7f
#define TURNS(per_s) (TAU_F * (per_s))
#define LEAPS_MAX 40

typedef struct {
    float x_m[LEAPS_MAX], at_s[LEAPS_MAX];
    int32_t leaps;
    float side; /* how far it leans aside after the first touch */
    bool sank, gained;
} Way;

static const StoneShape FLAT = { 0.045f, 0.016f, 0.18f };

/* over still water, the way going east */
static Way fly(const StoneShape *shape, Vec3 vel, float attack_deg, float turns_per_s) {
    Way way = { 0 };
    SkimFlight f = skim_begin(shape, (Vec3){ 0, 0, HAND_M }, vel);
    skim_set_attitude(&f, attack_deg * RAD, 0, TURNS(turns_per_s));
    for (int32_t i = 0; i < 20 * SIM_HZ && !way.sank && way.leaps < LEAPS_MAX; i++) {
        const SkimEvent event = skim_step(&f, 0, SIM_DT_S);
        way.sank = event == SKIM_SANK;
        if (event == SKIM_TOUCHED) {
            way.side = way.leaps == 0 ? fabsf(f.up.y) : way.side;
            way.x_m[way.leaps] = f.at.x;
            way.at_s[way.leaps++] = (float)i * SIM_DT_S;
            /* the water takes; what falls within the step after it is little */
            way.gained |= vec3_len(f.vel) > vec3_len(f.came_in) + 0.02f;
        }
    }
    return way;
}

static Vec3 thrown(float speed_mps, float rise_deg) {
    return (Vec3){ speed_mps * cosf(rise_deg * RAD), 0, speed_mps * sinf(rise_deg * RAD) };
}

TEST(a_good_throw_leaps_often_and_ever_shorter) {
    const Way way = fly(&FLAT, thrown(14, -3), 18, 13);
    CHECK(way.leaps >= 6);
    CHECK(way.sank);
    CHECK(!way.gained);
    /* the second half of the leaps is over in less way and less time than the first */
    const int32_t half = way.leaps / 2, last = way.leaps - 1;
    CHECK(way.x_m[last] - way.x_m[half] < 0.6f * (way.x_m[half] - way.x_m[0]));
    CHECK(way.at_s[last] - way.at_s[half] < way.at_s[half] - way.at_s[0]);
}

TEST(slow_steep_and_round_ones_plunge) {
    const StoneShape ball = stone_shape(0.045f, 0.088f);
    CHECK_INT(fly(&FLAT, thrown(3, -3), 18, 13).leaps, 0);
    CHECK_INT(fly(&FLAT, thrown(12, 45), 18, 13).leaps, 0);
    CHECK_INT(fly(&FLAT, thrown(12, -3), 80, 13).leaps, 0);
    CHECK_INT(fly(&ball, thrown(12, -3), 18, 13).leaps, 0);
}

TEST(spin_keeps_it_level) {
    CHECK(fly(&FLAT, thrown(12, -3), 18, 13).side < 0.15f);
    CHECK(fly(&FLAT, thrown(12, -3), 18, 13).leaps > fly(&FLAT, thrown(12, -3), 18, 0).leaps);
}

/* Clanet, Hersen and Bocquet (Nature 427, 2004): discs of aluminium need the least speed to leap
 * when they are tilted by about 20 degrees */
TEST(least_speed_is_needed_at_some_20_degrees) {
    const StoneShape disc = { 0.025f, 0.00275f, 0.0146f };
    float least_mps = 99, best_deg = 0;
    for (float tilt = 5; tilt <= 50; tilt += 5) {
        float mps = 1;
        for (bool leaps = false; !leaps && mps < 12; mps += 0.05f) {
            SkimFlight f = skim_begin(&disc, (Vec3){ 0, 0, 0.02f }, thrown(mps, -25));
            skim_set_attitude(&f, tilt * RAD, 0, TURNS(65));
            for (int32_t i = 0; i < SIM_HZ && !leaps && f.at.z > -0.02f; i++) {
                leaps = skim_step(&f, 0, SIM_DT_S) == SKIM_TOUCHED && f.vel.z > 0;
            }
        }
        if (mps < least_mps) {
            least_mps = mps;
            best_deg = tilt;
        }
    }
    CHECK_NEAR(best_deg, 20, 5);
    CHECK_NEAR(least_mps, 2.5, 0.6);
}

typedef struct {
    Scene scene;
    float hand_mps; /* the fastest */
} Pond;

static bool pond_setup(Pond *pond) {
    const SceneConfig config = {
        .def = scene_find("skim"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 8
    };
    pond->hand_mps = 0;
    return scene_init(&pond->scene, &config);
}
static void pond_teardown(Pond *pond) {
    scene_shutdown(&pond->scene);
}
FIXTURE(Pond, pond_setup, pond_teardown)

static void run(Pond *pond, Input in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        const Vec3 was = skim_pose_hand(&pond->scene.sim.gait.body, 1);
        scene_step(&pond->scene, &in);
        const Vec3 by = vec3_sub(skim_pose_hand(&pond->scene.sim.gait.body, 1), was);
        pond->hand_mps = fmaxf(pond->hand_mps, vec3_len(by) * SIM_HZ);
        in.pressed[ACT_THROW] = in.pressed[ACT_INTERACT] = false;
    }
}

static void press_for(Pond *pond, int32_t steps) {
    Input in = input_neutral();
    in.aim = (Vec2){ 0, 1 }; /* up the picture: over the water */
    in.held[ACT_THROW] = in.pressed[ACT_THROW] = true;
    run(pond, in, steps);
    pond->hand_mps = 0;
    in.held[ACT_THROW] = in.pressed[ACT_THROW] = false;
    in.released[ACT_THROW] = true;
    run(pond, in, 1);
    in.released[ACT_THROW] = false;
    run(pond, in, 8 * SIM_HZ);
}

static bool takes_a_stone(Pond *pond, StoneShape shape) {
    Skim *skim = &pond->scene.sim.skim;
    Input in = input_neutral();
    run(pond, in, 2);
    in.pressed[ACT_INTERACT] = true;
    run(pond, in, 5 * SIM_HZ);
    if (skim->has_stone) {
        printf("took one of %.3f m, %.3f thick\n", (double)skim->wanted.shape.radius_m,
               (double)skim->wanted.shape.thick_m);
    }
    skim->wanted.shape = shape;
    return skim->has_stone;
}

TEST_F(Pond, she_picks_one_up_and_skips_it) {
    const Skim *skim = &fixture->scene.sim.skim;
    CHECK(takes_a_stone(fixture, FLAT));
    const int32_t bodies = fixture->scene.sim.stones.thrown;
    press_for(fixture, 54);
    CHECK(skim->touched >= 6);
    CHECK(!skim->has_stone && !skim->flies);
    CHECK_INT(fixture->scene.sim.stones.thrown,
              bodies); /* it sank, and none of the old ones flew */
    printf("touched %u times, hand %.1f m/s\n", skim->touched, (double)fixture->hand_mps);
    CHECK_NEAR(fixture->hand_mps, 14, 4); /* the arm is as fast as the stone that leaves it */
}

TEST_F(Pond, a_short_press_is_a_toss_that_plunges) {
    const Skim *skim = &fixture->scene.sim.skim;
    CHECK(takes_a_stone(fixture, FLAT));
    press_for(fixture, 6);
    CHECK_INT((int32_t)skim->touched, 1);
    CHECK(skim->touches[0].sank);
}
