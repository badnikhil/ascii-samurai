/* The cheap look before the exact one must never lose a meeting. */
#include "fight_shapes.h"

#include "check.h"
#include "rng.h"

#define TRIES 20000

static Vec3 somewhere(Rng *rng, float far_m) {
    const float x = rng_range(rng, -far_m, far_m), y = rng_range(rng, -far_m, far_m);
    return (Vec3){ x, y, rng_range(rng, -far_m, far_m) };
}

static BladeShape any_blade(Rng *rng) {
    const Vec3 fwd = vec3_norm(somewhere(rng, 1));
    const Vec3 left = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, fwd));
    const KatanaPose pose = { .guard = somewhere(rng, 1.2f),
                              .axes = body_axes_from(left, vec3_cross(fwd, left)) };
    return blade_shape(&pose, rng_range(rng, 0.5f, 1.0f));
}

static float any_gap_m(Rng *rng) {
    return rng_range(rng, 0, 1) < 0.5f ? 0 : rng_range(rng, 0, 0.4f);
}

TEST(a_blade_that_misses_a_part_is_that_far_from_it) {
    Rng rng;
    rng_seed(&rng, 3);
    int32_t misses = 0, near = 0;
    for (int32_t i = 0; i < TRIES; i++) {
        const BladeShape blade = any_blade(&rng);
        const Vec3 a = somewhere(&rng, 1.2f);
        const Rounded part = { .a = a,
                               .b = vec3_add(a, somewhere(&rng, 0.3f)),
                               .radius_m = rng_range(&rng, 0.03f, 0.2f) };
        const float gap_m = any_gap_m(&rng);
        const bool is_missed = blade_misses(&blade, part.a, part.b, part.radius_m, gap_m);
        misses += is_missed;
        for (int32_t piece = 0; piece < BLADE_PIECES; piece++) {
            const float is_m = blade_to_part(&blade, piece, &part).gap_m;
            CHECK(!is_missed || is_m > gap_m);
            near += !is_missed && is_m > gap_m + 0.1f;
        }
    }
    CHECK(misses > TRIES / 2);
    CHECK(near < TRIES); /* and it lets little through for nothing */
}

TEST(a_blade_that_misses_a_blade_or_a_hat_is_that_far_from_it) {
    Rng rng;
    rng_seed(&rng, 5);
    int32_t blades = 0, hats = 0;
    for (int32_t i = 0; i < TRIES; i++) {
        const BladeShape blade = any_blade(&rng), other = any_blade(&rng);
        const float gap_m = any_gap_m(&rng);
        const bool misses = blade_misses_blade(&blade, &other, gap_m);
        blades += misses;
        for (int32_t p = 0; misses && p < BLADE_PIECES * BLADE_PIECES; p++) {
            CHECK(blade_to_blade(&blade, p / BLADE_PIECES, &other, p % BLADE_PIECES).gap_m > gap_m);
        }
        const BodyShape body = { .hat_apex = somewhere(&rng, 1.2f),
                                 .hat_axis = vec3_norm(somewhere(&rng, 1)),
                                 .hat_radius_m = rng_range(&rng, 0.15f, 0.3f),
                                 .hat_deep_m = rng_range(&rng, 0.05f, 0.2f) };
        if (blade_misses_hat(&blade, &body, gap_m)) {
            hats++;
            CHECK(blade_to_hat(&blade, &body).gap_m > gap_m);
        }
    }
    CHECK(blades > TRIES / 2);
    CHECK(hats > TRIES / 2);
}
