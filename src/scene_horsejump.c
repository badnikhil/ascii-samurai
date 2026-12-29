/* scene horsejump: a lane at the edge of the village, straight for sixty metres, with nobody on it: a
 * fence beside it, a felled trunk across it, then the bare ground where rain leaves puddles, and a
 * straw target on its left. Her horse stands saddled at its west end, and she has her bow. */
#include "grass_sow.h"
#include "scene_list.h"
#include "village_posts.h"

#define SUMMER_DAY 172
#define DUSK_S (18.9 * 3600)
#define GRASS_CM 14
/* metres from the middle of the village */
#define LANE_Y (-7.0f)
#define LANE_FROM_X (-40)
#define LANE_TO_X 12
#define LANE_HALF_M 1.6f
#define HORSE_AT { -38.0f, LANE_Y }
#define LANTERN_AT { -34.0f, LANE_Y + 2.1f } /* beside the lane: from the saddle she lights an arrow at it */
#define TRUNK_AT { -20.5f, LANE_Y }
#define TRUNK_TURN_RAD 1.50f /* not quite square to the lane */
#define FENCE_FROM { -40.0f, LANE_Y - 3.2f }
#define FENCE_TO { -23.0f, LANE_Y - 3.2f }
#define TARGET_AT { 5.7f, -2.7f }
#define TARGET_FACES_RAD (-1.90f)
#define VILLAGE_X_M 541.5f
#define VILLAGE_Y_M 385.5f

static void setup(Sim *sim);

const SceneDef scene_horsejump = {
    .name = "horsejump",
    .summary = "her horse before a trunk that lies in its way: E mounts, Shift three times: it leaps; Y, F: she shoots",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "beside her horse", { VILLAGE_X_M - 37.8f, VILLAGE_Y_M + LANE_Y + 1.3f } },
                { "by the trunk", { VILLAGE_X_M - 18.5f, VILLAGE_Y_M + LANE_Y + 2.0f } },
                { "by the target", { VILLAGE_X_M - 1.0f, VILLAGE_Y_M - 3.5f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void cut_grass_short(Grass *grass) {
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        if (grass->length_cm[i] > GRASS_CM) { /* or it hides what lies, and the hooves */
            grass->length_cm[i] = grass->max_length_cm[i] = GRASS_CM;
        }
    }
    grass_fields_changed(grass);
}

/* a trodden way: bare, so that water stands on it */
static void tread_lane(Sim *sim, Vec2 middle) {
    Grass *grass = &sim->grass;
    for (int32_t x = LANE_FROM_X; x <= LANE_TO_X; x++) {
        for (int32_t off = -1; off <= 1; off++) {
            const Vec2 at = { middle.x + (float)x, middle.y + LANE_Y + (float)off };
            uint8_t *there = &sim->biomes.biome[biomes_post(&sim->biomes, at.x, at.y)];
            *there = *there == BIOME_MEADOW ? BIOME_PATH : *there;
        }
    }
    for (float x = LANE_FROM_X; x < LANE_TO_X; x += GROUND_CELL_M) {
        for (float off = -LANE_HALF_M; off < LANE_HALF_M; off += GROUND_CELL_M) {
            const Vec2 at = { middle.x + x, middle.y + LANE_Y + off };
            const int32_t cell = ground_index_at(grass->grid, at);
            grass->cover[cell] = grass->length_cm[cell] = grass->max_length_cm[cell] = 0;
        }
    }
    grass_fields_changed(grass);
}

static void setup(Sim *sim) {
    sim_set_calendar(sim, SUMMER_DAY, DUSK_S);
    scene_island_land(sim);
    cut_grass_short(&sim->grass);
    Village *village = &sim->village;
    const Vec2 middle = village->middle_m;
    tread_lane(sim, middle);
    const LanternPost lantern = { .foot_m = vec2_add(middle, (Vec2)LANTERN_AT), .arm_rad = -PI_F / 2 };
    village_post_stand(village, lantern, &sim->terrain, &sim->colliders);
    const int32_t first = village->prop_count;
    village_stand_fence(village, vec2_add(middle, (Vec2)FENCE_FROM), vec2_add(middle, (Vec2)FENCE_TO));
    const Plot trunk = { vec2_add(middle, (Vec2)TRUNK_AT), VILLAGE_TRUNK.half_m, TRUNK_TURN_RAD };
    const Plot target = { vec2_add(middle, (Vec2)TARGET_AT), VILLAGE_STRAW_TARGET.half_m,
                          TARGET_FACES_RAD + PI_F / 2 };
    village_add_prop(village, &VILLAGE_TRUNK, &trunk);
    village_add_prop(village, &VILLAGE_STRAW_TARGET, &target);
    village_make_solid(village, first, &sim->terrain, &sim->colliders);
    horse_settle(&sim->horse, &sim->bodies, sim_land(sim), vec2_add(middle, (Vec2)HORSE_AT), 0);
    sim->horse.trust = 1;
    sim->archery.is_worn = true;
    sim->hero_has_hat = true;
    wind_set_mean(&sim->wind, (Vec2){ 1.2f, 0.4f });
}
