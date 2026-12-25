/* grass_bodies_fixture: what the tests of grass_bodies share: test_grass_bodies.c,
 * test_grass_treads.c. */
#ifndef GRASS_BODIES_FIXTURE_H
#define GRASS_BODIES_FIXTURE_H
#include <math.h>
#include <stdio.h>

#include "grass_bodies.h"
#include "grass_contact.h"
#include "grass_fixture.h"
#include "grass_trail.h"

#define SEED 21
#define WORLD_POSTS 96
#define LEG_RADIUS_M 0.15f
#define PERSON_M 1.65f
#define STONE_RADIUS_M 0.05f
#define STONE_KG 1.4f

/* neither starts at the world's corner; the active rect reaches over the lawn on every side and
 * leaves the north of the field asleep */
static const GroundRect LAWN = { 128, 96, 192, 144 };

static const GroundRect FIELD = { 32, 16, 320, 368 };

static const Vec2 FOCUS = { 40.0f, 30.0f };

static const GroundCell PROBE = { 163, 121 }; /* its middle is (40.875, 30.375) */

static const GroundCell SLEEPER = { 163, 330 };

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
} Lawn;

typedef Lawn Field;

typedef struct { /* a body that moves evenly */
    Vec2 from, vel_mps;
    float radius_m, height_m;
} Walk;

static inline bool lawn_setup(Lawn *fixture);
static inline bool field_setup(Field *fixture);
static inline void lawn_teardown(Lawn *fixture);
static inline bool start(Lawn *lawn, GroundRect extent);
static inline BodyProxy post_at(Vec2 at, Vec2 vel_mps);
static inline BodyProxy ball_at(Vec2 at, float up_m);
static inline void step_with(Lawn *lawn, const BodyProxy *body, Vec2 held_at);
static inline void walk(Lawn *lawn, Walk how, float for_s);
static inline GrassTread foot_at(Vec2 at, float pressure_pa);
static inline Vec2 beside(Vec2 lean, float length_m, const GrassObstacle *o);
static inline double lying(const Lawn *lawn, GroundCell cell);
static inline double wear(const Lawn *lawn, GroundCell cell);

static inline bool lawn_setup(Lawn *fixture) {
    return start(fixture, LAWN);
}

static inline bool field_setup(Field *fixture) {
    return start(fixture, FIELD);
}

static inline void lawn_teardown(Lawn *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

/* uncut grass of 50 cm everywhere, upright */
static inline bool start(Lawn *lawn, GroundRect extent) {
    clock_init(&lawn->clock);
    if (!terrain_init(&lawn->terrain, WORLD_POSTS, WORLD_POSTS) ||
        !ground_init(&lawn->grid, extent, &lawn->clock) ||
        !grass_init(&lawn->grass, &lawn->grid, SEED)) {
        return false;
    }
    plant_evenly(&lawn->grass, 50, 50);
    lawn->grass.is_sown = true;
    ground_step(&lawn->grid, FOCUS, &lawn->clock);
    grass_step(&lawn->grass, SIM_DT_S);
    return true;
}

static inline BodyProxy post_at(Vec2 at, Vec2 vel_mps) {
    return (
        BodyProxy){ { at.x, at.y, 0 }, { vel_mps.x, vel_mps.y, 0 }, LEG_RADIUS_M, PERSON_M, 55 };
}

static inline BodyProxy ball_at(Vec2 at, float up_m) {
    return (BodyProxy){
        { at.x, at.y, up_m }, { 0, 0, 0 }, STONE_RADIUS_M, 2 * STONE_RADIUS_M, STONE_KG
    };
}

/* a step of the sway and of one body, or none, with all grass held at a lean as by the wind */
static inline void step_with(Lawn *lawn, const BodyProxy *body, Vec2 held_at) {
    grass_set_target(&lawn->grass, held_at);
    grass_step(&lawn->grass, SIM_DT_S);
    grass_step_bodies(
        &lawn->grass,
        &(GrassTouch){ .terrain = &lawn->terrain, .bodies = body, .body_count = body != NULL },
        SIM_DT_S);
}

static inline void walk(Lawn *lawn, Walk how, float for_s) {
    Vec2 at = how.from;
    for (int32_t i = 0; i < (int32_t)(for_s * SIM_HZ); i++) {
        BodyProxy body = post_at(at, how.vel_mps);
        body.radius_m = how.radius_m;
        body.height_m = how.height_m;
        step_with(lawn, &body, (Vec2){ 0, 0 });
        at = vec2_add(at, vec2_scale(how.vel_mps, SIM_DT_S));
    }
}

static inline GrassTread foot_at(Vec2 at, float pressure_pa) {
    return (GrassTread){ at, { 1, 0 }, 0.15f, pressure_pa };
}

/* of a rod with its foot at the origin that has nowhere to go back to */
static inline Vec2 beside(Vec2 lean, float length_m, const GrassObstacle *o) {
    return grass_lean_beside(&(GrassRod){ { 0, 0 }, length_m, lean, lean }, o);
}

static inline double lying(const Lawn *lawn, GroundCell cell) {
    const int32_t i = ground_index(&lawn->grid, cell.ix, cell.iy);
    return (double)grass_lying_share(lawn->grass.lying[i]);
}

static inline double wear(const Lawn *lawn, GroundCell cell) {
    return lawn->grass.wear[ground_index(&lawn->grid, cell.ix, cell.iy)] / 255.0;
}
#endif
