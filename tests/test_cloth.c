/* A strand and a sheet of cloth by themselves against what theory says of them: how they hang,
 * swing, lean in the wind, come to rest and rub. */
#include "check.h"

#include "clock.h"
#include "cloth.h"
#include "cloth_body.h"
#include "physics_constants.h"

#define ROWS 9
#define LENGTH_M 0.45f
#define DRAG_PER_M 0.2f
#define COLS 8 /* of the skirt */

typedef struct {
    Cloth cloth;
    Vec3 air_mps;
} Hanger;

static ClothPiece strand(float drag_per_m, float damping_per_s);
static void hang_strand(Hanger *hanger, ClothPiece piece, float lean_rad);
static void hang_skirt(Hanger *hanger);
static void step_n(Hanger *hanger, int32_t steps);
static float lean_of(const Cloth *cloth);
static double energy_per_kg(const Cloth *cloth);
static float hem_radius(const Cloth *cloth);

TEST(a_strand_hangs_straight_down_at_its_length) {
    Hanger hanger;
    hang_strand(&hanger, strand(DRAG_PER_M, 1.5f), 0.5f);
    step_n(&hanger, 10 * SIM_HZ);
    const Vec3 end = hanger.cloth.pos[ROWS - 1];
    CHECK_REL(-end.z, LENGTH_M, 0.03);
    CHECK_NEAR(end.x, 0, 0.002);
    CHECK(vec3_len(hanger.cloth.vel_mps[ROWS - 1]) < 0.01f);
}

/* a chain that hangs from one end: 2.405 / (4 pi) sqrt(g / L), 0.89 Hz */
TEST(a_strand_swings_like_a_hanging_chain) {
    Hanger hanger;
    hang_strand(&hanger, strand(0, 0), 30 * PI_F / 180);
    const int32_t wanted = 4;
    int32_t passes = 0, steps = 0, first = 0, last = 0;
    while (passes <= 2 * wanted && steps < 20 * SIM_HZ) {
        const float before = lean_of(&hanger.cloth);
        step_n(&hanger, 1);
        steps++;
        if ((before > 0) != (lean_of(&hanger.cloth) > 0)) {
            first = passes == 0 ? steps : first;
            last = steps;
            passes++;
        }
    }
    const double hz = (double)wanted * SIM_HZ / (last - first);
    CHECK_REL(hz, 2.405 / (4 * (double)PI_F) * sqrt((double)(GRAVITY_MPS2 / LENGTH_M)), 0.08);
}

/* Only the wind across the strand pushes it, so that a straight one lies where
 * g sin(lean) = k U^2 cos^2(lean); without that cos^2 it would be tan(lean) = k U^2 / g. */
TEST(a_strand_leans_as_the_wind_pushes_it) {
    const float winds_mps[] = { 3, 6, 9 };
    for (int32_t i = 0; i < 3; i++) {
        Hanger hanger;
        hang_strand(&hanger, strand(DRAG_PER_M, 1.5f), 0);
        hanger.air_mps = (Vec3){ winds_mps[i], 0, 0 };
        step_n(&hanger, 20 * SIM_HZ);
        const double push =
            (double)(DRAG_PER_M * winds_mps[i] * winds_mps[i] / GRAVITY_MPS2); /* in weights */
        const double theory = asin((sqrt(1 + 4 * push * push) - 1) / (2 * push));
        CHECK_REL(lean_of(&hanger.cloth), theory, 0.04);
        if (winds_mps[i] <= 6) {
            CHECK_REL(lean_of(&hanger.cloth), atan(push), 0.15);
        }
    }
}

/* her hand goes from rest to 5 m/s at once */
/* the water in it doubles its mass: the same wind has half the say */
TEST(a_soaked_strand_leans_as_one_that_the_wind_pushes_half_as_hard) {
    Hanger wet, light;
    hang_strand(&wet, strand(DRAG_PER_M, 2), 0);
    hang_strand(&light, strand(DRAG_PER_M / 2, 4), 0);
    wet.cloth.soaked = 1;
    wet.air_mps = light.air_mps = (Vec3){ 5, 0, 0 };
    step_n(&wet, 5 * SIM_HZ);
    step_n(&light, 5 * SIM_HZ);
    CHECK(lean_of(&wet.cloth) > 0.05f);
    CHECK_NEAR(lean_of(&wet.cloth), lean_of(&light.cloth), 1e-4f);
}

TEST(a_strand_that_is_jerked_away_keeps_its_length) {
    Hanger hanger;
    hang_strand(&hanger, strand(DRAG_PER_M, 1.5f), 0);
    for (int32_t step = 0; step < SIM_HZ / 2; step++) {
        hanger.cloth.held_to[0].x += 5 * SIM_DT_S;
        step_n(&hanger, 1);
        for (int32_t i = 1; i < ROWS; i++) {
            const Vec3 link = vec3_sub(hanger.cloth.pos[i], hanger.cloth.pos[i - 1]);
            CHECK(vec3_len(link) < 1.02f * LENGTH_M / (ROWS - 1));
        }
    }
}

TEST(a_swing_dies_away_and_never_grows) {
    Hanger hanger;
    hang_strand(&hanger, strand(DRAG_PER_M, 1.5f), 1.2f);
    const double released = energy_per_kg(&hanger.cloth);
    double before = released;
    for (int32_t i = 0; i < 20; i++) {
        step_n(&hanger, SIM_HZ / 2);
        const double after = energy_per_kg(&hanger.cloth);
        CHECK(after <= before + 1e-4 * released);
        before = after;
    }
    CHECK(before < 0.001 * released);
}

/* a sheet square to the wind is pushed, one that lies along it is not */
TEST(the_wind_pushes_only_square_to_a_sheet) {
    for (int32_t along = 0; along < 2; along++) {
        Hanger hanger = { .air_mps = along ? (Vec3){ 6, 0, 0 } : (Vec3){ 0, 6, 0 } };
        Vec3 open[9];
        for (int32_t i = 0; i < 9; i++) {
            open[i] = (Vec3){ 0.1f * (float)(i % 3), 0, -0.1f * (float)(i / 3) };
        }
        cloth_add(&hanger.cloth,
                  (ClothPiece){ .cols = 3,
                                .rows = 3,
                                .held_rows = 1,
                                .fold = 0.8f,
                                .bend = 0.8f,
                                .drag_per_m = DRAG_PER_M,
                                .damping_per_s = 1.5f },
                  open);
        step_n(&hanger, 5 * SIM_HZ);
        const Vec3 hem = hanger.cloth.pos[7];
        CHECK(along ? fabsf(hem.y) < 0.005f && fabsf(hem.x - 0.1f) < 0.005f : hem.y > 0.05f);
    }
}

/* the air she falls into is caught under the hem */
TEST(a_skirt_opens_over_caught_air) {
    Hanger hanger;
    hang_skirt(&hanger);
    step_n(&hanger, 2 * SIM_HZ);
    const float hanging_m = hem_radius(&hanger.cloth);
    hanger.cloth.caught_mps[0] = 4;
    step_n(&hanger, SIM_HZ / 2);
    CHECK(hem_radius(&hanger.cloth) > 1.3f * hanging_m);
}

/* friction holds a node back by no more than its share of how deep it was */
TEST(cloth_that_is_pushed_out_rubs) {
    Cloth cloth = { .node_count = 1 };
    const Vec3 outside = { 1, 0, 0 };
    cloth.before[0] = (Vec3){ 1, 0, 0 }; /* it slid 1 cm along the surface and 1 cm into it */
    cloth.pos[0] = (Vec3){ 1.01f, 0, -0.01f };
    cloth_push_out(&cloth, 0, (Vec3){ 1.01f, 0, 0 }, (Vec3){ 0 });
    CHECK_NEAR(cloth.pos[0].x, 1.01 - 0.01 * (double)CLOTH_FRICTION, 1e-5);
    CHECK_NEAR(cloth.pos[0].z, 0, 1e-6);
    cloth.pos[0] = (Vec3){ 1.001f, 0, -0.01f }; /* 1 mm: held fast */
    cloth_push_out(&cloth, 0, (Vec3){ 1.001f, 0, 0 }, (Vec3){ 0 });
    CHECK_NEAR(cloth.pos[0].x, outside.x, 1e-6);
    cloth.pos[0] = (Vec3){ 1, 0, -0.01f }; /* on something that moves on by 2 mm: taken along */
    cloth_push_out(&cloth, 0, outside, (Vec3){ 0.002f, 0, 0 });
    CHECK_NEAR(cloth.pos[0].x, 1.002, 1e-6);
}

TEST(cloth_hash_sees_places_and_speeds) {
    Hanger hanger;
    hang_strand(&hanger, strand(DRAG_PER_M, 1), 0.3f);
    const uint32_t hash = cloth_hash(&hanger.cloth);
    hanger.cloth.pos[ROWS - 1].x += 1e-4f;
    CHECK(cloth_hash(&hanger.cloth) != hash);
    hanger.cloth.pos[ROWS - 1].x = hanger.cloth.prev[ROWS - 1].x;
    CHECK_INT(cloth_hash(&hanger.cloth), hash);
    hanger.cloth.vel_mps[ROWS - 1].y += 1e-4f;
    CHECK(cloth_hash(&hanger.cloth) != hash);
}

static ClothPiece strand(float drag_per_m, float damping_per_s) {
    return (ClothPiece){ .cols = 1,
                         .rows = ROWS,
                         .held_rows = 1,
                         .bend = 0.8f,
                         .drag_per_m = drag_per_m,
                         .damping_per_s = damping_per_s };
}

static void hang_strand(Hanger *hanger, ClothPiece piece, float lean_rad) {
    *hanger = (Hanger){ 0 };
    Vec3 open[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const float down_m = LENGTH_M * (float)i / (ROWS - 1);
        open[i] = (Vec3){ down_m * sinf(lean_rad), 0, -down_m * cosf(lean_rad) };
    }
    cloth_add(&hanger->cloth, piece, open);
}

/* half folded, as a pleated skirt hangs */
static void hang_skirt(Hanger *hanger) {
    *hanger = (Hanger){ 0 };
    Vec3 open[COLS * 4];
    for (int32_t i = 0; i < COLS * 4; i++) {
        const float turn = TAU_F * (float)(i % COLS) / COLS, radius_m = i < COLS ? 0.1f : 0.35f;
        open[i] = (Vec3){ radius_m * cosf(turn), radius_m * sinf(turn), -0.2f * (float)(i / COLS) };
    }
    cloth_add(&hanger->cloth,
              (ClothPiece){ .cols = COLS,
                            .rows = 4,
                            .closed = true,
                            .held_rows = 1,
                            .fold = 0.4f,
                            .bend = 0.8f,
                            .drag_per_m = 2,
                            .damping_per_s = 2 },
              open);
}

static void step_n(Hanger *hanger, int32_t steps) {
    Cloth *cloth = &hanger->cloth;
    for (int32_t i = 0; i < steps; i++) {
        cloth_begin_step(cloth);
        for (int32_t node = 0; node < cloth->node_count; node++) {
            cloth->air_mps[node] = hanger->air_mps;
        }
        for (int32_t k = 0; k < CLOTH_SUBSTEPS; k++) {
            cloth_fall(cloth, k, SIM_DT_S);
            cloth_hold_links(cloth);
            cloth_end_substep(cloth, SIM_DT_S);
        }
    }
}

/* the mean over the strand: from its knot to its middle of mass */
static float lean_of(const Cloth *cloth) {
    Vec3 sum = { 0, 0, 0 };
    for (int32_t i = 1; i < ROWS; i++) {
        sum = vec3_add(sum, vec3_scale(cloth->pos[i], 1 / cloth->lightness[i]));
    }
    return atan2f(sum.x, -sum.z);
}

/* above hanging straight down */
static double energy_per_kg(const Cloth *cloth) {
    double energy = 0;
    for (int32_t i = 1; i < ROWS; i++) {
        const Vec3 vel = cloth->vel_mps[i];
        const float up_m = cloth->pos[i].z + LENGTH_M * (float)i / (ROWS - 1);
        energy += (double)((GRAVITY_MPS2 * up_m + 0.5f * vec3_dot(vel, vel)) / cloth->lightness[i]);
    }
    return energy;
}

static float hem_radius(const Cloth *cloth) {
    float sum = 0;
    for (int32_t i = 3 * COLS; i < 4 * COLS; i++) {
        sum += hypotf(cloth->pos[i].x, cloth->pos[i].y);
    }
    return sum / COLS;
}

/* in front of a leg the cloth lies on it; beside it, it hangs back to the middle of the leg and no
 * further */
TEST(cloth_lies_on_a_limb_and_falls_away_beside_it) {
    static const Vec2 FORWARD[2] = { { 1, 0 }, { 1, 0 } };
    static Cloth cloth;
    const ClothPiece row = { .cols = 2, .rows = 1 };
    const LimbRound limb = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, FORWARD, 0.1f,
                             { 0, 0 },    { 0, 0 },    0,           2 };
    cloth.pos[0] = (Vec3){ -0.2f, 0, 0 };
    cloth.pos[1] = (Vec3){ -0.2f, 0.35f, 0 };
    cloth_keep_round(&cloth, &row, 0, limb);
    CHECK_NEAR(cloth.pos[0].x, 0.1, 1e-5);
    CHECK_NEAR(cloth.pos[1].x, 0, 1e-5);
}
