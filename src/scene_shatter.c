/* scene shatter: the village of the island by its well, where jars of clay stand full of water, and
 * a stone lantern beside a path under a young pine that leans over it: it comes down on the lantern
 * at one good cut. */
#include "scene_list.h"
#include "village_jars.h"

#define SUMMER_DAY 172
#define DUSK_S (19.2 * 3600)
#define YOUNG_PINE_M 7.6f
#define YOUNG_TRUNK_M 0.072f
#define LEANS_M 1.3f
#define FROM_JARS_M 1.6f /* she stands so far from the middle of the row */

static void setup(Sim *sim);
static void placed(Sim *sim);

const SceneDef scene_shatter = {
    .name = "shatter",
    .summary = "jars by the village well: C + J goes through three at once, Y and F shoot at the fourth",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = placed,
    .places = { { "home", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
    .seen_from = { 35, 22, 13 },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static const PlacedProp *first_of(const Sim *sim, const VillageProp *what, int32_t nth) {
    for (int32_t i = 0; i < sim->village.prop_count; i++) {
        if (sim->village.props[i].what == what && nth-- == 0) {
            return &sim->village.props[i];
        }
    }
    return NULL;
}

/* the tree nearest to it, younger and leaning over it */
static void lean_a_tree(Sim *sim, Vec2 lantern) {
    Tree *nearest = NULL;
    float near_m = INFINITY;
    for (int32_t i = 0; i < sim->trees.count; i++) {
        Tree *tree = &sim->trees.items[i];
        const float far_m = hypotf(tree->foot.x - lantern.x, tree->foot.y - lantern.y);
        if (far_m < near_m) {
            near_m = far_m;
            nearest = tree;
        }
    }
    if (nearest) {
        const Vec2 over = { lantern.x - nearest->foot.x, lantern.y - nearest->foot.y };
        nearest->leans_m = vec2_scale(vec2_norm(over), LEANS_M);
        nearest->crown_base_m *= YOUNG_PINE_M / nearest->height_m;
        nearest->crown_m *= YOUNG_PINE_M / nearest->height_m;
        nearest->height_m = YOUNG_PINE_M;
        nearest->trunk_m = YOUNG_TRUNK_M;
    }
}

static void setup(Sim *sim) {
    scene_island_setup(sim);
    sim_set_calendar(sim, SUMMER_DAY, DUSK_S);
    const PlacedProp *lantern = first_of(sim, &VILLAGE_STONE_LANTERN, 0);
    if (lantern) {
        lean_a_tree(sim, lantern->plot.at_m);
    }
}

/* before the row, on the open side, and turned to it */
static void placed(Sim *sim) {
    const PlacedProp *from = first_of(sim, &VILLAGE_WATER_JAR, 0);
    const PlacedProp *to = first_of(sim, &VILLAGE_WATER_JAR, 2);
    if (from && to) {
        const Vec2 row = vec2_norm(vec2_sub(to->plot.at_m, from->plot.at_m));
        const Vec2 middle = vec2_lerp(from->plot.at_m, to->plot.at_m, 0.5f);
        const Vec2 downhill = { -row.y, row.x };
        sim_place_hero(sim, vec2_add(middle, vec2_scale(downhill, FROM_JARS_M)));
        sim->hero.facing_rad = sim->hero.heading_rad = atan2f(-downhill.y, -downhill.x);
    }
}
