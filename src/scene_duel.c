/* scene duel: she sits on a flat stone at a river of the island. A katana comes flying at her; she
 * stops it between two fingers. */
#include "grass_sow.h"
#include "lane_garden.h"
#include "scene_list.h"

#define STONE_X_M 345.0f
#define STONE_Y_M 376.0f
#define STONE_HALF_M                                                             \
    0.68f /* of the round solid thing under her; the stone that is seen is wider \
           */
#define STONE_UP_M 0.17f
#define FACES_RAD 0.7f
#define EVENING_DAY 172
#define EVENING_HOUR 18.2
#define FROM_RAD (-1.19f) /* half behind her right shoulder */
#define THROWN_MPS 22.0f
#define FLIGHT_S 0.6f

static void setup(Sim *sim);
static void sit_down(Sim *sim);
static void dress(LookSet *set);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_duel = {
    .name = "duel",
    .summary = "she sits by a river; 1: a katana is thrown at her",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = sit_down,
    .places = { { "the stone", { STONE_X_M, STONE_Y_M } } },
    .on_key = on_key,
    .key_names = { "throw a katana at her", "she opens her eyes", "she looks round",
                   "she shuts them" },
    .dress = dress,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, EVENING_DAY, EVENING_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, sim_land(sim));
    const Vec2 half = { STONE_HALF_M + 0.25f, STONE_HALF_M + 0.25f }, at = { STONE_X_M, STONE_Y_M };
    grass_clear(&sim->grass, vec2_sub(at, half), vec2_add(at, half));
}

static void sit_down(Sim *sim) {
    sim->hero_has_hat = true;
    const float ground_m = terrain_height(&sim->terrain, STONE_X_M, STONE_Y_M);
    const Shape stone = shape_post((Vec3){ STONE_X_M, STONE_Y_M, ground_m - 0.2f }, STONE_HALF_M,
                                   STONE_UP_M + 0.2f);
    colliders_add(&sim->colliders, &stone, &SURFACE_STONE);
    sim_seat_hero(sim, (Vec3){ STONE_X_M, STONE_Y_M, ground_m + STONE_UP_M }, FACES_RAD);
}

static void dress(LookSet *set) {
    set->at = (Vec3){ STONE_X_M, STONE_Y_M, 0 };
    set->is_in_the_wild = true;
    garden_flat_stone(set, (Vec3){ 0, 0, 0 }, (Vec3){ 0.80f, 0.74f, STONE_UP_M }, 905);
}

static void on_key(Sim *sim, int32_t key) {
    switch (key) {
    case 0: sim_throw_katana(sim, FROM_RAD, THROWN_MPS, FLIGHT_S); break;
    case 1: hero_sit_eyes(&sim->sit, 1, 0.3f); break;
    case 2: hero_sit_look(&sim->sit, -0.9f, 1.6f); break;
    case 3: hero_sit_eyes(&sim->sit, 0, 0.3f); break;
    default: break;
    }
}
