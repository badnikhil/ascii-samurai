/* the ground and the fresh water of the island as the 3D picture reads them, and how she stands in
 * the water */
#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ground_material.h"
#include "look_grain.h"
#include "look_scene.h"
#include "scene.h"
#include "water_beds.h"

#define POOL_ENDS_M 9.0f /* from the lip of the waterfall */
#define DEPTH_STEP_M (LOOK_DEEP_M / INT16_MAX)
#define CHEST_M 1.1f

typedef struct {
    Scene scene;
    LookScene look;
} Island;

static bool island_setup(Island *fixture);
static void island_teardown(Island *fixture);
static void collect(Island *fixture);
static void level_does_not_jump_beside(const LookLand *land);
static void rivers_run(const Sim *sim, const LookLand *land);
static float depth_m(const LookLand *land, int32_t post);
static int32_t deepest_of_the_pond(const LookLand *land);
static float lowest_of_her(const LookScene *look);

FIXTURE(Island, island_setup, island_teardown)

TEST_F(Island, pond_is_level_and_stands_and_rivers_run) {
    const LookLand *land = &fixture->look.land;
    int32_t pond = 0, running = 0, trodden = 0;
    float fastest_mps = 0;
    for (int32_t post = 0; post < land->cols * land->rows; post++) {
        const LookWater w = land->water[post];
        const float mps = hypotf(w.flow_x, w.flow_y) * (LOOK_FAST_MPS / INT16_MAX);
        const float level_m = land->height[post] + depth_m(land, post);
        const bool is_wet = w.depth > 0;
        pond += is_wet && fabsf(level_m - land->pond_level_m) < 2 * DEPTH_STEP_M && mps == 0;
        running += is_wet && mps > 0.15f;
        trodden += w.way < 0 && land->ground[post] == GROUND_TRODDEN;
        fastest_mps = fmaxf(fastest_mps, mps);
    }
    CHECK(pond > 500 && running > 500 && trodden > 500);
    CHECK(fastest_mps < 1.01f); /* or the signs of a river would leave their squares */
    level_does_not_jump_beside(land);
    rivers_run(&fixture->scene.sim, land);
    const uint32_t made = land->made;
    collect(fixture);
    CHECK_INT(land->made, made); /* worked out once */
}

TEST(water_carries_her_only_where_it_is_deeper_than_her_chest) {
    CHECK(look_carried_m(10, 9) == 0); /* above it */
    CHECK(look_carried_m(10, 10.8f) == 0);
    CHECK_NEAR(look_carried_m(10, 10 + CHEST_M), 0, 1e-5f);
    CHECK_NEAR(look_carried_m(10, 13), 3 - CHEST_M, 1e-5f);
}

/* in the picture alone: the simulation has no water */
TEST_F(Island, she_is_carried_in_the_sea_and_the_world_does_not_know) {
    Sim *sim = &fixture->scene.sim;
    const Terrain *t = &sim->terrain;
    int32_t post = 0;
    while (post < t->posts_x * t->posts_y && t->height[post] > t->sea_level_m - 3) {
        post++;
    }
    REQUIRE(post < t->posts_x * t->posts_y);
    CHECK_NEAR(lowest_of_her(&fixture->look), fixture->look.her.z, 0.15f);
    sim_place_hero(sim, (Vec2){ (float)(post % t->posts_x), (float)(post / t->posts_x) });
    const uint32_t before = sim_hash(sim);
    collect(fixture);
    const LookScene *look = &fixture->look;
    CHECK_NEAR(look->her.z, t->sea_level_m - CHEST_M, 0.01f);
    CHECK_NEAR(lowest_of_her(look), look->her.z, 0.15f); /* and her body with her */
    CHECK(sim->world.ents[sim->hero_entity].pos.z < t->sea_level_m - 2.5f);
    CHECK(sim_hash(sim) == before);
}

/* it is laid down again and again: a seam would be a line across the land */
TEST(noise_of_the_ground_comes_round_without_a_seam) {
    uint8_t *texels = look_grain_make(), *again = look_grain_make();
    REQUIRE(texels && again);
    CHECK(memcmp(texels, again, (size_t)GRAIN_TEXELS * GRAIN_TEXELS * 4) == 0);
    for (int32_t channel = 0; channel < 2; channel++) {
        int32_t at_seam = 0, inside = 0;
        for (int32_t y = 0; y < GRAIN_TEXELS; y++) {
            const uint8_t *row = texels + (size_t)y * GRAIN_TEXELS * 4 + channel;
            at_seam += abs(row[0] - row[(GRAIN_TEXELS - 1) * 4]);
            inside += abs(row[GRAIN_TEXELS / 2 * 4] - row[(GRAIN_TEXELS / 2 - 1) * 4]);
        }
        CHECK(inside > 0 && at_seam < 2 * inside);
    }
    free(texels);
    free(again);
}

/* downhill, and all the way into the sea: nowhere does fresh water stand but in the pond
 * and in the pool of the waterfall */
static void rivers_run(const Sim *sim, const LookLand *land) {
    const Terrain *t = &sim->terrain;
    int32_t standing = 0, down = 0, up = 0, mouths = 0;
    float highest_step_m = 0;
    for (int32_t post = 0; post < land->cols * land->rows; post++) {
        const LookWater w = land->water[post];
        const float level_m = land->height[post] + depth_m(land, post);
        const float mps = hypotf(w.flow_x, w.flow_y) * (LOOK_FAST_MPS / INT16_MAX);
        const int32_t x = post % land->cols, y = post / land->cols;
        if (w.depth <= 0 || level_m < t->sea_level_m + 0.03f || x < 4 || y < 4 ||
            x >= land->cols - 4 || y >= land->rows - 4 ||
            fabsf(level_m - land->pond_level_m) < 2 * DEPTH_STEP_M) {
            continue;
        }
        const Vec2 from_lip = waterfall_local(&sim->waterfall, (Vec2){ (float)x, (float)y });
        if (mps < 0.1f && sim->waterfall.is_there && vec2_len(from_lip) < POOL_ENDS_M) {
            continue;
        }
        standing += mps < 0.1f; /* STILL_MPS in common.glsl */
        const float to_m = 4 / fmaxf(hypotf(w.flow_x, w.flow_y), 1);
        const int32_t there = x + (int32_t)lroundf(w.flow_x * to_m) +
                              (y + (int32_t)lroundf(w.flow_y * to_m)) * land->cols;
        const float there_m = land->height[there] + depth_m(land, there);
        down += land->water[there].depth > 0 && there_m < level_m;
        up += land->water[there].depth > 0 && there_m > level_m;
        const int32_t beside[4] = { post - 1, post + 1, post - land->cols, post + land->cols };
        for (int32_t i = 0; i < 4; i++) {
            const int32_t next = beside[i];
            if (land->height[next] < t->sea_level_m &&
                river_level_m(t, (Vec2){ (float)(next % land->cols),
                                         (float)(next / land->cols) }) <= t->sea_level_m) {
                mouths++;
                highest_step_m = fmaxf(highest_step_m, level_m - t->sea_level_m);
            }
        }
    }
    CHECK_INT(standing, 0);
    CHECK(down > 1000 && up < down / 20);
    CHECK(mouths > 10 && highest_step_m < 0.2f);
}

/* the mirror of the pond hangs on this level: a jump would be seen */
static void level_does_not_jump_beside(const LookLand *land) {
    const int32_t post = deepest_of_the_pond(land);
    Vec3 at = { (float)(post % land->cols), (float)(post / land->cols), land->height[post] };
    float level_m = 0, last_m = 0;
    REQUIRE(look_land_level_near(land, at, &last_m));
    CHECK_NEAR(last_m, land->pond_level_m, 2 * DEPTH_STEP_M);
    int32_t steps = 0;
    for (; steps < 4000 && look_land_level_near(land, at, &level_m); steps++) {
        CHECK_NEAR(level_m, last_m, 0.03f); /* metres, while she goes 5 cm */
        last_m = level_m;
        at.x += 0.05f;
    }
    CHECK(steps > 100 && steps < 4000); /* and it ends somewhere on dry land */
}

static float depth_m(const LookLand *land, int32_t post) {
    return (float)land->water[post].depth * DEPTH_STEP_M;
}

static int32_t deepest_of_the_pond(const LookLand *land) {
    int32_t best = 0;
    for (int32_t post = 0; post < land->cols * land->rows; post++) {
        const float level_m = land->height[post] + depth_m(land, post);
        if (fabsf(level_m - land->pond_level_m) < 2 * DEPTH_STEP_M &&
            land->water[post].depth > land->water[best].depth) {
            best = post;
        }
    }
    return best;
}

static float lowest_of_her(const LookScene *look) {
    float low_m = INFINITY;
    for (int32_t i = 0; i < look->hero.vertex_count; i++) {
        low_m = fminf(
            low_m,
            form_carried(&look->bones, &look->hero.vertices[i], look->hero.vertices[i].pos, 1).z);
    }
    return low_m + look->origin.z;
}

static bool island_setup(Island *fixture) {
    const SceneConfig config = {
        .def = scene_find("island"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look)) {
        return false;
    }
    collect(fixture);
    return true;
}

static void island_teardown(Island *fixture) {
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

static void collect(Island *fixture) {
    const Scene *s = &fixture->scene;
    const LookFrom from = {
        &s->sim, &s->orbit, &s->eye, NIGHT_DARK, 0.5f, 16.0f / 9, s->def->dress
    };
    look_scene_collect(&fixture->look, &from);
}
