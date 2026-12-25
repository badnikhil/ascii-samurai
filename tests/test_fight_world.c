/* How the world answers her power: a ring runs outward through the grass and nothing of it stays,
 * under a blow that she stops the ground cracks and does stay so, and where she went faster than
 * eyes the grass is torn. */
#include "fight_world.h"

#include <math.h>
#include <stdio.h>

#include "check.h"
#include "grass_fixture.h"
#include "grass_trail.h"
#include "sim.h"

#define HERE_M 64.0f

typedef struct {
    Sim sim;
    WorldParts parts;
} Meadow;
static bool meadow_setup(Meadow *m);
static void meadow_teardown(Meadow *m);
FIXTURE(Meadow, meadow_setup, meadow_teardown);

static bool meadow_setup(Meadow *m) {
    if (!sim_init(&m->sim, &(SimConfig){ .seed = 5 })) {
        return false;
    }
    wind_set_mean(&m->sim.wind, (Vec2){ 0, 0 });
    plant_evenly(&m->sim.grass, 60, 70);
    m->sim.grass.is_sown = true;
    grass_fields_changed(&m->sim.grass);
    m->parts = (WorldParts){ &m->sim.grass, &m->sim.clippings, &m->sim.terrain };
    const Input none = input_neutral();
    for (int32_t i = 0; i < 30; i++) {
        sim_step(&m->sim, &none);
    }
    return true;
}

static void meadow_teardown(Meadow *m) {
    sim_shutdown(&m->sim);
}

static void goes_on(Meadow *m, const TaleSign *sign) {
    const Input none = input_neutral();
    sim_step(&m->sim, &none);
    fight_world_step(&m->sim.fight_world, &m->parts, sign, SIM_DT_S);
}

static float leans_out(const Meadow *m, float far_m) { /* to the east of the middle, rad */
    const GroundCell cell = { (int32_t)((HERE_M + far_m) * GROUND_CELLS_PER_M),
                              (int32_t)(HERE_M * GROUND_CELLS_PER_M) };
    return grass_sway_at(&m->sim.grass, cell).lean_rad.x;
}

static const Vec3 HERE = { HERE_M, HERE_M, 0 };
static const TaleSign NONE = { .kind = SIGN_NONE };

TEST_F(Meadow, a_ring_runs_outward_through_the_grass_and_nothing_stays_of_it) {
    static const float FAR_M[4] = { 1, 3, 5, 9 };
    float most[4] = { 0 }, when_s[4] = { 0 };
    for (int32_t step = 0; step < 6 * SIM_HZ; step++) {
        const TaleSign ring = { SIGN_RING, HERE, HERE, 1 };
        goes_on(fixture, step == 0 ? &ring : &NONE);
        for (int32_t i = 0; i < 4; i++) {
            const float out = leans_out(fixture, FAR_M[i]);
            if (out > most[i]) {
                most[i] = out;
                when_s[i] = (float)step * SIM_DT_S;
            }
        }
    }
    printf("ring: at 1, 3, 5, 9 m the grass leans out by %.2f %.2f %.2f %.2f rad after %.2f %.2f "
           "%.2f %.2f s\n",
           (double)most[0], (double)most[1], (double)most[2], (double)most[3], (double)when_s[0],
           (double)when_s[1], (double)when_s[2], (double)when_s[3]);
    CHECK(most[0] > 0.35f && most[1] > 0.20f);
    CHECK(most[0] > most[1] && most[1] > most[2] && most[2] > most[3]);
    CHECK(most[3] < 0.35f * most[0]);
    CHECK(when_s[0] < when_s[1] && when_s[1] < when_s[2] && when_s[2] < 1);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(fabsf(leans_out(fixture, FAR_M[i])) < 0.03f);
    }
    CHECK(!fixture->sim.fight_world.ring.is_on);
}

TEST_F(Meadow, under_a_blow_she_stops_the_ground_cracks_and_the_grass_lies_outward) {
    const TaleSign crack = { SIGN_CRACK, HERE, HERE, 1 };
    goes_on(fixture, &crack);
    for (int32_t step = 0; step < 5 * SIM_HZ; step++) {
        goes_on(fixture, &NONE);
    }
    const Grass *grass = &fixture->sim.grass;
    for (int32_t i = 0; i < 8; i++) {
        const float turn = TAU_F * (float)i / 8;
        const Vec2 way = { cosf(turn), sinf(turn) };
        const Vec2 near = { HERE_M + 0.4f * way.x, HERE_M + 0.4f * way.y },
                   far = { HERE_M + 2.0f * way.x, HERE_M + 2.0f * way.y };
        const int32_t cell = ground_index_at(grass->grid, near);
        CHECK(grass_lying_share(grass->lying[cell]) > 0.5f);
        CHECK(vec2_dot(grass_way(grass->lying_way[cell]), way) > 0.7f);
        CHECK(grass_lying_share(grass->lying[ground_index_at(grass->grid, far)]) < 0.05f);
        CHECK(grass->cover[cell] < 140); /* earth is seen between it */
        CHECK_INT(grass->cover[ground_index_at(grass->grid, far)], 255);
    }
    CHECK_INT(fixture->sim.fight_world.cracks, 1);
    CHECK(fixture->sim.fight_world.crack[0].hard == 1);
    CHECK(fixture->sim.fight_world.dusts > 0);
}

TEST_F(Meadow, where_she_went_faster_than_eyes_the_grass_is_torn) {
    const Grass *grass = &fixture->sim.grass;
    const float per_step_m = 0.3f; /* 2.4 m in 8 steps */
    for (int32_t step = 0; step < 8; step++) {
        const float x = HERE_M - 1.2f + per_step_m * (float)step;
        const TaleSign streak = {
            SIGN_STREAK, { x, HERE_M, 0.9f }, { x + per_step_m, HERE_M, 0.9f }, 1
        };
        goes_on(fixture, &streak);
    }
    const uint32_t torn = fixture->sim.clippings.made;
    CHECK(torn > 40);
    float along_mps = 0;
    for (uint32_t i = 0; i < torn; i++) {
        along_mps += fixture->sim.clippings.pieces[i].vel_mps.x / (float)torn;
    }
    CHECK(along_mps > 0.3f); /* drawn after her */
    const uint8_t
        on = grass->length_cm[ground_index_at(grass->grid, (Vec2){ HERE_M, HERE_M })],
        beside = grass->length_cm[ground_index_at(grass->grid, (Vec2){ HERE_M, HERE_M + 0.7f })];
    CHECK(on < 35 && on > 10);
    CHECK_INT(beside, 60);
}

TEST_F(Meadow, what_lies_loose_flies_outward_and_comes_down_again) {
    for (int32_t i = 0; i < 40; i++) {
        const float turn = TAU_F * (float)i / 40;
        clippings_add(
            &fixture->sim.clippings,
            &(Clipping){ .at = { HERE_M + 1.5f * cosf(turn), HERE_M + 1.5f * sinf(turn), 0.02f },
                         .way = { 1, 0, 0 },
                         .length_m = 0.12f,
                         .down_s = 1 });
    }
    float high_m = 0, out_m = 0;
    for (int32_t step = 0; step < 6 * SIM_HZ; step++) {
        const TaleSign ring = { SIGN_RING, HERE, HERE, 1 };
        goes_on(fixture, step == 0 ? &ring : &NONE);
        for (int32_t i = 0; i < 40; i++) {
            high_m = fmaxf(high_m, fixture->sim.clippings.pieces[i].at.z);
        }
    }
    for (int32_t i = 0; i < 40; i++) {
        const Clipping *piece = &fixture->sim.clippings.pieces[i];
        out_m += hypotf(piece->at.x - HERE_M, piece->at.y - HERE_M) / 40;
        CHECK(piece->down_s > 0);
    }
    printf("loose: up to %.2f m high, from 1.5 to %.2f m out\n", (double)high_m, (double)out_m);
    CHECK(high_m > 0.08f && high_m < 1.5f);
    CHECK(out_m > 1.8f && out_m < 4);
}
