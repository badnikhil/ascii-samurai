/* scene templebell: the bell tower at the edge of the village, snowed in, three days before the new
 * year, at dusk. She stands a few steps from the rope. */
#include "bell_tower.h"
#include "scene_list.h"
#include "sim_folk.h"
#include "villager_pose.h"

#define YEAR_ENDS_DAY 362
#define DUSK_S (17.0 * 3600)
#define SNOW_MM_H 1.6f
#define FROST_C -3.0f
#define CALM_MPS { 0.9f, 0.3f }
#define STANDS_OFF_M 1.6f /* the rope */
#define WALKS_S 30.0f
/* from the middle of the village; from beside the tower along the brook */
static const Vec2 STREET_M[2] = { { -0.7f, 40.5f }, { 16.0f, 40.2f } };

static void setup(Sim *sim);
static void placed(Sim *sim);

const SceneDef scene_templebell = {
    .name = "templebell",
    .summary = "the temple bell in the snow: hold E at the rope and let go; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .placed = placed,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

/* the old man of the island has come to the village and walks home, away from the bell */
static void send_elder(Sim *sim) {
    static Vec2 street[2];
    Villager *elder = &sim->villagers.all[0];
    if (sim->villagers.count == 0 || elder->day.stage != DAY_NONE) {
        return;
    }
    for (int32_t i = 0; i < 2; i++) {
        street[i] = vec2_add(sim->village.middle_m, STREET_M[i]);
    }
    const Vec2 from = street[0];
    entity_place(&elder->body, (Vec3){ from.x, from.y,
                                       terrain_height(&sim->terrain, from.x, from.y) });
    elder->body.grounded = true;
    elder->path = (VillagerPath){ street, 2 };
    elder->next = 1;
    elder->along = 1;
    elder->does = VILLAGER_WALKS;
    elder->left_s = WALKS_S;
    elder->heading_rad = elder->facing_rad = atan2f(street[1].y - from.y, street[1].x - from.x);
    const VillagersAround around = sim_folk_around(sim);
    villager_pose_at_once(elder, &around);
}

static void setup(Sim *sim) {
    scene_island_setup(sim);
    send_elder(sim);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, YEAR_ENDS_DAY, DUSK_S);
    wind_set_mean(&sim->wind, (Vec2)CALM_MPS);
    sim_hold_snow(sim, SNOW_MM_H, FROST_C);
}

static void placed(Sim *sim) {
    if (sim->bell.is_there) {
        const Vec2 off = vec2_scale(sim->bell.out, STANDS_OFF_M);
        sim_place_hero(sim, vec2_add(bell_stand_m(&sim->bell, 0), off));
        sim->hero.facing_rad = sim->hero.heading_rad =
            atan2f(-sim->bell.out.y, -sim->bell.out.x);
    }
}
