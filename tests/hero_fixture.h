/* hero_fixture: what the tests of hero share: test_hero.c, test_hero_slope.c, test_hero_bumps.c. */
#ifndef HERO_FIXTURE_H
#define HERO_FIXTURE_H
#include <math.h>

#include "clock.h"
#include "hero.h"
#include "sim.h"

#define POSTS 128
#define MIDDLE_M 64.0f
#define GRASS_FRICTION 0.65f /* SURFACE_SHORT_GRASS */
#define RUN_TAU_S 0.6f
#define STEP_S SIM_DT_S
#define LONG_STEPS (6 * SIM_HZ)

typedef struct { /* her alone on a plane that rises to the north, on ground of one friction */
    Terrain terrain;
    Colliders colliders; /* none */
    SurfaceProps props;
    Entity body;
    Hero hero;
    float dt_s;
} Walker;

typedef struct {
    Sim sim;
} Field;

static inline bool walker_setup(Walker *w);
static inline void walker_teardown(Walker *w);
static inline bool field_setup(Field *f);
static inline void field_teardown(Field *f);
static inline void tilt(Terrain *t, float rise);
static inline float slope_of(float degrees);
static inline Input keys(float east, float north);
static inline Input run_keys(float east, float north);
static inline void step(Walker *w, const Input *in, int32_t steps);
static inline float speed(const Walker *w);
static inline float seconds_until_speed(Walker *w, const Input *in, float mps);
static inline Entity *she(Field *f);
static inline void field_step(Field *f, const Input *in, int32_t steps);

static inline bool walker_setup(Walker *w) {
    w->props = SURFACE_SHORT_GRASS;
    w->body = (Entity){ .pos = { MIDDLE_M, MIDDLE_M, 0 },
                        .radius_m = HERO_RADIUS_M,
                        .height_m = HERO_HEIGHT_M,
                        .grounded = true };
    w->dt_s = SIM_DT_S;
    hero_init(&w->hero);
    return terrain_init(&w->terrain, POSTS, POSTS) && colliders_init(&w->colliders, 1);
}

static inline void walker_teardown(Walker *w) {
    colliders_shutdown(&w->colliders);
    terrain_shutdown(&w->terrain);
}

static inline bool field_setup(Field *f) {
    if (!sim_init(&f->sim, &(SimConfig){ .seed = 1 })) {
        return false;
    }
    sim_set_hero(&f->sim, world_add_entity(&f->sim.world, (Vec3){ MIDDLE_M, MIDDLE_M, 0 },
                                           HERO_RADIUS_M, HERO_HEIGHT_M));
    Input none = keys(0, 0);
    field_step(f, &none, 1);
    return true;
}

static inline void field_teardown(Field *f) {
    sim_shutdown(&f->sim);
}

static inline void tilt(Terrain *t, float rise) {
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = rise * (float)(i / t->posts_x);
    }
    terrain_update_height_bounds(t);
}

static inline float slope_of(float degrees) {
    return tanf(degrees * PI_F / 180);
}

static inline Input keys(float east, float north) {
    Input in = input_neutral();
    in.move = (Vec2){ east, north };
    return in;
}

static inline Input run_keys(float east, float north) {
    Input in = keys(east, north);
    in.held[ACT_RUN] = true;
    return in;
}

/* what sim_step does with her, on ground and with steps of the test's choice */
static inline void step(Walker *w, const Input *in, int32_t steps) {
    const SurfaceQuery surface = surface_uniform(&w->props);
    for (int32_t i = 0; i < steps; i++) {
        hero_step_control(&w->hero, &w->body, in,
                          &(HeroFooting){ .terrain = &w->terrain,
                                          .surface = &surface,
                                          .dt_s = w->dt_s,
                                          .colliders = &w->colliders });
        entity_step(&w->body, &(EntitySurroundings){ &w->terrain, &w->colliders }, w->dt_s);
        hero_note_motion(&w->hero, &w->body, w->dt_s);
    }
}

static inline float speed(const Walker *w) {
    return hypotf(w->body.vel.x, w->body.vel.y);
}

/* until she has reached it from below or from above, 30 s at most */
static inline float seconds_until_speed(Walker *w, const Input *in, float mps) {
    const bool rises = speed(w) < mps;
    int32_t steps = 0;
    while (steps < 30 * SIM_HZ && (rises ? speed(w) < mps : speed(w) > mps)) {
        step(w, in, 1);
        steps++;
    }
    return (float)steps * w->dt_s;
}

static inline Entity *she(Field *f) {
    return &f->sim.world.ents[f->sim.hero_entity];
}

static inline void field_step(Field *f, const Input *in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(&f->sim, in);
    }
}
#endif
