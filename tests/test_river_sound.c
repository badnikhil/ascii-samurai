/* river_sound on the real island: from which side, and that it fades with the way */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "hearing.h"
#include "river_sound.h"

#define ROUND_STEPS 130 /* two whole rounds of the squares */

static float level_db(float pa) {
    return 20 * log10f(pa / sound_pascals(0));
}

static float heard_at(const Sim *sim, Vec2 at_m, Vec2 right, SoundSides *out_pa) {
    RiverSound river;
    SoundStep out;
    const Ears ears = {
        { at_m.x, at_m.y, terrain_height(&sim->terrain, at_m.x, at_m.y) + STATURE_M }, right
    };
    river_sound_init(&river, 1);
    for (int32_t i = 0; i < ROUND_STEPS; i++) {
        out = (SoundStep){ 0 };
        river_sound_hear(&river, sim, &ears, &out);
    }
    *out_pa = out.bed[SOUND_BED_RIVER_LOW].pa;
    return out_pa->left + out_pa->right;
}

TEST(river_is_heard_from_its_side_and_not_far_from_it) {
    Sim *sim = calloc(1, sizeof *sim);
    REQUIRE(sim);
    REQUIRE(sim_init(sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND }));
    const Vec2 pond = sim_land(sim).biomes->places[PLACE_POND].at_m;
    Vec2 river = { 0, 0 };
    float nearest_m = INFINITY;
    for (float y = pond.y - 60; y < pond.y + 60; y++) {
        for (float x = pond.x - 60; x < pond.x + 60; x++) {
            const float far_m = vec2_len((Vec2){ x - pond.x, y - pond.y });
            if (far_m < nearest_m && river_runs_at(sim, (Vec2){ x, y })) {
                nearest_m = far_m;
                river = (Vec2){ x, y };
            }
        }
    }
    CHECK(!river_runs_at(sim, pond));
    CHECK(footing_is_wet(sim, pond));
    REQUIRE(isfinite(nearest_m));
    const Vec2 way = vec2_norm(vec2_sub(river, pond));
    const Vec2 bank = vec2_sub(river, vec2_scale(way, 3));
    SoundSides pa, turned;
    const float beside = heard_at(sim, bank, way, &pa);
    CHECK(pa.right > 1.1f * pa.left); /* the river is to the right */
    heard_at(sim, bank, vec2_scale(way, -1), &turned);
    CHECK_REL(turned.left, pa.right, 1e-3);
    CHECK(level_db(beside) > 45 && level_db(beside) < 66);
    const Vec2 hill = sim_land(sim).biomes->places[PLACE_SHRINE].at_m;
    const float away = heard_at(sim, hill, way, &pa);
    CHECK(away < 0.4f * beside);
    printf("    beside it %.1f dB, on the hill of the shrine %.4f Pa\n", (double)level_db(beside),
           (double)away);
    sim_shutdown(sim);
    free(sim);
}
