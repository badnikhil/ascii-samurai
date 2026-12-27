#include <stdlib.h>

#include "check.h"

#include "look_rings.h"
#include "sim.h"

#define WATER_AT ((Vec3){ 12.5f, 7.25f, 0 })

/* what the rain does lands in the list once, in the picture after it fell, and never again */
TEST(a_drop_on_water_makes_one_ring) {
    Sim *sim = calloc(1, sizeof *sim); /* nothing but the rain is asked */
    REQUIRE(sim);
    sim->gait.foot[0].planted = sim->gait.foot[1].planted = true;
    LookRings rings = { 0 };
    const Vec3 origin = { 10, 7, 0 };
    look_rings_collect(&rings, &(RingsFrom){ sim, NULL, origin, 100 });
    CHECK(rings.is_new);
    CHECK_INT(rings.count, 0);
    const RainLanding on_water = { .at = WATER_AT, .diameter_mm = 2, .surface = RAIN_ON_WATER };
    const RainLanding on_stone = { .at = WATER_AT, .diameter_mm = 2, .surface = RAIN_ON_SOLID };
    sim->rain.landings[sim->rain.landed++] = on_stone;
    sim->rain.landings[sim->rain.landed++] = on_water;
    look_rings_collect(&rings, &(RingsFrom){ sim, NULL, origin, 100.02 });
    CHECK(!rings.is_new);
    CHECK_INT(rings.count, 1);
    CHECK_NEAR(rings.drops[0].x, 2.5f, 1e-6);
    CHECK_NEAR(rings.drops[0].y, 0.25f, 1e-6);
    look_rings_collect(&rings, &(RingsFrom){ sim, NULL, origin, 100.04 });
    CHECK_INT(rings.count, 0);
    free(sim);
}

/* a list that is full takes no more, and forgets nothing that is in it */
TEST(more_drops_than_there_is_room_for_are_left_out) {
    LookRings rings = { 0 };
    for (int32_t i = 0; i < 2 * RINGS_MAX; i++) {
        look_rings_drop(&rings, (Vec2){ (float)i, 0 }, 0.1f, 1);
    }
    CHECK_INT(rings.count, RINGS_MAX);
    CHECK_NEAR(rings.drops[RINGS_MAX - 1].x, RINGS_MAX - 1, 1e-6);
}
