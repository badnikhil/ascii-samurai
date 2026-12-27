/* hero_mesh_fixture: what the tests of hero_mesh share: test_hero_mesh.c, test_hero_mesh_cloth.c.
 */
#ifndef HERO_MESH_FIXTURE_H
#define HERO_MESH_FIXTURE_H
#include "hero_mesh.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define PARTS_MAX 112
#define GALE_MPS 18.0f

/* by the order they are put on in */
enum {
    PART_NECK = 0,
    PART_ROBE = 1,
    PART_WAISTBAND = 5,
    PART_FACE = 8,
    PART_EYE = 19,
    PART_SCARF = 21, /* then its loops, its knot */
    PART_HAND = 26,
    PART_HAKAMA = 38,
    PART_SLEEVE = 39,
    PART_ENDS = 68, /* of the scarf */
    PART_LEG = 70,
    PART_SOCK,
    PART_FOOT,
    PART_BLADE = 82,
    PART_HILT = 84,
    PART_HAT = 91,    /* its frayed rim and two cords; out of sight, as is */
    PART_THROWN = 95, /* a katana that is thrown at her */
    PART_COUNT = 100
};

#define PARTS_OF_A_HAND 6

typedef struct {
    int32_t first_vertex, vertices, first_index, indices;
} Part;

typedef struct {
    Scene scene;
    SolidMesh mesh;
    Part part[PARTS_MAX];
    int32_t part_count, step;
} Studio;

#define SHOW_STEPS 1100

static inline bool studio_open(Studio *s);
static inline void studio_close(Studio *s);
static inline void add_her(SolidMesh *mesh, const Scene *scene);
static inline void put_her_on(Studio *s);
static inline bool next_move(Studio *s, int32_t steps);

static inline bool studio_open(Studio *s) {
    Settings settings;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, VIEW_SIDE, 16 };
    if (!scene_init(&s->scene, &config) || !mesh_init(&s->mesh, 46000, 260000, 1)) {
        return false;
    }
    put_her_on(s);
    return true;
}

static inline void studio_close(Studio *s) {
    mesh_shutdown(&s->mesh);
    scene_shutdown(&s->scene);
}

static inline void add_her(SolidMesh *mesh, const Scene *scene) {
    const Sim *sim = &scene->sim;
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword, NULL, NULL, false };
    mesh_clear(mesh);
    hero_mesh_add(mesh, &her, sim->gait.body.joint[JOINT_PELVIS], 1, NULL, NULL);
}

/* The parts are found by what hangs together: the first index of one is above all before it. */
static inline void put_her_on(Studio *s) {
    add_her(&s->mesh, &s->scene);
    const SolidMesh *m = &s->mesh;
    s->part_count = 0;
    uint32_t beyond = 0;
    for (int32_t i = 0; i < m->index_count; i += 6) {
        if (m->indices[i] >= beyond && s->part_count < PARTS_MAX) {
            s->part[s->part_count++] =
                (Part){ .first_vertex = (int32_t)m->indices[i], .first_index = i };
        }
        beyond = m->indices[i + 5] >= beyond ? m->indices[i + 5] + 1 : beyond;
        Part *part = &s->part[s->part_count - 1];
        part->indices = i + 6 - part->first_index;
        part->vertices = (int32_t)beyond - part->first_vertex;
    }
}

static inline bool next_move(Studio *s, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        const int32_t at = s->step++ % (SHOW_STEPS / 2);
        if (s->step == SHOW_STEPS / 2) {
            wind_set_mean(&s->scene.sim.wind, (Vec2){ 0.6f * GALE_MPS, 0.8f * GALE_MPS });
        }
        Input in = input_neutral();
        if (at > 30 && at < 260) {
            in.move = (Vec2){ cosf(0.02f * (float)at), sinf(0.02f * (float)at) };
            in.held[ACT_RUN] = at > 110;
        }
        in.pressed[ACT_JUMP] = in.held[ACT_JUMP] = at == 200;
        in.pressed[ACT_ATTACK] = at >= 280 && at < 460 && at % 36 == 28;
        in.pressed[ACT_SHEATHE] = at == 480;
        scene_step(&s->scene, &in);
    }
    put_her_on(s);
    return s->step <= SHOW_STEPS;
}
#endif
