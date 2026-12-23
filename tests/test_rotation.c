/* Turns as vectors: known ones by hand, and any turn found again from what it did. */
#include "check.h"

#include "rng.h"
#include "rotation.h"

#define TURNS 2000

static const BodyAxes WORLD = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

static BodyAxes turned(const BodyAxes *axes, Vec3 rotation);
static void check_same_axes(const BodyAxes *a, const BodyAxes *b, double tolerance);
static Vec3 random_direction(Rng *rng);

/* a quarter turn about the vertical takes east to north and north to west */
TEST(quarter_turn_takes_east_to_north) {
    const Vec3 quarter = { 0, 0, PI_F / 2 };
    const Vec3 north = rotation_apply(quarter, (Vec3){ 2, 0, 5 });
    CHECK_NEAR(north.x, 0, 1e-6);
    CHECK_NEAR(north.y, 2, 1e-6);
    CHECK_NEAR(north.z, 5, 1e-6);
}

TEST(no_turn_changes_nothing) {
    const Vec3 v = rotation_apply((Vec3){ 0 }, (Vec3){ 1, -2, 3 });
    CHECK(v.x == 1 && v.y == -2 && v.z == 3);
    CHECK_NEAR(vec3_len(rotation_between(&WORLD, &WORLD)), 0, 1e-6);
}

TEST(turn_between_axes_is_the_one_that_was_made) {
    const Vec3 third = { 0.3f, -0.8f, 0.5f }; /* 0.99 rad */
    const BodyAxes to = turned(&WORLD, third);
    const Vec3 found = rotation_between(&WORLD, &to);
    CHECK_NEAR(found.x, 0.3, 1e-5);
    CHECK_NEAR(found.y, -0.8, 1e-5);
    CHECK_NEAR(found.z, 0.5, 1e-5);
}

/* from any axes to any others, tiny turns and turns of all but half included */
TEST(any_turn_leads_where_it_should) {
    Rng rng = { 7 };
    static const float ANGLES[] = { 1e-4f, 0.02f, 1, 2.5f, 3.1f, 3.1412f, PI_F };
    for (int32_t i = 0; i < TURNS; i++) {
        const BodyAxes from = turned(&WORLD, vec3_scale(random_direction(&rng), 2));
        const float angle = ANGLES[i % (int32_t)(sizeof ANGLES / sizeof ANGLES[0])];
        const BodyAxes to = turned(&from, vec3_scale(random_direction(&rng), angle));
        const Vec3 found = rotation_between(&from, &to);
        CHECK_NEAR(vec3_len(found), angle, 2e-3);
        const BodyAxes reached = turned(&from, found);
        check_same_axes(&reached, &to, 2e-3);
    }
}

static BodyAxes turned(const BodyAxes *axes, Vec3 rotation) {
    return (BodyAxes){ rotation_apply(rotation, axes->fwd), rotation_apply(rotation, axes->left),
                       rotation_apply(rotation, axes->up) };
}

static void check_same_axes(const BodyAxes *a, const BodyAxes *b, double tolerance) {
    CHECK_NEAR(vec3_len(vec3_sub(a->fwd, b->fwd)), 0, tolerance);
    CHECK_NEAR(vec3_len(vec3_sub(a->left, b->left)), 0, tolerance);
    CHECK_NEAR(vec3_len(vec3_sub(a->up, b->up)), 0, tolerance);
}

static Vec3 random_direction(Rng *rng) {
    const Vec3 v = { rng_unit(rng) - 0.5f, rng_unit(rng) - 0.5f, rng_unit(rng) - 0.4f };
    return vec3_norm(v);
}
