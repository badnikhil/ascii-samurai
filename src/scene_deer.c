/* scene deer: a herd of sika deer grazes in a meadow with a fence and a few trees' trunks. How
 * near one gets depends on how one goes there and on where the wind comes from. */
#include "grass_sow.h"
#include "scene_list.h"

#define HERD_AT_M { 66, 80 }
#define HERD_COUNT 7
#define HILL_HEIGHT_M 2.0f
#define HILL_RADIUS_M 12.0f
#define FENCE_M 0.75f
#define FENCE_HALF_THICK_M 0.05f
#define TRUNK_RADIUS_M 0.22f
#define TRUNK_M 5.0f
#define EVENING_H 17.5
#define WIND_MPS 3.0f
#define ROW_AHEAD_M 1.6f
#define PASSES_AHEAD_M 3.0f
#define PASSES_M 26.0f /* so far to each side of her */

static const Vec2 HERD_M = HERD_AT_M;
static const Vec2 TRUNKS_M[] = { { 76, 88 }, { 79, 92 }, { 74, 95 }, { 82, 86 }, { 80, 99 } };
static const float PACES_MPS[] = { 1.0f, 3.2f, 9.0f };

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_deer = {
    .name = "deer",
    .summary = "a herd of deer: creep up to them against the wind; running frightens them",
    .setup = setup,
    .places = { { "south of them", { 58, 60 } },
                { "the fence", { 58, 72 } },
                { "north of them", { 66, 108 } },
                { "among the trunks", { 78, 90 } } },
    .on_key = on_key,
    .key_names = { "frighten them", "turn the wind", "beside her", "their paces" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, EVENING_H * CLOCK_HOUR_S);
    terrain_add_hill(&sim->terrain, (Vec2){ 40, 92 }, HILL_HEIGHT_M, HILL_RADIUS_M);
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ 0, -WIND_MPS }); /* from them to her */
    const Vec2 fence = { 5, FENCE_HALF_THICK_M };
    const Shape rail = shape_wall((Vec3){ 52, 74, 0 }, fence, FENCE_M);
    colliders_add_prop(&sim->colliders, &rail, &SURFACE_WOOD);
    for (int32_t i = 0; i < (int32_t)(sizeof TRUNKS_M / sizeof TRUNKS_M[0]); i++) {
        const Shape trunk =
            shape_post((Vec3){ TRUNKS_M[i].x, TRUNKS_M[i].y, 0 }, TRUNK_RADIUS_M, TRUNK_M);
        colliders_add_prop(&sim->colliders, &trunk, &SURFACE_WOOD);
    }
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), HERD_M, HERD_COUNT);
}

static void on_key(Sim *sim, int32_t key) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    const Vec3 pos = sim->world.ents[sim->hero_entity].pos;
    const Vec2 her = { pos.x, pos.y };
    /* across the picture of the world view, which looks 60 degrees north of east */
    const Vec2 right = vec2_rot((Vec2){ 1, 0 }, -PI_F / 6), away = { -right.y, right.x };
    if (key == 0) {
        deer_run_free(&sim->deer);
        deer_frighten(&sim->deer, her);
    } else if (key == 1) {
        wind_set_mean(&sim->wind, vec2_rot(sim->wind.mean_mps, PI_F / 2));
    } else if (key == 2) {
        const Vec2 first = vec2_add(her, vec2_scale(right, ROW_AHEAD_M));
        deer_parade(&sim->deer, sim_land(sim), first, vec2_add(first, right), 0);
    } else {
        int32_t next = 0;
        while (next < 2 && sim->deer.parade_mps >= PACES_MPS[next]) {
            next++;
        }
        next = sim->deer.parade_mps >= PACES_MPS[2] ? 0 : next;
        const Vec2 middle = vec2_add(her, vec2_scale(away, PASSES_AHEAD_M));
        deer_parade(&sim->deer, sim_land(sim), vec2_sub(middle, vec2_scale(right, PASSES_M)),
                    vec2_add(middle, vec2_scale(right, PASSES_M)), PACES_MPS[next]);
    }
}
