/* The cheap look before the exact one must never lose a meeting. */
#include "fight_shapes.h"

#include "check.h"
#include "rng.h"

static Vec3 somewhere(Rng *rng, float far_m) {
    const float x = rng_range(rng, -far_m, far_m), y = rng_range(rng, -far_m, far_m);
    return (Vec3){ x, y, rng_range(rng, -far_m, far_m) };
}

TEST(whatever_is_called_far_is_far) {
    Rng rng;
    rng_seed(&rng, 3);
    int32_t far = 0;
    for (int32_t i = 0; i < 20000; i++) {
        const Vec3 fwd = vec3_norm(somewhere(&rng, 1));
        const Vec3 left = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, fwd));
        const KatanaPose pose = { .guard = somewhere(&rng, 1.5f),
                                  .axes = body_axes_from(left, vec3_cross(fwd, left)) };
        const BladeShape blade = blade_shape(&pose, rng_range(&rng, 0.5f, 1.0f));
        const Vec3 a = somewhere(&rng, 1.5f);
        const Rounded part = { .a = a,
                               .b = vec3_add(a, somewhere(&rng, 0.3f)),
                               .radius_m = rng_range(&rng, 0.03f, 0.2f) };
        if (!blade_is_far(&blade, part.a, part.b, part.radius_m)) {
            continue;
        }
        far++;
        for (int32_t piece = 0; piece < BLADE_PIECES; piece++) {
            CHECK(blade_to_part(&blade, piece, &part).gap_m > CLOSE_M);
        }
    }
    CHECK(far > 5000);
}
