#include <math.h>

#include "check.h"

#include "lane_set.h"
#include "look_blow_fixture.h"
#include "look_scene.h"
#include "scene.h"

#define POST_EAST_M 1.0f /* of the start, in scene slash */
#define CUT_AGAIN_STEPS 85
#define TURN_STEPS 30
#define ARC_GONE_STEPS 18 /* after the hit; the mark is still there */
#define ON_FACE_M 0.035f  /* 15 mm off it, and the middle of a letter between two places */

static void turn_her(Yard *yard, Vec2 to);
static int32_t marks_on_faces(const Yard *yard);
static float off_faces_m(const LookSet *set, Vec3 at);
static float off_triangle_m(Vec3 at, Vec3 a, Vec3 b, Vec3 c);
static float off_edge_m(Vec3 at, Vec3 a, Vec3 b);

FIXTURE(Yard, yard_setup, yard_teardown)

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
