/* What the 3D picture shows of a blow: letters that stay where the blade was, and one mark on each
 * thing it met. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "lane_set.h"
#include "look_scene.h"
#include "physics_constants.h"
#include "scene.h"

#define POST_EAST_M 1.0f /* of the start, in scene slash */
#define SETTLE_STEPS 40
#define DRAW_CUT_STEPS 75
#define SAME_PLACE_M 1e-3f
#define CUT_AGAIN_STEPS 85
#define TURN_STEPS 30
#define ARC_GONE_STEPS 18 /* after the hit; the mark is still there */
#define ON_FACE_M 0.035f  /* 15 mm off it, and the middle of a letter between two places */

typedef struct {
    Scene scene;
    LookScene look;
    BlowLetter before[BLOW_LETTERS];
    Vec3 before_origin;
    int32_t before_count;
} Yard;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void step(Yard *yard, bool attack);
static void idle(Yard *yard, int32_t steps);
static void turn_her(Yard *yard, Vec2 to);
static void look_at(Yard *yard, float alpha);
static void remember(Yard *yard);
static int32_t still_there(const Yard *yard);
static int32_t fresh_letters(const Yard *yard);
static bool is_of_mark(const BlowLetter *letter);
static bool is_band(const Yard *yard);
static float least_row_apart(const Yard *yard);
static int32_t kind_count(const Yard *yard, float kind);
static Vec3 splinter_at(const Yard *yard);
static int32_t marks_on_faces(const Yard *yard);
static float off_faces_m(const LookSet *set, Vec3 at);
static float off_triangle_m(Vec3 at, Vec3 a, Vec3 b, Vec3 c);
static float off_edge_m(Vec3 at, Vec3 a, Vec3 b);

FIXTURE(Yard, yard_setup, yard_teardown)

TEST_F(Yard, who_stands_or_goes_leaves_no_letters) {
    Input in = input_neutral();
    in.move = (Vec2){ 0, -1 };
    for (int32_t i = 0; i < SETTLE_STEPS; i++) {
        scene_step(&fixture->scene, &in);
        look_at(fixture, 0.5f);
        CHECK_INT(fixture->look.blow.letter_count, 0);
    }
}

TEST_F(Yard, letters_of_the_arc_stay_where_the_blade_was) {
    int32_t most = 0;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS; i++) {
        look_at(fixture, 0.5f);
        remember(fixture);
        most = fixture->before_count > most ? fixture->before_count : most;
        const int32_t fresh = fresh_letters(fixture);
        step(fixture, false);
        look_at(fixture, 0.5f);
        CHECK(still_there(fixture) >= fresh);
    }
    CHECK(most > 40); /* there was an arc, though the post cuts it short */
    CHECK(most < BLOW_LETTERS);
    CHECK_INT(fixture->look.blow.letter_count, 0); /* and it is gone */
}

TEST_F(Yard, no_letter_is_ahead_of_the_blade) {
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS; i++) {
        look_at(fixture, 1);
        const int32_t whole = fixture->look.blow.letter_count;
        const SwordSweep *sweep = &fixture->scene.sim.sword.sweep;
        look_at(fixture, 0.25f);
        if (sweep->cutting && sweep->tip_mps > 20) {
            CHECK(fixture->look.blow.letter_count < whole);
        }
        step(fixture, false);
    }
}

TEST_F(Yard, struck_post_gets_one_stroke_where_it_was_hit) {
    const Vec3 start = fixture->scene.sim.world.ents[fixture->scene.marker].pos;
    const Blow *blow = &fixture->scene.blow;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && blow->mark_count == 0; i++) {
        step(fixture, false);
    }
    REQUIRE(blow->mark_count == 1);
    const BlowMark *mark = &blow->marks[0];
    CHECK_NEAR(mark->middle.x, start.x + POST_EAST_M, 1e-3f);
    CHECK_NEAR(mark->middle.y, start.y, 1e-3f);
    CHECK(mark->middle.z > start.z + 0.8f && mark->middle.z < start.z + 1.9f);
    CHECK(vec3_len(mark->right) > 0.08f && vec3_len(mark->right) < 0.12f); /* a post of 16 cm */
    CHECK_NEAR(mark->to_rad - mark->from_rad, 2.4f, 1e-3f); /* the side that was hit, no ring */
    const float hit_rad = 0.5f * (mark->from_rad + mark->to_rad);
    CHECK_NEAR(cosf(hit_rad), vec3_norm(vec3_sub(mark->hit, mark->middle)).x, 0.05f);
    idle(fixture, 10);
    CHECK_INT(blow->mark_count, 1); /* the blade sticks in it for a while, that is one blow */
    look_at(fixture, 1);
    CHECK(fixture->look.blow.letter_count > 4);
    idle(fixture, 30);
    look_at(fixture, 1);
    CHECK_INT(fixture->look.blow.letter_count, 0);
}

/* the edge meets a thing in several steps on its way through */
TEST_F(Yard, one_thing_met_in_many_steps_is_one_mark) {
    Blow *blow = &fixture->scene.blow;
    HeroSword *sword = &fixture->scene.sim.sword;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && blow->mark_count == 0; i++) {
        step(fixture, false);
    }
    REQUIRE(blow->mark_count == 1);
    for (int32_t i = 0; i < 5; i++) {
        sword->steps_since_strike = 0;
        blow_step(blow, &fixture->scene.sim);
    }
    CHECK_INT(blow->mark_count, 1);
    sword->last_strike.kind = STRIKE_THROUGH;
    for (int32_t i = 0; i < 10; i++) {
        sword->steps_since_strike = i == 9 ? 0 : 1;
        blow_step(blow, &fixture->scene.sim);
    }
    REQUIRE(blow->mark_count == 2); /* a later blow is another */
    CHECK_NEAR(blow->marks[1].to_rad - blow->marks[1].from_rad, TAU_F, 1e-3f); /* cut through */
}

/* the lantern is a round post to the sim, and slimmer in the picture where its fire burns */
TEST(mark_lies_on_the_stone_that_is_seen) {
    static Yard lane;
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&lane.scene, &config));
    REQUIRE(look_scene_init(&lane.look));
    const Vec2 at = LANE_AT_M;
    const Vec2 lantern = { at.x + LANE_LANTERN_M.x, at.y + LANE_LANTERN_M.y };
    sim_place_hero(&lane.scene.sim, (Vec2){ lantern.x - 1.1f, lantern.y });
    idle(&lane, SETTLE_STEPS);
    step(&lane, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && lane.scene.blow.mark_count == 0; i++) {
        step(&lane, false);
    }
    REQUIRE(lane.scene.blow.mark_count == 1);
    const BlowMark *mark = &lane.scene.blow.marks[0];
    CHECK_NEAR(hypotf(mark->hit.x - lantern.x, mark->hit.y - lantern.y), 0.3f, 0.02f);
    idle(&lane, 6);
    look_at(&lane, 1);
    int32_t count = 0;
    for (int32_t i = 0; i < lane.look.blow.letter_count; i++) {
        const BlowLetter *letter = &lane.look.blow.letters[i];
        if (letter->white == 1 && letter->glyph >= 0) {
            const Vec3 pos = vec3_add(letter->pos, lane.look.origin);
            const float off_m = hypotf(pos.x - lantern.x, pos.y - lantern.y);
            CHECK(off_m > 0.1f && off_m < 0.29f);
            CHECK(pos.x < lantern.x + 0.1f); /* her side */
            count++;
        }
    }
    CHECK(count >= 3);
    yard_teardown(&lane);
}

/* The doors from the boards of the veranda, the end of the house, and the pine, which leans out of
 * its post: the mark is on the doors and on the bark. Three cuts at each. */
TEST(mark_lies_on_a_face_or_is_left_out) {
    const struct {
        Vec2 from_m, looks; /* of LANE_AT_M */
    } cases[] = { { { 0, 1.1f + LANE_DECK_M }, { 0, 1 } },
                  { { 2.5f, 4.0f }, { -1, 0 } },
                  { { 4.7f, 1.4f }, { 0, -1 } },
                  { { 3.6f, 0.3f }, { 1, 0 } },
                  { { -7.7f, 2.5f }, { -1, 0 } } };
    static Yard lane;
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        REQUIRE(scene_init(&lane.scene, &config));
        REQUIRE(look_scene_init(&lane.look));
        const Vec2 at = LANE_AT_M;
        turn_her(&lane, cases[k].looks);
        sim_place_hero(&lane.scene.sim, vec2_add(at, cases[k].from_m));
        int32_t seen = 0;
        Input in = input_neutral();
        for (int32_t i = 0; i < SETTLE_STEPS + 3 * CUT_AGAIN_STEPS; i++) {
            const bool attack = i >= SETTLE_STEPS && (i - SETTLE_STEPS) % CUT_AGAIN_STEPS == 0;
            in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = attack;
            scene_step(&lane.scene, &in);
            const Blow *blow = &lane.scene.blow;
            const int32_t last = (blow->next_mark + BLOW_MARKS - 1) % BLOW_MARKS;
            if (blow->mark_count > 0 && blow->marks[last].age == ARC_GONE_STEPS) {
                look_at(&lane, 1);
                seen += marks_on_faces(&lane);
            }
        }
        CHECK(lane.scene.blow.mark_count > 0);
        CHECK(seen >= 3);
        yard_teardown(&lane);
    }
}

TEST(mark_without_a_face_near_is_sparks_alone) {
    static Yard lane;
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&lane.scene, &config));
    REQUIRE(look_scene_init(&lane.look));
    const Vec2 at = LANE_AT_M;
    sim_place_hero(&lane.scene.sim,
                   (Vec2){ at.x + LANE_LANTERN_M.x - 1.1f, at.y + LANE_LANTERN_M.y });
    idle(&lane, SETTLE_STEPS);
    look_at(&lane, 1);
    lane.look.set.at.z += 50; /* all of the scenery is elsewhere */
    step(&lane, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && lane.scene.blow.mark_count == 0; i++) {
        step(&lane, false);
    }
    REQUIRE(lane.scene.blow.mark_count == 1);
    idle(&lane, ARC_GONE_STEPS);
    look_at(&lane, 1);
    CHECK_INT(marks_on_faces(&lane), 0);
    CHECK(kind_count(&lane, BLOW_SPARK) >= 4);
    yard_teardown(&lane);
}

TEST_F(Yard, cut_through_the_air_marks_nothing) {
    sim_place_hero(&fixture->scene.sim, (Vec2){ 56, 49 });
    idle(fixture, SETTLE_STEPS);
    step(fixture, true);
    int32_t most = 0;
    for (int32_t i = 0; i < DRAW_CUT_STEPS; i++) {
        step(fixture, false);
        look_at(fixture, 1);
        const int32_t count = fixture->look.blow.letter_count;
        most = count > most ? count : most;
    }
    CHECK(most > 100);
    CHECK_INT(fixture->scene.blow.mark_count, 0);
    CHECK_INT(fixture->scene.blow.breath_steps, 0); /* grass and air: the arc and nothing else */
}

TEST_F(Yard, band_seen_along_the_blade_is_no_thread) {
    const float yaw = fixture->scene.orbit.yaw_rad;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && !is_band(fixture); i++) {
        step(fixture, false);
        look_at(fixture, 1);
    }
    REQUIRE(is_band(fixture));
    for (int32_t way = 0; way < 12; way++) { /* from all sides, and as flat as the camera goes */
        fixture->scene.orbit.yaw_rad = yaw + (float)way * 0.52f;
        look_at(fixture, 1);
        CHECK(least_row_apart(fixture) > 0.5f * 0.75f); /* of a letter's height, as they are seen */
    }
}

TEST_F(Yard, sparks_fly_off_and_fall) {
    const Blow *blow = &fixture->scene.blow;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && blow->mark_count == 0; i++) {
        step(fixture, false);
    }
    REQUIRE(blow->mark_count == 1);
    CHECK(blow->marks[0].is_wood);
    idle(fixture, 2);
    look_at(fixture, 1);
    const int32_t count = kind_count(fixture, BLOW_SPLINTER);
    CHECK(count >= 4 && count <= 10);
    CHECK_INT(kind_count(fixture, BLOW_SPARK), 0);
    const Vec3 a = splinter_at(fixture);
    idle(fixture, 6);
    look_at(fixture, 1);
    const Vec3 b = splinter_at(fixture);
    idle(fixture, 6);
    look_at(fixture, 1);
    const Vec3 c = splinter_at(fixture);
    const float t = 6 * SIM_DT_S; /* the second difference of a throw is g t^2, sideways nothing */
    CHECK_NEAR(a.z - 2 * b.z + c.z, -GRAVITY_MPS2 * t * t, 2e-3f);
    CHECK_NEAR(a.x - 2 * b.x + c.x, 0, 2e-3f);
    CHECK(vec3_len(vec3_sub(b, a)) > 0.1f);
    idle(fixture, 12);
    look_at(fixture, 1);
    CHECK_INT(kind_count(fixture, BLOW_SPLINTER), 0);
}

TEST_F(Yard, hard_blow_holds_the_breath_and_lets_go) {
    Blow *blow = &fixture->scene.blow;
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && blow->breath_steps == 0; i++) {
        CHECK_NEAR(blow_dim(blow, 1), 0, 0);
        CHECK_NEAR(blow_pace(blow), 1, 0);
        step(fixture, false);
    }
    REQUIRE(blow->breath_steps == 1);
    float dimmest = 0, before = blow_dim(blow, 0), slowest = blow_pace(blow), real_s = 0;
    CHECK_NEAR(before, 0, 0);
    int32_t slow_steps = 0;
    for (int32_t i = 0; i < 60; i++) {
        const float dim = blow_dim(blow, 1), pace = blow_pace(blow);
        CHECK(fabsf(dim - before) < 0.06f); /* never a flash */
        slow_steps += pace < 1;
        real_s += pace < 1 ? SIM_DT_S / pace : 0;
        slowest = fminf(slowest, pace);
        dimmest = fmaxf(dimmest, dim);
        before = dim;
        step(fixture, false);
    }
    CHECK_NEAR(dimmest, 0.65f, 1e-3f); /* 0.35 of the light is left */
    CHECK_NEAR(slowest, 0.4f, 1e-3f);
    CHECK(real_s > 0.2f && real_s < 0.35f);
    CHECK(slow_steps > 0);
    CHECK_NEAR(blow_dim(blow, 1), 0, 0);
    CHECK_NEAR(blow_pace(blow), 1, 0);
}

/* 50 to 60 J from where one stands to cut, 1 J where only the point brushes the stone */
TEST(plain_cut_at_the_lantern_holds_the_breath_and_a_graze_does_not) {
    const struct {
        float from_m; /* of the lantern's middle */
        bool holds;
    } cases[] = { { 0.9f, true }, { 1.1f, true }, { 1.3f, true }, { 1.6f, false } };
    for (int32_t i = 0; i < 4; i++) {
        static Scene lane;
        const SceneConfig config = { .def = scene_find("lane"),
                                     .sim = { .seed = 7 },
                                     .view = VIEW_WORLD,
                                     .cells_per_metre = 16 };
        REQUIRE(scene_init(&lane, &config));
        const Vec2 at = LANE_AT_M;
        sim_place_hero(&lane.sim, (Vec2){ at.x + LANE_LANTERN_M.x - cases[i].from_m,
                                          at.y + LANE_LANTERN_M.y });
        bool touched = false, held = false;
        for (int32_t k = 0; k < SETTLE_STEPS + DRAW_CUT_STEPS; k++) {
            Input in = input_neutral();
            in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = k == SETTLE_STEPS;
            scene_step(&lane, &in);
            touched = touched || lane.sim.sword.steps_since_strike == 0;
            held = held || lane.blow.breath_steps > 0;
        }
        CHECK(touched);
        CHECK_INT(held, cases[i].holds);
        scene_shutdown(&lane);
    }
}

TEST_F(Yard, breath_is_held_once_in_a_second_and_a_half) {
    Blow *blow = &fixture->scene.blow;
    HeroSword *sword = &fixture->scene.sim.sword;
    int32_t began[4] = { 0 }, count = 0;
    for (int32_t i = 0; i < 200; i++) { /* a hard blow in every step */
        sword->steps_since_strike = 0;
        sword->last_strike.kind = STRIKE_THROUGH;
        sword->last_strike.energy_j = 40;
        blow_step(blow, &fixture->scene.sim);
        if (blow->breath_steps == 1 && count < 4) {
            began[count++] = i;
        }
    }
    REQUIRE(count >= 2);
    CHECK_INT(began[0], 0);
    CHECK_INT(began[1], 90);
    blow->breath_steps = 0;
    sword->last_strike.energy_j = 5; /* a twig */
    blow_step(blow, &fixture->scene.sim);
    CHECK_INT(blow->breath_steps, 0);
}

TEST_F(Yard, arc_is_of_the_cut_alone) {
    HeroSword *sword = &fixture->scene.sim.sword;
    sim_place_hero(&fixture->scene.sim, (Vec2){ 56, 49 });
    idle(fixture, SETTLE_STEPS);
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && !is_band(fixture); i++) {
        step(fixture, false);
        look_at(fixture, 1);
    }
    REQUIRE(fixture->look.blow.letter_count > 40);
    memset(sword->trail_cuts, 0, sizeof sword->trail_cuts); /* as fast, but she only raises it */
    look_at(fixture, 1);
    CHECK_INT(fixture->look.blow.letter_count, 0);
}

TEST_F(Yard, line_on_a_wall_lies_on_the_wall) {
    Scene *scene = &fixture->scene;
    const Vec3 start = sim_hero_motion(&scene->sim).pos;
    const float wall_m = start.x + 7.15f - 0.2f; /* the block of scene slash, its near side */
    sim_place_hero(&scene->sim, (Vec2){ wall_m - 1, start.y });
    idle(fixture, SETTLE_STEPS);
    step(fixture, true);
    for (int32_t i = 0; i < DRAW_CUT_STEPS && scene->blow.mark_count == 0; i++) {
        step(fixture, false);
    }
    REQUIRE(scene->blow.mark_count == 1);
    CHECK(scene->blow.marks[0].is_line);
    idle(fixture, ARC_GONE_STEPS);
    look_at(fixture, 1);
    int32_t count = 0;
    for (int32_t i = 0; i < fixture->look.blow.letter_count; i++) {
        const BlowLetter *letter = &fixture->look.blow.letters[i];
        if (letter->white == 1) {
            CHECK_NEAR(letter->pos.x + fixture->look.origin.x, wall_m, 0.02f);
            count++;
        }
    }
    CHECK(count >= 3);
}

TEST_F(Yard, ninth_mark_takes_the_place_of_the_oldest) {
    Blow *blow = &fixture->scene.blow;
    HeroSword *sword = &fixture->scene.sim.sword;
    sword->last_strike = (BladeStrike){ .kind = STRIKE_THROWN,
                                        .energy_j = 40,
                                        .collider = COLLIDER_NONE,
                                        .body = BODY_NONE,
                                        .normal = { 1, 0, 0 } };
    for (int32_t i = 0; i <= BLOW_MARKS; i++) {
        sword->steps_since_strike = 0;
        blow_step(blow, &fixture->scene.sim);
        CHECK_INT(blow->mark_count, i < BLOW_MARKS ? i + 1 : BLOW_MARKS);
    }
    CHECK_INT(blow->next_mark, 1);
    CHECK_INT(blow->marks[0].age, 0);
    CHECK_INT(blow->marks[1].age, BLOW_MARKS - 1);
}

TEST_F(Yard, letters_stop_when_the_list_is_full) {
    Blow *blow = &fixture->scene.blow;
    for (int32_t i = 0; i < BLOW_MARKS; i++) {
        blow->marks[i] = (BlowMark){
            .right = { 30, 0, 0 }, .ahead = { 0, 30, 0 }, .to_rad = TAU_F, .strength = 1, .age = 6
        };
    }
    blow->mark_count = BLOW_MARKS;
    look_at(fixture, 1);
    CHECK_INT(fixture->look.blow.letter_count, BLOW_LETTERS);
}

TEST_F(Yard, stone_that_flies_off_leaves_sparks_alone) {
    Blow *blow = &fixture->scene.blow;
    HeroSword *sword = &fixture->scene.sim.sword;
    sword->last_strike = (BladeStrike){
        .kind = STRIKE_KNOCKED, .energy_j = 40, .collider = COLLIDER_NONE, .normal = { 1, 0, 0 }
    }; /* any body */
    sword->steps_since_strike = 0;
    blow_step(blow, &fixture->scene.sim);
    REQUIRE(blow->mark_count == 1);
    blow->marks[0].age = 6;
    look_at(fixture, 1);
    CHECK(kind_count(fixture, BLOW_SPARK) >= 4);
    CHECK_INT(kind_count(fixture, 1), 0);
}

TEST_F(Yard, dimming_can_be_switched_off) {
    fixture->scene.blow.breath_steps = 25;
    look_at(fixture, 1);
    CHECK(fixture->look.blow.dim > 0.6f);
    look_blow_collect(&fixture->look, &fixture->scene.blow, &fixture->scene.sim, false);
    CHECK_NEAR(fixture->look.blow.dim, 0, 0);
}

static bool yard_setup(Yard *fixture) {
    const SceneConfig config = {
        .def = scene_find("slash"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look)) {
        return false;
    }
    idle(fixture, SETTLE_STEPS);
    return true;
}

static void yard_teardown(Yard *fixture) {
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

static void step(Yard *yard, bool attack) {
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = attack;
    scene_step(&yard->scene, &in);
}

static void idle(Yard *yard, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        step(yard, false);
    }
}

/* a few steps that way; keys go by the camera */
static void turn_her(Yard *yard, Vec2 to) {
    const float yaw_rad = yard->scene.orbit.yaw_rad;
    Input in = input_neutral();
    in.move = (Vec2){ to.x * sinf(yaw_rad) - to.y * cosf(yaw_rad),
                      to.x * cosf(yaw_rad) + to.y * sinf(yaw_rad) };
    for (int32_t i = 0; i < TURN_STEPS; i++) {
        scene_step(&yard->scene, &in);
    }
}

static void look_at(Yard *yard, float alpha) {
    const LookFrom from = {
        &yard->scene.sim, &yard->scene.orbit,    &yard->scene.eye, NIGHT_DARK, alpha,
        16 / 9.0f,        yard->scene.def->dress
    };
    look_scene_collect(&yard->look, &from);
    look_blow_collect(&yard->look, &yard->scene.blow, &yard->scene.sim, true);
}

static void remember(Yard *yard) {
    yard->before_count = yard->look.blow.letter_count;
    yard->before_origin = yard->look.origin;
    memcpy(yard->before, yard->look.blow.letters, sizeof yard->before);
}

/* those that cannot have gone out within a step; the letters of marks turn with the camera */
static int32_t fresh_letters(const Yard *yard) {
    int32_t fresh = 0;
    for (int32_t i = 0; i < yard->before_count; i++) {
        fresh += yard->before[i].light > 0.15f && yard->before[i].glyph >= 0 &&
                 !is_of_mark(&yard->before[i]);
    }
    return fresh;
}

static int32_t still_there(const Yard *yard) {
    int32_t found = 0;
    for (int32_t i = 0; i < yard->before_count; i++) {
        const BlowLetter *old = &yard->before[i];
        const Vec3 at = vec3_add(old->pos, vec3_sub(yard->before_origin, yard->look.origin));
        bool is_there = false;
        for (int32_t k = 0; k < yard->look.blow.letter_count && !is_there; k++) {
            const BlowLetter *now = &yard->look.blow.letters[k];
            is_there = now->glyph == old->glyph && vec3_len(vec3_sub(now->pos, at)) < SAME_PLACE_M;
        }
        found += is_there && old->light > 0.15f && old->glyph >= 0 && !is_of_mark(old);
    }
    return found;
}

/* of a ring or a line, or what flew off: the arc is never quite white */
static bool is_of_mark(const BlowLetter *letter) {
    return letter->white >= 1;
}

/* several rows one after the other: the newest column at full speed */
static bool is_band(const Yard *yard) {
    const LookBlow *blow = &yard->look.blow;
    int32_t bright = 0;
    for (int32_t i = 0; i < blow->letter_count; i++) {
        bright += blow->letters[i].white > 0.4f && !is_of_mark(&blow->letters[i]);
    }
    return bright > 20;
}

/* how far apart two neighbours in a column are to the eye, in letter heights: the least of all */
static float least_row_apart(const Yard *yard) {
    const LookBlow *blow = &yard->look.blow;
    float least = 1e9f;
    for (int32_t i = 1; i < blow->letter_count; i++) {
        const BlowLetter *a = &blow->letters[i - 1], *b = &blow->letters[i];
        const bool is_column = vec3_len(vec3_sub(a->over, b->over)) < 1e-6f;
        if (is_column && a->glyph >= 0 && b->glyph >= 0 && !is_of_mark(a) && !is_of_mark(b)) {
            const float high_m = 2 * vec3_len(a->over);
            const float apart_m = fabsf(vec3_dot(vec3_sub(b->pos, a->pos), a->over)) / (high_m / 2);
            least = fminf(least, apart_m / high_m);
        }
    }
    return least;
}

static int32_t kind_count(const Yard *yard, float kind) {
    int32_t count = 0;
    for (int32_t i = 0; i < yard->look.blow.letter_count; i++) {
        count += yard->look.blow.letters[i].white == kind;
    }
    return count;
}

/* the first of them, in the world */
static Vec3 splinter_at(const Yard *yard) {
    for (int32_t i = 0; i < yard->look.blow.letter_count; i++) {
        if (yard->look.blow.letters[i].white == BLOW_SPLINTER) {
            return vec3_add(yard->look.blow.letters[i].pos, yard->look.origin);
        }
    }
    return (Vec3){ 0, 0, 0 };
}

/* counts the letters of strokes, not sparks, when the arc is gone; each one has to lie on a face of
 * the scenery */
static int32_t marks_on_faces(const Yard *yard) {
    int32_t count = 0;
    for (int32_t i = 0; i < yard->look.blow.letter_count; i++) {
        const BlowLetter *letter = &yard->look.blow.letters[i];
        if (letter->white == 1) {
            CHECK(off_faces_m(&yard->look.set, vec3_add(letter->pos, yard->look.origin)) <
                  ON_FACE_M);
            count++;
        }
    }
    return count;
}

static float off_faces_m(const LookSet *set, Vec3 at) {
    const Vec3 from = vec3_sub(at, set->at);
    float near_m = 1e9f;
    for (int32_t i = 0; i + 2 < set->mesh.index_count; i += 3) {
        const uint32_t *corner = &set->mesh.indices[i];
        near_m = fminf(near_m, off_triangle_m(from, set->mesh.vertices[corner[0]].pos,
                                              set->mesh.vertices[corner[1]].pos,
                                              set->mesh.vertices[corner[2]].pos));
    }
    return near_m;
}

static float off_triangle_m(Vec3 at, Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 normal = vec3_cross(vec3_sub(b, a), vec3_sub(c, a));
    const float len = vec3_len(normal);
    const bool over = len > 1e-9f &&
                      vec3_dot(vec3_cross(vec3_sub(b, a), vec3_sub(at, a)), normal) >= 0 &&
                      vec3_dot(vec3_cross(vec3_sub(c, b), vec3_sub(at, b)), normal) >= 0 &&
                      vec3_dot(vec3_cross(vec3_sub(a, c), vec3_sub(at, c)), normal) >= 0;
    return over ? fabsf(vec3_dot(vec3_sub(at, a), normal)) / len
                : fminf(off_edge_m(at, a, b), fminf(off_edge_m(at, b, c), off_edge_m(at, c, a)));
}

static float off_edge_m(Vec3 at, Vec3 a, Vec3 b) {
    const Vec3 ab = vec3_sub(b, a);
    const float share = vec3_dot(vec3_sub(at, a), ab) / fmaxf(vec3_dot(ab, ab), 1e-12f);
    return vec3_len(vec3_sub(at, vec3_lerp(a, b, clampf(share, 0, 1))));
}
