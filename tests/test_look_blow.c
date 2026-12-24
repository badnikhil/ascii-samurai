/* What the 3D picture shows of a blow: letters that stay where the blade was, and one mark on each
 * thing it met. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "look_scene.h"
#include "scene.h"

#define POST_EAST_M 1.0f /* of the start, in scene slash */
#define SETTLE_STEPS 40
#define DRAW_CUT_STEPS 75
#define SAME_PLACE_M 1e-3f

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
static void look_at(Yard *yard, float alpha);
static void remember(Yard *yard);
static int32_t still_there(const Yard *yard);
static int32_t fresh_letters(const Yard *yard);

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

TEST_F(Yard, struck_post_gets_one_ring_round_it) {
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
    CHECK_NEAR(mark->to_rad - mark->from_rad, TAU_F, 1e-3f);
    idle(fixture, 10);
    CHECK_INT(blow->mark_count, 1); /* the blade sticks in it for a while, that is one blow */
    look_at(fixture, 1);
    CHECK(fixture->look.blow.letter_count > 8);
    idle(fixture, 30);
    look_at(fixture, 1);
    CHECK_INT(fixture->look.blow.letter_count, 0);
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

static void look_at(Yard *yard, float alpha) {
    const LookFrom from = {
        &yard->scene.sim, &yard->scene.orbit,    &yard->scene.eye, NIGHT_DARK, alpha,
        16 / 9.0f,        yard->scene.def->dress
    };
    look_scene_collect(&yard->look, &from);
    look_blow_collect(&yard->look, &yard->scene.blow, &yard->scene.sim);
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
        fresh += yard->before[i].light > 0.15f && yard->before[i].white < 1;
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
        found += is_there && old->light > 0.15f && old->white < 1;
    }
    return found;
}
