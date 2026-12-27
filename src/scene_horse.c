/* scene horse: a meadow by a stream of the island in the evening sun, with a path that crosses it on
 * a wooden bridge and a stretch of shallows to ride through. A saddled horse grazes beside the way
 * and knows her already. */
#include "grass_sow.h"
#include "scene_list.h"

#define DAY 172
#define HOUR 16.6
#define HOME_M { 352.5f, 402.5f }
#define TRUST 0.6f
#define PATH_FROM_X 318
#define PATH_TO_X 432
#define PATH_HALF_M 1
/* over the stream, that runs from north to south here */
#define BRIDGE_M { 366.0f, 400.0f }
#define BRIDGE_HALF_X_M 3.4f
#define BRIDGE_HALF_Y_M 1.3f
#define BRIDGE_UP_M 0.55f /* over its bank */
#define BRIDGE_STEPS 5
#define STEP_LONG_M 0.42f
#define PASSES_M 24.0f /* to each side of her, showing its paces */
#define PASSES_AHEAD_M 3.0f

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_horse = {
    .name = "horse",
    .summary = "a horse by a stream: H whistles, E mounts and gets down, Shift: faster, back: slower",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "the meadow", { 350.0f, 397.0f } },
                { "the bridge", { 361.0f, 400.0f } },
                { "the shallows", { 366.0f, 384.0f } } },
    .on_key = on_key,
    .key_names = { "it walks past", "it trots past", "it canters past", "it gallops past" },
};

/* where the path runs, y for each x: a little to and fro */
static int32_t path_y(int32_t x) {
    return 400 + (int32_t)roundf(3.0f * sinf((float)(x - 366) * 0.075f));
}

static void lay_path(Sim *sim) {
    const Biomes *map = &sim->biomes;
    for (int32_t x = PATH_FROM_X; x <= PATH_TO_X; x++) {
        for (int32_t off = -PATH_HALF_M; off <= PATH_HALF_M; off++) {
            uint8_t *there = &map->biome[biomes_post(map, (float)x, (float)(path_y(x) + off))];
            *there = *there == BIOME_MEADOW ? BIOME_PATH : *there;
        }
    }
}

/* boards from bank to bank, and at each end low steps up to them */
static void build_bridge(Sim *sim) {
    const Vec2 middle = BRIDGE_M;
    const float bank_m = terrain_height(&sim->terrain, middle.x - BRIDGE_HALF_X_M, middle.y);
    const Vec3 foot = { middle.x, middle.y, bank_m + 0.6f * BRIDGE_UP_M };
    const Shape deck = shape_wall(foot, (Vec2){ BRIDGE_HALF_X_M, BRIDGE_HALF_Y_M }, 0.4f * BRIDGE_UP_M);
    colliders_add_prop(&sim->colliders, &deck, &SURFACE_WOOD);
    for (int32_t i = 1; i < BRIDGE_STEPS; i++) {
        for (int32_t side = -1; side <= 1; side += 2) {
            const float x = middle.x + (float)side * (BRIDGE_HALF_X_M + ((float)i - 0.5f) * STEP_LONG_M);
            const Vec3 at = { x, middle.y, bank_m - 0.3f };
            const float up_m = BRIDGE_UP_M * (float)(BRIDGE_STEPS - i) / BRIDGE_STEPS;
            const Shape step = shape_wall(at, (Vec2){ 0.5f * STEP_LONG_M, BRIDGE_HALF_Y_M }, 0.3f + up_m);
            colliders_add_prop(&sim->colliders, &step, &SURFACE_WOOD);
        }
    }
}

static void setup(Sim *sim) {
    sim_set_calendar(sim, DAY, HOUR * CLOCK_HOUR_S);
    lay_path(sim);
    grass_sow(&sim->grass, sim_land(sim));
    build_bridge(sim);
    wind_set_mean(&sim->wind, (Vec2){ 1.6f, 0.5f });
    horse_settle(&sim->horse, &sim->bodies, sim_land(sim), (Vec2)HOME_M, 2.6f);
    sim->horse.trust = TRUST;
}

static void on_key(Sim *sim, int32_t key) {
    if (sim->hero_entity == SIM_NO_HERO || ride_carries(&sim->ride)) {
        return;
    }
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 before_her = { her.x, her.y + PASSES_AHEAD_M };
    horse_show(&sim->horse, sim_land(sim), vec2_sub(before_her, (Vec2){ PASSES_M, 0 }),
               vec2_add(before_her, (Vec2){ PASSES_M, 0 }), (HorsePace)key);
}
