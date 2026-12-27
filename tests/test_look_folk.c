/* With threads the picture is the same as without, and what the card keeps of the men is still true
 * when only their places are sent. */
#include "look_folk.h"

#include <string.h>

#include "check.h"
#include "crew.h"
#include "look_scene.h"
#include "scene.h"

#define KEYS 4 /* the last one lets them fall */
#define PICTURES 40

typedef struct {
    Scene scene;
    LookScene alone, shared;
    SolidMesh kept; /* as the card has it */
    uint32_t made;
} Looks;
static bool looks_setup(Looks *fixture);
static void looks_teardown(Looks *fixture);
FIXTURE(Looks, looks_setup, looks_teardown);

static void look_at(Looks *looks, LookScene *look, float alpha) {
    const Scene *scene = &looks->scene;
    const LookFrom from = { &scene->sim, &scene->orbit, &scene->eye,      NIGHT_DARK,
                            alpha,       16 / 9.0f,     scene->def->dress };
    look_scene_collect(look, &from);
}

/* the parts of the vertices that glr_mesh_upload_folk does not send again */
static int32_t stale_count(Looks *looks) {
    const SolidMesh *folk = &looks->shared.folk;
    if (looks->made != looks->shared.folk_places.made) {
        looks->made = looks->shared.folk_places.made;
        memcpy(looks->kept.vertices, folk->vertices,
               (size_t)folk->vertex_count * sizeof *folk->vertices);
        memcpy(looks->kept.indices, folk->indices,
               (size_t)folk->index_count * sizeof *folk->indices);
        looks->kept.vertex_count = folk->vertex_count;
        looks->kept.index_count = folk->index_count;
    }
    int32_t stale = memcmp(looks->kept.indices, folk->indices,
                           (size_t)folk->index_count * sizeof *folk->indices) != 0;
    for (int32_t i = 0; i < folk->vertex_count; i++) {
        const MeshVertex *a = &looks->kept.vertices[i], *b = &folk->vertices[i];
        const MeshMotion *motion = &looks->shared.folk_motion[i];
        stale += memcmp(&a->place, &b->place, sizeof a->place) != 0 ||
                 memcmp(&a->weave, &b->weave, sizeof a->weave) != 0 || a->stuff != b->stuff ||
                 a->part != b->part || a->share != b->share ||
                 memcmp(&motion->pos, &b->pos, sizeof b->pos) != 0 ||
                 memcmp(&motion->normal, &b->normal, sizeof b->normal) != 0;
    }
    return stale;
}

static void check_same(const LookScene *a, const LookScene *b) {
    REQUIRE(a->folk.vertex_count == b->folk.vertex_count);
    CHECK(a->folk.vertex_count > 0);
    CHECK_INT(memcmp(a->folk_motion, b->folk_motion,
                     (size_t)a->folk.vertex_count * sizeof *a->folk_motion),
              0);
    CHECK_INT(memcmp(a->hero_motion, b->hero_motion,
                     (size_t)a->hero.vertex_count * sizeof *a->hero_motion),
              0);
    CHECK_INT(memcmp(a->bones.of, b->bones.of, sizeof a->bones.of), 0);
    CHECK_INT(memcmp(a->grass.near, b->grass.near, LOOK_NEAR_CELLS * sizeof *a->grass.near), 0);
    CHECK_INT(memcmp(a->grass.lean, b->grass.lean, LOOK_NEAR_CELLS * sizeof *a->grass.lean), 0);
    CHECK_INT(memcmp(a->wet, b->wet, LOOK_NEAR_CELLS * sizeof *a->wet), 0);
    CHECK_INT(memcmp(a->wind, b->wind, sizeof a->wind), 0);
    CHECK_INT(memcmp(a->spheres, b->spheres, sizeof a->spheres), 0);
    CHECK_INT(a->tile_count, b->tile_count);
}

TEST_F(Looks, a_picture_is_the_same_with_threads_and_the_card_is_up_to_date) {
    const Input none = input_neutral();
    for (int32_t i = 0; i < KEYS * PICTURES; i++) {
        if (i % PICTURES == 0) {
            fixture->scene.def->on_key(&fixture->scene.sim, i / PICTURES);
        }
        scene_step(&fixture->scene, &none);
        const float alpha = (float)(i % 3) / 2;
        look_at(fixture, &fixture->alone, alpha);
        look_at(fixture, &fixture->shared, alpha);
        check_same(&fixture->alone, &fixture->shared);
        CHECK_INT(stale_count(fixture), 0);
    }
    CHECK(fixture->made < KEYS + 2); /* and it is not sent anew all the time */
}

static bool looks_setup(Looks *fixture) {
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_WORLD, 16 };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->alone) ||
        !look_scene_init(&fixture->shared) || !mesh_init(&fixture->kept, 40000, 200000, 1)) {
        return false;
    }
    fixture->shared.crew = crew_start(3);
    return true;
}

static void looks_teardown(Looks *fixture) {
    crew_end(fixture->shared.crew);
    look_scene_shutdown(&fixture->alone);
    look_scene_shutdown(&fixture->shared);
    mesh_shutdown(&fixture->kept);
    scene_shutdown(&fixture->scene);
}
