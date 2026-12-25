/* The feet of a fighter under a body that only its feet can push: a foot that stands never moves,
 * never both are in the air, and the feet go after the hips wherever they are wanted or thrown. */
#include "fight_feet.h"

#include "check.h"
#include <stdio.h>
#include <stdlib.h>

#include "physics_constants.h"

#define PARTS 16
#define DT_S (1.0f / (60 * PARTS))

typedef struct {
    Terrain terrain; /* level */
    FighterFoot foot[SIDE_COUNT];
    FeetWish wish;
    /* since walk() began */
    float slid_m, both_up_s, off_m, least_across_m;
    int32_t steps[SIDE_COUNT], first;
    bool lost;
} Walker;
static bool walker_setup(Walker *w);
static void walker_teardown(Walker *w);
FIXTURE(Walker, walker_setup, walker_teardown);

static void walk(Walker *w, Vec2 mps, float turn_radps, float for_s);
static void note(Walker *w, const FighterFoot was[SIDE_COUNT]);
static Vec2 level(Vec3 v);
static const BodyBuild *BUILD = &HER_BUILD;

TEST_F(Walker, he_who_wants_nothing_stands_and_does_not_step) {
    walk(fixture, (Vec2){ 0, 0 }, 0, 5);
    CHECK_INT(fixture->steps[0] + fixture->steps[1], 0);
    CHECK(fixture->slid_m == 0);
    const Vec2 along =
        vec2_sub(level(fixture->foot[SIDE_RIGHT].to), level(fixture->foot[SIDE_LEFT].to));
    CHECK_NEAR(along.x, 0.45f, 0.02f); /* he faces east */
    CHECK_NEAR(along.y, -0.20f, 0.02f);
}

TEST_F(Walker, every_way_he_goes_his_feet_carry_him_and_never_slide) {
    for (int32_t i = 0; i < 16; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const float way = TAU_F * (float)i / 16;
        const Vec2 go = { cosf(way), sinf(way) }, from = level(fixture->wish.hips);
        walk(fixture, vec2_scale(go, 0.45f), 0, 6);
        const Vec2 went = vec2_sub(level(fixture->wish.hips), from);
        CHECK(fixture->slid_m == 0);
        CHECK(fixture->both_up_s == 0);
        CHECK(!fixture->lost);
        CHECK(vec2_dot(went, go) > 0.13f * 6);
        CHECK(vec2_dot(went, go) > 0.85f * vec2_len(went)); /* that way and no other */
        CHECK(fixture->off_m < 0.30f);                      /* the hips are over the feet */
        CHECK(fixture->least_across_m > 0.05f);             /* the feet do not cross */
        CHECK(abs(fixture->steps[0] - fixture->steps[1]) <= 2);
        /* ahead the front foot goes first, back the hind one */
        if (i == 0 || i == 8) {
            CHECK_INT(fixture->first, i == 0 ? SIDE_RIGHT : SIDE_LEFT);
        }
    }
}

/* as a script leads him: his way turns a little with every centimetre */
TEST_F(Walker, facing_one_point_he_gets_to_any_place_around_him) {
    for (int32_t i = 0; i < 48; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        FeetWish *wish = &fixture->wish;
        const float way = TAU_F * (float)(i % 16) / 16, mps = 0.35f * (float)(1 + i / 16);
        const Vec2 place = { 64 + 1.2f * cosf(way), 64 + 1.2f * sinf(way) };
        const Vec2 faces = { 67, 64.5f };
        wish->hurry = 0.2f;
        float stood_s = 0, longest_s = 0, left_m = 9;
        for (int32_t step = 0; step < 60 * 12 && left_m > 0.12f; step++) {
            const Vec2 at = level(wish->hips), off = vec2_sub(place, at);
            const Vec2 to_face = vec2_sub(faces, at);
            left_m = vec2_len(off);
            wish->face_rad = atan2f(to_face.y, to_face.x);
            const int32_t steps = fixture->steps[0] + fixture->steps[1];
            walk(fixture, vec2_scale(off, fminf(mps, 2 * left_m) / fmaxf(left_m, 1e-3f)), 0,
                 1.0f / 60);
            stood_s = fixture->steps[0] + fixture->steps[1] > steps ? 0 : stood_s + 1.0f / 60;
            longest_s = fmaxf(longest_s, stood_s);
        }
        CHECK(left_m < 0.25f);
        CHECK(longest_s < 2.5f); /* he never gets stuck */
        CHECK(fixture->slid_m == 0 && !fixture->lost);
        if (left_m >= 0.25f || longest_s >= 2.5f) {
            printf("    way %.0f at %.2f m/s: %.2f m left, stood for %.1f s\n",
                   (double)(way * 180 / PI_F), (double)mps, (double)left_m, (double)longest_s);
        }
    }
}

TEST_F(Walker, from_afar_he_comes_in_strides_and_ends_on_guard) {
    for (int32_t i = 0; i < 6; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const float mps = 0.9f + 0.25f * (float)(i % 3);
        fixture->wish.hurry = i < 3 ? 0 : 1;
        walk(fixture, (Vec2){ mps, 0 }, 0, 8);
        const float went_m = fixture->wish.hips.x - 64;
        CHECK(went_m > 0.6f * 8);
        CHECK(abs(fixture->steps[0] - fixture->steps[1]) <= 1);
        CHECK(went_m / (float)(fixture->steps[0] + fixture->steps[1]) > 0.26f);
        walk(fixture, (Vec2){ 0, 0 }, 0, 3);
        CHECK(fixture->slid_m == 0 && fixture->both_up_s == 0 && !fixture->lost);
        CHECK(vec2_len(fixture->wish.hips_mps) < 0.05f);
        const Vec2 along =
            vec2_sub(level(fixture->foot[SIDE_RIGHT].to), level(fixture->foot[SIDE_LEFT].to));
        CHECK_NEAR(along.x, 0.45f, 0.08f);
        CHECK_NEAR(along.y, -0.20f, 0.08f);
    }
}

TEST_F(Walker, he_turns_on_the_spot_by_stepping_round) {
    walk(fixture, (Vec2){ 0, 0 }, 1.0f, PI_F);
    walk(fixture, (Vec2){ 0, 0 }, 0, 2);
    CHECK(fixture->slid_m == 0 && !fixture->lost);
    CHECK(fixture->steps[0] >= 2 && fixture->steps[1] >= 2);
    CHECK(vec2_len(vec2_sub(level(fixture->wish.hips), (Vec2){ 64, 64 })) < 0.7f);
    CHECK(fabsf(remainderf(fixture->foot[SIDE_RIGHT].to_rad - PI_F, TAU_F)) < 0.5f);
}

TEST_F(Walker, a_push_makes_him_step_after_it_and_he_stands_again) {
    for (int32_t i = 0; i < 24; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const float way = TAU_F * (float)i / 8, mps = 0.8f + 0.4f * (float)(i / 8);
        fixture->wish.hips_mps = (Vec2){ mps * cosf(way), mps * sinf(way) };
        walk(fixture, (Vec2){ 0, 0 }, 0, 3);
        CHECK(fixture->slid_m == 0);
        CHECK(!fixture->lost);
        CHECK(vec2_len(fixture->wish.hips_mps) < 0.1f);
        const int32_t steps = fixture->steps[0] + fixture->steps[1];
        CHECK(steps >= (mps > 1) && steps <= 12); /* a light one he takes standing */
        fixture->steps[0] = fixture->steps[1] = 0;
        walk(fixture, (Vec2){ 0, 0 }, 0, 2);
        CHECK_INT(fixture->steps[0] + fixture->steps[1], 0);
    }
}

TEST_F(Walker, hurled_back_he_stumbles_after_it_and_keeps_his_feet) {
    for (int32_t i = 0; i < 9; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const float mps = 2.0f + 0.5f * (float)(i / 3), way = PI_F + 0.35f * (float)(i % 3 - 1);
        fixture->wish.hips_mps = (Vec2){ mps * cosf(way), mps * sinf(way) };
        walk(fixture, (Vec2){ 0, 0 }, 0, 4);
        const Vec2 went = vec2_sub(level(fixture->wish.hips), (Vec2){ 64, 64 });
        CHECK(!fixture->lost);
        CHECK(fixture->slid_m == 0 && fixture->both_up_s == 0);
        CHECK(vec2_len(went) > 0.3f && vec2_len(went) < 2.8f);
        CHECK(vec2_len(fixture->wish.hips_mps) < 0.1f);
        CHECK(fixture->steps[0] + fixture->steps[1] >= 2);
        CHECK(fixture->off_m < 0.40f);
    }
}

TEST_F(Walker, he_rushes_in_from_standing_and_ends_in_the_step_of_his_cut) {
    for (int32_t i = 0; i < 9; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        FeetWish *wish = &fixture->wish;
        const float way = 0.12f * (float)(i % 3 - 1), mps = 2.5f + 0.5f * (float)(i / 3);
        const Vec2 go = { cosf(way), sinf(way) };
        wish->face_rad = 0;
        wish->hurry = 1;
        walk(fixture, vec2_scale(go, mps), 0, 1.2f);
        CHECK(vec2_dot(wish->hips_mps, go) > 0.85f * mps);
        walk(fixture, vec2_scale(go, mps), 0, 0.8f);
        const Vec2 went = vec2_sub(level(wish->hips), (Vec2){ 64, 64 });
        CHECK(vec2_dot(wish->hips_mps, go) < 1.2f * mps);
        CHECK(vec2_len(went) > 1.2f * mps);
        CHECK(vec2_dot(went, go) > 0.97f * vec2_len(went));
        CHECK(!fixture->lost && fixture->slid_m == 0);
        CHECK(fixture->both_up_s < 0.13f * (float)(fixture->steps[0] + fixture->steps[1]));
        CHECK(fixture->off_m < 0.45f);
        /* the last stride goes over into the cut: both feet down, then he stands */
        const float ahead_m = 0.35f + 0.35f * vec2_len(wish->hips_mps);
        const Vec2 there = vec2_add(level(wish->hips), vec2_scale(go, ahead_m));
        wish->cuts = true;
        wish->cut_to = there;
        walk(fixture, vec2_scale(go, 1), 0, 0.7f);
        CHECK(vec2_len(vec2_sub(level(fixture->foot[SIDE_RIGHT].to), there)) < 0.30f);
        wish->cuts = false;
        walk(fixture, (Vec2){ 0, 0 }, 0, 4);
        CHECK(vec2_len(wish->hips_mps) < 0.1f);
        CHECK(fixture->slid_m == 0);
        CHECK(!fixture->lost || mps > 2.9f); /* so fast a hit would fell him */
    }
}

TEST_F(Walker, thrown_too_hard_he_is_lost) {
    fixture->wish.hips_mps = (Vec2){ -6, 0 };
    walk(fixture, (Vec2){ 0, 0 }, 0, 1);
    CHECK(fixture->lost);
}

TEST_F(Walker, a_cut_takes_the_front_foot_far_ahead_once) {
    const Vec2 front = level(fixture->foot[SIDE_RIGHT].to);
    fixture->wish.cuts = true;
    fixture->wish.cut_to = (Vec2){ front.x + 0.38f, front.y };
    fixture->wish.hurry = 1;
    walk(fixture, (Vec2){ 1.2f, 0 }, 0, 0.3f);
    CHECK_INT(fixture->steps[SIDE_RIGHT], 1);
    /* there, or as far as he can sink into it */
    CHECK(fixture->foot[SIDE_RIGHT].to.x > front.x + 0.25f);
    CHECK(fixture->foot[SIDE_RIGHT].to.x < front.x + 0.40f);
    fixture->wish.cuts = false;
    walk(fixture, (Vec2){ 0, 0 }, 0, 2);
    CHECK(fixture->steps[SIDE_LEFT] >= 1); /* the hind one comes after */
    CHECK(fixture->slid_m == 0 && !fixture->lost);
}

static bool walker_setup(Walker *w) {
    *w = (Walker){ .first = -1, .least_across_m = 9 };
    if (!terrain_init(&w->terrain, 129, 129)) {
        return false;
    }
    const Terrain *terrain = &w->terrain;
    w->wish.hips = (Vec3){ 64, 64, terrain_height(terrain, 64, 64) + 0.95f * BUILD->hip_m };
    fight_feet_begin(w->foot, BUILD, terrain, (Vec2){ 64, 64 }, 0);
    return true;
}

static void walker_teardown(Walker *w) {
    terrain_shutdown(&w->terrain);
}

/* A weight over the feet that steers by where on them it stands, as fighter.c is to do. */
static void walk(Walker *w, Vec2 mps, float turn_radps, float for_s) {
    FeetWish *wish = &w->wish;
    wish->wanted_mps = mps;
    for (int32_t i = 0; i < (int32_t)(for_s / DT_S); i++) {
        wish->face_rad += turn_radps * DT_S;
        const Vec2 press = fight_feet_press_for(w->foot, wish, BUILD);
        const Vec2 push = fight_feet_push(wish->hips, press, BUILD);
        wish->hips_mps = vec2_add(wish->hips_mps, vec2_scale(push, DT_S));
        wish->hips.x += wish->hips_mps.x * DT_S;
        wish->hips.y += wish->hips_mps.y * DT_S;
        w->lost = w->lost || fight_feet_are_lost(w->foot, wish, BUILD);
        const FighterFoot was[SIDE_COUNT] = { w->foot[0], w->foot[1] };
        fight_feet_step(w->foot, wish, BUILD, &w->terrain, DT_S);
        note(w, was);
    }
}

static void note(Walker *w, const FighterFoot was[SIDE_COUNT]) {
    const Vec2 a = level(fight_foot_now(&w->foot[SIDE_LEFT], SIDE_LEFT).at);
    const Vec2 b = level(fight_foot_now(&w->foot[SIDE_RIGHT], SIDE_RIGHT).at);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const FighterFoot *now = &w->foot[side];
        if (fight_foot_stands(now) && fight_foot_stands(&was[side])) {
            const Vec3 is = fight_foot_now(now, side).at, had = fight_foot_now(&was[side], side).at;
            w->slid_m += vec3_len(vec3_sub(is, had));
        } else if (fight_foot_stands(&was[side])) {
            w->steps[side]++;
            w->first = w->first < 0 ? side : w->first;
        }
    }
    const bool any_stands = fight_foot_stands(&w->foot[0]) || fight_foot_stands(&w->foot[1]);
    w->both_up_s += any_stands ? 0 : DT_S;
    const Vec2 off = vec2_sub(level(w->wish.hips), vec2_lerp(a, b, 0.5f));
    w->off_m = fmaxf(w->off_m, vec2_len(off));
    const Vec2 left = { -sinf(w->wish.face_rad), cosf(w->wish.face_rad) };
    w->least_across_m = fminf(w->least_across_m, vec2_dot(vec2_sub(a, b), left));
}

static Vec2 level(Vec3 v) {
    return (Vec2){ v.x, v.y };
}

/* found in the story: only his right foot went, up and down on the same spot, for five seconds */
TEST_F(Walker, out_of_no_stance_does_he_tread_on_the_spot) {
    static const struct {
        Vec2 left, right, go;
        float face_rad;
    } CASE[] = { { { 1.39f, 0.43f }, { 1.78f, 0.05f }, { 0.39f, 0.92f }, -0.40f },
                 { { 5.38f, 2.22f }, { 5.16f, 2.71f }, { -0.54f, 0.44f }, 2.45f } };
    for (int32_t i = 0; i < 2 * 24; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const Vec2 by = { 30, 30 }, sides[2] = { CASE[i % 2].left, CASE[i % 2].right };
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            FighterFoot *foot = &fixture->foot[side];
            foot->to.x = foot->from.x = sides[side].x + by.x;
            foot->to.y = foot->from.y = sides[side].y + by.y;
        }
        const Vec2 between = vec2_add(vec2_lerp(sides[0], sides[1], 0.5f), by);
        fixture->wish.hips.x = between.x;
        fixture->wish.hips.y = between.y;
        fixture->wish.face_rad = CASE[i % 2].face_rad;
        const Vec2 go = vec2_rot(CASE[i % 2].go, TAU_F * (float)(i / 2) / 24);
        walk(fixture, go, 0, 4);
        const Vec2 went = vec2_sub(level(fixture->wish.hips), between);
        CHECK(vec2_dot(went, vec2_norm(go)) > 0.80f);
        CHECK(fixture->steps[0] > 1 && fixture->steps[1] > 1);
    }
}

/* found in the story: his feet close together, he wanted back, and for a second he did nothing: his
 * right foot was to go into the guard first, and that lay ahead */
TEST_F(Walker, who_wants_back_from_a_narrow_stance_goes_back) {
    for (int32_t i = 0; i < 9; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        const Vec2 at = { 30, 30 }, sides[2] = { { 0.04f, 0.06f }, { 0.07f, -0.10f } };
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            FighterFoot *foot = &fixture->foot[side];
            foot->to.x = foot->from.x = sides[side].x + at.x;
            foot->to.y = foot->from.y = sides[side].y + at.y;
            foot->went_last = side == SIDE_LEFT;
        }
        fixture->wish.hips.x = at.x;
        fixture->wish.hips.y = at.y;
        fixture->wish.hips_mps = (Vec2){ 0.07f, 0.30f };
        const Vec2 go = vec2_rot((Vec2){ -0.83f, -0.23f }, 0.1f * (float)(i - 4));
        walk(fixture, go, 0, 1.2f);
        const Vec2 went = vec2_sub(level(fixture->wish.hips), at);
        CHECK(!fixture->lost);
        CHECK(vec2_dot(went, vec2_norm(go)) > 0.10f);
    }
}

/* found in the story: his blade stood on hers, he was pushed back, and as his feet belonged to the
 * cut he sank down backwards until his hips were a hand's breadth over the ground */
TEST_F(Walker, pushed_back_out_of_his_cut_he_catches_himself) {
    for (int32_t i = 0; i < 6; i++) {
        walker_teardown(fixture);
        REQUIRE(walker_setup(fixture));
        FeetWish *wish = &fixture->wish;
        wish->face_rad = 0;
        wish->hurry = 1;
        wish->cuts = true;
        wish->cut_to = vec2_add(level(wish->hips), (Vec2){ 0.55f, -0.10f });
        walk(fixture, (Vec2){ 0, 0 }, 0, 0.5f);
        const float back_mps = 0.6f + 0.25f * (float)i;
        wish->hips_mps = (Vec2){ -back_mps, 0.1f * (float)(i - 3) };
        float far_m = 0; /* of the foot that is nearer to him, at the worst moment */
        for (int32_t part = 0; part < 24; part++) {
            walk(fixture, (Vec2){ 0, 0 }, 0, 0.05f);
            const Vec2 hips = level(wish->hips);
            far_m =
                fmaxf(far_m, fminf(vec2_len(vec2_sub(level(fixture->foot[SIDE_LEFT].to), hips)),
                                   vec2_len(vec2_sub(level(fixture->foot[SIDE_RIGHT].to), hips))));
        }
        CHECK(!fixture->lost);
        CHECK(far_m < 0.6f);
    }
}
