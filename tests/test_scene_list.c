#include "check.h"

#include <math.h>

#include "scene.h"

#define RUN_STEPS 120

static bool all_finite(const Scene *scene);
static uint32_t hash_after_script(const SceneDef *def);
static bool is_on_ground(const Terrain *terrain, Vec2 at_m);

TEST(scene_find_gives_each_scene_for_its_own_name) {
    for (int32_t i = 0; i < scene_count(); i++) {
        CHECK(scene_find(scene_at(i)->name) == scene_at(i)); /* fails for a name used twice */
    }
}

TEST(scene_find_gives_nothing_for_an_unknown_name) {
    CHECK(scene_find("nosuch") == NULL);
    CHECK(scene_find("") == NULL);
    CHECK(scene_find("cor") == NULL);
}

TEST(every_scene_fills_in_what_the_key_legend_and_the_list_print) {
    for (int32_t i = 0; i < scene_count(); i++) {
        const SceneDef *def = scene_at(i);
        CHECK(def->summary != NULL);
        for (int32_t place = 0; place < SCENE_PLACES; place++) {
            CHECK(def->places[place].name != NULL);
        }
        for (int32_t key = 0; key < SCENE_KEYS; key++) {
            CHECK(!def->key_names[key] || def->on_key);
        }
    }
}

TEST(every_scene_runs_its_script_with_finite_numbers_and_keeps_its_places_on_the_ground) {
    for (int32_t i = 0; i < scene_count(); i++) {
        Scene scene;
        SceneConfig config = { scene_at(i), { .seed = 1 }, VIEW_TOPDOWN, 16.0f };
        REQUIRE(scene_init(&scene, &config));
        for (int32_t place = 0; place < SCENE_PLACES; place++) {
            CHECK(is_on_ground(&scene.sim.terrain, config.def->places[place].at_m));
        }
        Input in;
        for (int32_t step = 0; step < RUN_STEPS; step++) {
            scene_script(&scene, &in);
            scene_step(&scene, &in);
        }
        CHECK_INT(sim_step_count(&scene.sim), RUN_STEPS);
        CHECK(all_finite(&scene));
        scene_shutdown(&scene);
    }
}

TEST(every_scene_ends_in_the_same_state_twice) {
    for (int32_t i = 0; i < scene_count(); i++) {
        CHECK_INT(hash_after_script(scene_at(i)), hash_after_script(scene_at(i)));
    }
}

static bool all_finite(const Scene *scene) {
    const World *world = &scene->sim.world;
    bool finite = isfinite(scene->camera.look_at.x) && isfinite(scene->camera.look_at.y);
    for (int32_t i = 0; i < world->nents; i++) {
        const Entity *e = &world->ents[i];
        finite = finite && isfinite(e->pos.x) && isfinite(e->pos.y) && isfinite(e->pos.z) &&
                 isfinite(e->vel.x) && isfinite(e->vel.y) && isfinite(e->vel.z);
    }
    return finite;
}

static uint32_t hash_after_script(const SceneDef *def) {
    Scene scene;
    if (!CHECK(scene_init(&scene, &(SceneConfig){ def, { .seed = 1 }, VIEW_TOPDOWN, 16.0f }))) {
        return 0;
    }
    Input in;
    for (int32_t step = 0; step < RUN_STEPS; step++) {
        scene_script(&scene, &in);
        scene_step(&scene, &in);
    }
    uint32_t hash = sim_hash(&scene.sim);
    scene_shutdown(&scene);
    return hash;
}

static bool is_on_ground(const Terrain *terrain, Vec2 at_m) {
    return at_m.x >= 0 && at_m.x <= terrain->last_x_m && at_m.y >= 0 && at_m.y <= terrain->last_y_m;
}
