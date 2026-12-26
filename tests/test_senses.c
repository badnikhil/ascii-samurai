/* senses: what an animal notices, in numbers worked out by hand from the distances in senses.h */
#include "senses.h"

#include "check.h"

typedef struct {
    Terrain land;
    Colliders things;
} Field;
static bool field_setup(Field *fixture) {
    return terrain_init(&fixture->land, 128, 128) && colliders_init(&fixture->things, 16);
}
static void field_teardown(Field *fixture) {
    colliders_shutdown(&fixture->things);
    terrain_shutdown(&fixture->land);
}
FIXTURE(Field, field_setup, field_teardown)

static const Vec2 CALM = { 0, 0 };

/* at (20, 60), looking east, over level ground */
static Watcher watcher_of(const Field *field) {
    return (Watcher){ { 20, 60, 1 }, 0, 2.6f, 1, 1, &field->land, &field->things };
}
/* somebody far_m to the east who goes north at this speed */
static Stimulus walker_at(float far_m, float speed_mps) {
    return (Stimulus){ { 20 + far_m, 60, 1 }, { 0, speed_mps }, footsteps_loud_m(speed_mps), true };
}

TEST_F(Field, sees_one_who_walks_at_forty_metres_and_four_times_as_well_at_twenty) {
    const Watcher who = watcher_of(fixture);
    const Stimulus far = walker_at(40, 1.35f), near = walker_at(20, 1.35f);
    CHECK_REL(sense_sight(&who, &far), 0.102, 1e-3);
    CHECK_REL(sense_sight(&who, &near) / sense_sight(&who, &far), 4.0, 1e-3);
}

/* a creep of a third of the speed: 0.02 + 3^-1.5 = 0.212 of it, so as clear from half as far */
TEST_F(Field, a_slow_creep_is_seen_from_half_as_far) {
    const Watcher who = watcher_of(fixture);
    const Stimulus creeps = walker_at(18.3f, 0.45f), walks = walker_at(40, 1.35f);
    CHECK_REL(sense_sight(&who, &creeps), sense_sight(&who, &walks), 0.01);
    const Stimulus stands = walker_at(18.3f, 0);
    CHECK(sense_sight(&who, &stands) < 0.1f * sense_sight(&who, &creeps));
}

TEST_F(Field, does_not_see_behind_itself_nor_through_a_wall_nor_through_a_hill) {
    Watcher who = watcher_of(fixture);
    const Stimulus she = walker_at(30, 1.35f);
    CHECK(sense_sight(&who, &she) > 0.1f);
    who.facing_rad = PI_F;
    CHECK_NEAR(sense_sight(&who, &she), 0, 1e-9);
    who.facing_rad = 0;
    const Shape wall = shape_wall((Vec3){ 35, 60, 0 }, (Vec2){ 0.1f, 3 }, 3);
    const ColliderId id = colliders_add(&fixture->things, &wall, &SURFACE_WOOD);
    CHECK_NEAR(sense_sight(&who, &she), 0, 1e-9);
    colliders_remove(&fixture->things, id);
    terrain_add_hill(&fixture->land, (Vec2){ 35, 60 }, 4, 9);
    CHECK_NEAR(sense_sight(&who, &she), 0, 1e-9);
}

/* a run is 4.4 times as fast as a walk, 9.3 times as loud: heard from so many times as far */
TEST_F(Field, hears_a_run_much_farther_than_a_walk) {
    const Watcher who = watcher_of(fixture);
    const float walk_m = footsteps_loud_m(1.35f), run_m = footsteps_loud_m(6);
    CHECK_NEAR(walk_m, 7, 1e-4);
    CHECK_REL(run_m / walk_m, 9.37, 1e-2);
    const Stimulus walks = walker_at(walk_m, 1.35f), runs = walker_at(run_m, 6);
    CHECK_REL(sense_hearing(&who, &walks, CALM), SENSE_CLEAR, 1e-4);
    CHECK_REL(sense_hearing(&who, &runs, CALM), SENSE_CLEAR, 1e-4);
}

TEST_F(Field, sound_carries_with_the_wind) {
    const Watcher who = watcher_of(fixture);
    const Stimulus she = walker_at(20, 3);
    const float with = sense_hearing(&who, &she, (Vec2){ -4, 0 });
    const float across = sense_hearing(&who, &she, (Vec2){ 0, 4 });
    const float against = sense_hearing(&who, &she, (Vec2){ 4, 0 });
    CHECK_REL(with / across, 1.28 * 1.28, 1e-3);
    CHECK_REL(against / across, 0.72 * 0.72, 1e-3);
}

TEST_F(Field, smells_only_what_the_wind_brings) {
    const Watcher who = watcher_of(fixture);
    const Stimulus she = walker_at(30, 0);
    const float down = sense_smell(&who, &she, (Vec2){ -2, 0 });
    CHECK_REL(down, 0.1 * (85.0 / 30) * (85.0 / 30), 1e-3);
    CHECK_NEAR(sense_smell(&who, &she, (Vec2){ 2, 0 }), 0, 1e-9);
    /* 45 degrees aside: 21.2 m across a plume of 6.1 m: exp(-6) */
    CHECK(sense_smell(&who, &she, (Vec2){ -1.4f, 1.4f }) < 0.01f * down);
    CHECK(sense_smell(&who, &she, CALM) < 0.02f * down);
    Stimulus stone = she;
    stone.smells = false;
    CHECK_NEAR(sense_smell(&who, &stone, (Vec2){ -2, 0 }), 0, 1e-9);
}
