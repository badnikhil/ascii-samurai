/* scene lantern: a bend of a river of the island by night. Lanterns come down from upstream, and
 * she sets one on the water herself: E at the edge. */
#include "garden_stones.h"
#include "grass_sow.h"
#include "scene_list.h"

#define NIGHT_DAY 226 /* the middle of August, when it is the custom; a thin moon */
#define NIGHT_S (20.6 * 3600)
#define RAIN_MM_H 10
#define STONES 3
#define HERS_EVERY 900u /* steps, in a run without keys */
#define HERS_FROM 60u

static void setup(Sim *sim);
static void script(Input *in, uint32_t step);
static void dress(LookSet *set);
static void on_key(Sim *sim, int32_t key);

/* in the river: x, y, half the breadth, how high over its bed */
static const Vec4 IN_RIVER[STONES] = { { 348.6f, 372.0f, 0.42f, 0.85f },
                                       { 341.6f, 371.4f, 0.36f, 0.80f },
                                       { 353.8f, 375.4f, 0.34f, 0.85f } };
/* those that others have set on it farther up */
static const Vec2 FROM_UPSTREAM[] = { { 352.5f, 373.2f },
                                      { 355.5f, 376.0f },
                                      { 357.5f, 378.5f },
                                      { 359.6f, 379.6f },
                                      { 361.8f, 381.5f } };

const SceneDef scene_lantern = {
    .name = "lantern",
    .summary = "lanterns on a river by night; E at the edge: she sets one on the water",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .script = script,
    .places = { { "the bank", { 346.4f, 375.6f } } },
    .seen_from = { 60, 38, 10 },
    .on_key = on_key,
    .key_names = { "rain", "a clear sky" },
    .dress = dress,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, NIGHT_DAY, NIGHT_S);
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ 0.8f, 0.3f });
    for (int32_t i = 0; i < STONES; i++) {
        const Vec4 stone = IN_RIVER[i];
        const Vec3 foot = { stone.x, stone.y,
                            terrain_height(&sim->terrain, stone.x, stone.y) - 0.1f };
        const Shape post = shape_post(foot, 0.85f * stone.z, stone.w + 0.1f);
        colliders_add(&sim->colliders, &post, &SURFACE_STONE);
    }
    for (size_t i = 0; i < sizeof FROM_UPSTREAM / sizeof FROM_UPSTREAM[0]; i++) {
        const Vec2 at = FROM_UPSTREAM[i];
        float level_m;
        river_depth_m(&sim->terrain, at, &level_m);
        RiverLantern *lantern = &sim->lanterns.all[river_lantern_make(
            &sim->lanterns, (Vec3){ at.x, at.y, level_m }, 1.3f * (float)i)];
        river_lantern_kindle(lantern);
        river_lantern_let_go(lantern, (Vec2){ 0, 0 });
    }
}

static void dress(LookSet *set) {
    const Vec4 first = IN_RIVER[0]; /* the bed is about as high at the others */
    set->at = (Vec3){ first.x, first.y, 0 };
    set->is_in_the_wild = true;
    for (int32_t i = 0; i < STONES; i++) {
        const Vec4 stone = IN_RIVER[i];
        const Vec4 at_size = { stone.x - first.x, stone.y - first.y, stone.z, stone.w };
        garden_boulder(set, at_size, 1201 + i);
    }
}

static void script(Input *in, uint32_t step) {
    in->pressed[ACT_INTERACT] = in->held[ACT_INTERACT] = step % HERS_EVERY == HERS_FROM;
}

static void on_key(Sim *sim, int32_t key) {
    sim_hold_rain(sim, key == 0 ? RAIN_MM_H : 0);
}
