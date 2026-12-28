/* trees: their measures, how they swing, and where an island has them */
#include "check.h"

#include <math.h>
#include <stdio.h>

#include "clock.h"
#include "orbit.h"
#include "rng.h"
#include "scene_list.h"
#include "sim.h"
#include "trees.h"

#define SEED 7
#define STEPS_MAX 4000

typedef struct {
    Trees trees;
    Colliders colliders;
    WindField wind;
} Grove;
typedef struct {
    const Sim *sim;
} Island;

static bool grove_setup(Grove *fixture);
static void grove_teardown(Grove *fixture);
static bool island_setup(Island *fixture);
static void island_teardown(Island *fixture);
static Tree post(Vec3 foot);

FIXTURE(Grove, grove_setup, grove_teardown)
FIXTURE(Island, island_setup, island_teardown)

TEST(tree_measures_are_those_of_real_ones) {
    for (int32_t i = 0; i < 400; i++) {
        const TreeSort sort = { (TreeKind)(i % TREE_KINDS), (float)(i % 5) / 4, (uint32_t)i };
        const Tree tree = tree_grown(sort, (Vec3){ 0, 0, 0 });
        const float slender = tree.height_m / (2 * tree.trunk_m);
        CHECK(tree.height_m > 5 && tree.height_m <= 16); /* below the camera at its usual place */
        CHECK(slender > 22 && slender < 60);
        CHECK(tree.crown_m > 0.8f && tree.crown_m < 5);
        CHECK(tree.crown_base_m > 0.1f * tree.height_m);
    }
    const Tree lone = tree_grown((TreeSort){ TREE_PINE, 1, 3 }, (Vec3){ 0, 0, 0 });
    const Tree among = tree_grown((TreeSort){ TREE_PINE, 0, 3 }, (Vec3){ 0, 0, 0 });
    CHECK(lone.height_m < among.height_m);
    CHECK(lone.crown_m > among.crown_m);
    CHECK(lone.crown_base_m < among.crown_base_m);
}

/* 10 m high and 20 cm thick: 0.0766 + 3.12 * 20 / 100 = 0.7006 Hz, 0.4 % slower for its damping */
TEST_F(Grove, tree_that_is_let_go_swings_in_its_own_time) {
    wind_init(&fixture->wind, SEED, (Vec2){ 32, 32 }, (Vec2){ 0, 0 });
    const Tree tree = post((Vec3){ 30, 30, 0 });
    trees_add(&fixture->trees, &tree);
    REQUIRE(trees_settle(&fixture->trees, &fixture->colliders));
    trees_step(&fixture->trees, &fixture->wind, (Vec2){ 32, 32 }, SIM_DT_S);
    fixture->trees.sway[0].tip_m = (Vec2){ 0.5f, 0 };
    int32_t crossings = 0, first = 0, last = 0;
    for (int32_t step = 1; step < STEPS_MAX && crossings < 9; step++) {
        const float before = fixture->trees.sway[0].tip_m.x;
        trees_step(&fixture->trees, &fixture->wind, (Vec2){ 32, 32 }, SIM_DT_S);
        if (before * fixture->trees.sway[0].tip_m.x < 0) {
            first = crossings++ == 0 ? step : first;
            last = step;
        }
    }
    REQUIRE(crossings == 9); /* eight halves of a swing between them */
    CHECK_REL(4.0f / ((float)(last - first) * SIM_DT_S), 0.698f, 0.03f);
}

/* by hand: crown 0.6 * 2 * 2 m * 6 m = 14.4 m2; half a cylinder of 900 kg/m3: 141.4 kg, of which
 * half swings. In 5 m/s: 0.7 * 0.5 * 1.225 * 0.35 * 14.4 * 25 = 54.0 N on 70.7 kg, 0.764 m/s2;
 * (2 pi 0.7006)^2 = 19.38 /s2, so it leans 3.94 cm */
TEST_F(Grove, tree_that_comes_near_leans_already) {
    const Tree tree = post((Vec3){ 30, 30, 0 });
    trees_add(&fixture->trees, &tree);
    REQUIRE(trees_settle(&fixture->trees, &fixture->colliders));
    trees_step(&fixture->trees, &fixture->wind, (Vec2){ 32, 32 }, SIM_DT_S);
    const TreeSway sway = fixture->trees.sway[0];
    const Vec2 wind = wind_at_ref(&fixture->wind, 30, 30);
    const float mps = vec2_len(wind);
    REQUIRE(mps > 1 && mps < 9);
    CHECK_REL(vec2_len(sway.tip_m), 0.0394f * mps * mps / 25, 0.02f);
    CHECK(vec2_dot(sway.tip_m, wind) > 0);
    CHECK_NEAR(sway.prev_tip_m.x, sway.tip_m.x, 1e-9f);
}

TEST_F(Grove, far_trees_rest_until_she_comes) {
    const Tree near = post((Vec3){ 30, 30, 0 }), far = post((Vec3){ 230, 30, 0 });
    trees_add(&fixture->trees, &near);
    trees_add(&fixture->trees, &far);
    REQUIRE(trees_settle(&fixture->trees, &fixture->colliders));
    for (int32_t i = 0; i < 10; i++) {
        trees_step(&fixture->trees, &fixture->wind, (Vec2){ 32, 32 }, SIM_DT_S);
    }
    CHECK_INT(fixture->trees.sway[0].stepped, fixture->trees.steps);
    CHECK_INT(fixture->trees.sway[1].stepped, 0);
    CHECK_NEAR(fixture->trees.items[1].foot.x, 230, 1e-6f); /* sorted by their squares */
}

TEST_F(Grove, trunk_stops_what_runs_into_it) {
    const Tree tree = post((Vec3){ 30, 30, 0 });
    trees_add(&fixture->trees, &tree);
    REQUIRE(trees_settle(&fixture->trees, &fixture->colliders));
    CHECK_INT(fixture->colliders.count, 1);
    const ShapePath path = { { 28, 30, 1 }, { 4, 0, 0 }, 0.3f };
    ColliderHit hit;
    REQUIRE(colliders_sweep(&fixture->colliders, &path, 1, &hit));
    CHECK_NEAR(hit.share, (2 - 0.3f - 0.1f) / 4, 0.01f);
}

TEST_F(Grove, no_room_is_counted_and_not_written_past) {
    const Tree tree = post((Vec3){ 30, 30, 0 });
    for (int32_t i = 0; i < fixture->trees.capacity + 3; i++) {
        trees_add(&fixture->trees, &tree);
    }
    CHECK_INT(fixture->trees.count, fixture->trees.capacity);
    CHECK_INT(fixture->trees.left_out, 3);
}

TEST_F(Island, trees_stand_only_where_they_may) {
    const Trees *trees = &fixture->sim->trees;
    const Biomes *biomes = &fixture->sim->biomes;
    const Village *village = &fixture->sim->village;
    const Waterfall *fall = &fixture->sim->waterfall;
    REQUIRE(village->is_there && fall->is_there);
    int32_t wrong = 0, too_near = 0;
    for (int32_t i = 0; i < trees->count; i++) {
        const Vec2 at = { trees->items[i].foot.x, trees->items[i].foot.y };
        const Biome biome = biomes_at(biomes, at.x, at.y);
        wrong += biome != BIOME_FOREST && biome != BIOME_MEADOW && biome != BIOME_WETLAND &&
                 biome != BIOME_VILLAGE;
        too_near += vec2_len(vec2_sub(at, (Vec2){ ISLAND_HOME_X_M, ISLAND_HOME_Y_M })) < 14 ||
                    village_covers(village, at, 1.0f) ||
                    vec2_len(vec2_sub(at, (Vec2){ fall->lip.x, fall->lip.y })) < 16;
        CHECK_NEAR(trees->items[i].foot.z, terrain_height(&fixture->sim->terrain, at.x, at.y),
                   1e-4f);
    }
    CHECK_INT(wrong, 0);
    CHECK_INT(too_near, 0);
    CHECK_INT(trees->left_out, 0);
    /* one trunk for each, after all that was solid before; then the village's lanterns and the
     * two fire bowls at its torii */
    CHECK_INT(fixture->sim->colliders.id_end - village->end_collider,
              trees->count + village->post_count + (village->has_torii ? 2 : 0));
}

TEST_F(Island, she_can_pass_between_any_two) {
    const Trees *trees = &fixture->sim->trees;
    int32_t narrow = 0;
    for (int32_t i = 0; i < trees->count; i++) {
        const Tree *a = &trees->items[i];
        for (int32_t k = i + 1; k < trees->count; k++) {
            const Tree *b = &trees->items[k];
            const Vec2 way = { a->foot.x - b->foot.x, a->foot.y - b->foot.y };
            narrow += vec2_len(way) < a->trunk_m + b->trunk_m + 1.0f;
        }
    }
    CHECK_INT(narrow, 0);
}

/* The table of the biomes gives the most there may be. Paths, water, steep ground and the loose
 * edge leave some six in ten of that, and their crowns already close over most of the ground. */
TEST_F(Island, forest_is_thick_and_the_meadow_is_not) {
    const Trees *trees = &fixture->sim->trees;
    const Biomes *biomes = &fixture->sim->biomes;
    int32_t area_m2[BIOME_COUNT] = { 0 }, grown[BIOME_COUNT] = { 0 }, kinds[TREE_KINDS] = { 0 };
    for (int32_t y = 0; y < fixture->sim->terrain.posts_y; y++) {
        for (int32_t x = 0; x < fixture->sim->terrain.posts_x; x++) {
            area_m2[biomes_at(biomes, (float)x, (float)y)]++;
        }
    }
    for (int32_t i = 0; i < trees->count; i++) {
        grown[biomes_at(biomes, trees->items[i].foot.x, trees->items[i].foot.y)]++;
        kinds[trees->items[i].kind]++;
    }
    const float forest = (float)grown[BIOME_FOREST] / (float)area_m2[BIOME_FOREST];
    const float meadow = (float)grown[BIOME_MEADOW] / (float)area_m2[BIOME_MEADOW];
    printf("    %d trees: %d %d %d %d; forest %.4f, meadow %.4f per m2\n", trees->count, kinds[0],
           kinds[1], kinds[2], kinds[3], (double)forest, (double)meadow);
    const float most = BIOME_DENSITY[BIOME_FOREST].trees_per_m2;
    CHECK(forest > 0.5f * most && forest < most);
    CHECK(meadow > 0.0008f && meadow < 0.1f * forest);
    for (int32_t kind = 0; kind < TREE_WEEPING; kind++) { /* that one is only planted by people */
        CHECK(kinds[kind] > trees->count / 20);
    }
}

/* She walks along the paths: now and then a top comes in at the lower edge of the picture. */
TEST_F(Island, tops_stand_at_the_lower_edge_beside_paths) {
    const Sim *sim = fixture->sim;
    int32_t points = 0, framed = 0;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        const PathSpan way = sim->biomes.paths[p];
        for (int32_t i = way.first; i < way.first + way.count; i++) {
            const Vec2 on = sim->biomes.path_points[i];
            const float on_m = terrain_height(&sim->terrain, on.x, on.y);
            const Orbit usual = orbit_start((Vec3){ on.x, on.y, on_m });
            const OrbitView view = orbit_view(&usual, &sim->terrain, 1);
            bool is_framed = false;
            for (int32_t t = 0; t < sim->trees.count; t++) {
                const Tree *tree = &sim->trees.items[t];
                const Vec3 top = vec3_add(tree->foot, (Vec3){ 0, 0, tree->height_m });
                const Vec3 off = vec3_sub(top, view.eye);
                const float ahead = vec3_dot(off, view.fwd);
                const float up = vec3_dot(off, view.up) / (ahead * ORBIT_HALF_VIEW);
                const float aside = vec3_dot(off, view.right) / (ahead * ORBIT_HALF_VIEW);
                is_framed |= ahead > 4 && ahead < 18 && up > -1 && up < -0.3f &&
                             fabsf(aside) < 1.8f;
            }
            points++;
            framed += is_framed;
        }
    }
    printf("    %d of %d places on paths\n", framed, points);
    CHECK(framed > points / 10 && framed < points * 2 / 3);
}

TEST_F(Island, same_seed_plants_the_same_trees) {
    Trees again;
    REQUIRE(trees_init(&again, TREES_DEFAULT_CAPACITY));
    Colliders colliders;
    REQUIRE(colliders_init(&colliders, TREES_DEFAULT_CAPACITY));
    const Vec2 home = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    const uint32_t seed = rng_stream_seed(SEED, RNG_STREAM_TREES);
    const Village *village = &fixture->sim->village;
    const Waterfall *fall = &fixture->sim->waterfall;
    trees_plant(&again, sim_land(fixture->sim), &(TreesPlan){ seed, home, village, fall });
    CHECK(trees_settle(&again, &colliders));
    CHECK(trees_hash(&again) == trees_hash(&fixture->sim->trees));
    again.count = 0;
    trees_plant(&again, sim_land(fixture->sim), &(TreesPlan){ seed + 1, home, village, fall });
    CHECK(trees_hash(&again) != trees_hash(&fixture->sim->trees));
    trees_shutdown(&again);
    colliders_shutdown(&colliders);
}

static bool grove_setup(Grove *fixture) {
    wind_init(&fixture->wind, SEED, (Vec2){ 32, 32 }, (Vec2){ 4, 0 });
    return trees_init(&fixture->trees, 16) && colliders_init(&fixture->colliders, 16);
}

static void grove_teardown(Grove *fixture) {
    trees_shutdown(&fixture->trees);
    colliders_shutdown(&fixture->colliders);
}

/* Building it takes most of a second, and none of these tests changes it: one for all of them. */
static bool island_setup(Island *fixture) {
    static Sim island;
    static bool is_built;
    const SimConfig config = { .seed = SEED, .ground = SIM_GROUND_ISLAND };
    if (!is_built) {
        if (!sim_init(&island, &config)) {
            return false;
        }
        scene_island_setup(&island);
        is_built = true;
    }
    fixture->sim = &island;
    return true;
}

static void island_teardown(Island *fixture) {
    (void)fixture;
}

/* round numbers */
static Tree post(Vec3 foot) {
    return (Tree){ .foot = foot,
                   .height_m = 10,
                   .trunk_m = 0.1f,
                   .crown_m = 2,
                   .crown_base_m = 4,
                   .seed = 1,
                   .kind = TREE_PINE };
}
