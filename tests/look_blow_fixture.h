/* look_blow_fixture: what the tests of look_blow share: test_look_blow.c, test_look_blow_marks.c.
 */
#ifndef LOOK_BLOW_FIXTURE_H
#define LOOK_BLOW_FIXTURE_H
#include <math.h>

#include "look_scene.h"
#include "scene.h"

#define SETTLE_STEPS 40
#define DRAW_CUT_STEPS 75

typedef struct {
    Scene scene;
    LookScene look;
    BlowLetter before[BLOW_LETTERS];
    Vec3 before_origin;
    int32_t before_count;
} Yard;

static inline bool yard_setup(Yard *fixture);
static inline void yard_teardown(Yard *fixture);
static inline void step(Yard *yard, bool attack);
static inline void idle(Yard *yard, int32_t steps);
static inline void look_at(Yard *yard, float alpha);
static inline int32_t kind_count(const Yard *yard, float kind);

static inline bool yard_setup(Yard *fixture) {
    const SceneConfig config = {
        .def = scene_find("slash"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look)) {
        return false;
    }
    idle(fixture, SETTLE_STEPS);
    return true;
}

static inline void yard_teardown(Yard *fixture) {
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

static inline void step(Yard *yard, bool attack) {
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = attack;
    scene_step(&yard->scene, &in);
}

static inline void idle(Yard *yard, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        step(yard, false);
    }
}

static inline void look_at(Yard *yard, float alpha) {
    const LookFrom from = {
        &yard->scene.sim, &yard->scene.orbit,    &yard->scene.eye, NIGHT_DARK, alpha,
        16 / 9.0f,        yard->scene.def->dress
    };
    look_scene_collect(&yard->look, &from);
    look_blow_collect(&yard->look, &yard->scene.blow, &yard->scene.sim, true);
}

static inline int32_t kind_count(const Yard *yard, float kind) {
    int32_t count = 0;
    for (int32_t i = 0; i < yard->look.blow.letter_count; i++) {
        count += yard->look.blow.letters[i].white == kind;
    }
    return count;
}
#endif
