/* The bamboo of the real island, in the whole simulation. The island takes long to make: so one
 * test asks several things of it. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bamboo.h"
#include "hero_body.h"
#include "sim.h"

#define STEPS_PER_S 60
#define SUMMER_DAY 186
#define SHOOTS_DAY 120
#define NOON_S (12.0 * 3600)
#define COMES_FROM_M 1.5f
#define KNOCKS_ON 12 /* so many culms, and so many shoots */

typedef struct {
    Sim *sim; /* too large for the stack */
} Island;

static bool island_setup(Island *fixture);
static void island_teardown(Island *fixture);
static bool is_alone(const Bamboo *bamboo, int32_t culm);
static float nearest_on_a_walk_m(Sim *sim, const BambooCulm *to);

FIXTURE(Island, island_setup, island_teardown)

/* her legs, the path of the island through its grove, and what stands beside it */
TEST_F(Island, she_walks_through_the_grove_and_every_culm_has_its_foot_on_the_ground) {
    static const Vec2 WAY[] = { { 438, 436 }, { 440, 430 }, { 442, 426 }, { 444, 424 },
                                { 447, 420 }, { 450, 416 }, { 454, 413 }, { 458, 410 } };
    Sim *sim = fixture->sim;
    const Bamboo *bamboo = &sim->bamboo;
    CHECK(bamboo->count > 8000 && bamboo->count < BAMBOO_MAX);
    CHECK_INT(sim->colliders.dropped_adds, 0);
    float lowest_m = 1e9f, highest_m = 0;
    for (int32_t i = 0; i < bamboo->count; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        CHECK_NEAR(culm->ground_m, terrain_height(&sim->terrain, culm->x_m, culm->y_m), 1e-4);
        lowest_m = fminf(lowest_m, culm->ground_m);
        highest_m = fmaxf(highest_m, culm->ground_m);
    }
    CHECK(highest_m > lowest_m + 3); /* else the above says nothing */
    sim_place_hero(sim, WAY[0]);
    const Entity *she = &sim->world.ents[sim->hero_entity];
    size_t next = 1;
    for (int32_t step = 0; step < 60 * STEPS_PER_S && next < sizeof WAY / sizeof WAY[0]; step++) {
        const Vec2 to = { WAY[next].x - she->pos.x, WAY[next].y - she->pos.y };
        next += vec2_len(to) < 0.8f;
        Input in = input_neutral();
        in.move = vec2_norm(to);
        sim_step(sim, &in);
    }
    CHECK_INT(next, sizeof WAY / sizeof WAY[0]);
}

TEST_F(Island, culms_and_tall_shoots_stop_her) {
    Sim *sim = fixture->sim;
    int32_t culms = 0, shoots = 0;
    sim_set_calendar(sim, SHOOTS_DAY, NOON_S);
    for (int32_t i = 0; i < sim->bamboo.count && culms + shoots < 2 * KNOCKS_ON; i++) {
        const BambooCulm *culm = &sim->bamboo.culms[i];
        int32_t *of_its_kind = bamboo_is_shoot(culm) ? &shoots : &culms;
        if (*of_its_kind == KNOCKS_ON || culm->height_m < 0.6f || !is_alone(&sim->bamboo, i)) {
            continue;
        }
        ++*of_its_kind;
        CHECK_NEAR(nearest_on_a_walk_m(sim, culm), culm->radius_m + HERO_RADIUS_M, 0.02);
        const Shape shape = colliders_get(&sim->colliders, culm->collider)->shape;
        CHECK(shape.z1 > culm->ground_m + 0.55f * culm->height_m); /* into its leaves */
    }
    CHECK_INT(culms, KNOCKS_ON);
    CHECK_INT(shoots, KNOCKS_ON);
}

/* The tops are heavy: they do not whip. */
TEST_F(Island, grove_sways_with_the_simulation_and_is_in_its_hash) {
    Sim *sim = fixture->sim;
    Bamboo *bamboo = &sim->bamboo;
    static float before[BAMBOO_MAX];
    float fastest_mps = 0;
    int32_t moved = 0;
    const Input still = input_neutral();
    memcpy(before, bamboo->lean_x, sizeof before);
    for (int32_t step = 0; step < 30 * STEPS_PER_S; step++) {
        wind_set_mean(&sim->wind, (Vec2){ 8, 0 });
        sim_step(sim, &still);
        for (int32_t i = 0; i < bamboo->count; i++) {
            const float rate = hypotf(bamboo->rate_x[i], bamboo->rate_y[i]);
            fastest_mps = fmaxf(fastest_mps, rate * bamboo->culms[i].height_m / 3);
        }
    }
    for (int32_t i = 0; i < bamboo->count; i++) {
        moved += before[i] != bamboo->lean_x[i];
    }
    printf("    %d culms moved, the fastest top with %.2f m/s\n", moved, (double)fastest_mps);
    CHECK(moved > 500);
    CHECK(fastest_mps > 0.5f && fastest_mps < 4);
    const uint32_t hash = sim_hash(sim);
    bamboo->rate_x[0] += 1e-3f;
    CHECK(sim_hash(sim) != hash);
}

static bool island_setup(Island *fixture) {
    static Sim sim;
    fixture->sim = &sim;
    if (!sim_init(&sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND })) {
        return false;
    }
    sim_set_hero(&sim, world_add_entity(&sim.world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(&sim, (Vec2){ 452, 440 }); /* where it is thickest */
    sim_set_calendar(&sim, SUMMER_DAY, NOON_S);
    return true;
}

static void island_teardown(Island *fixture) {
    if (fixture->sim) {
        sim_shutdown(fixture->sim);
    }
}

/* no other where she comes from and goes round it */
static bool is_alone(const Bamboo *bamboo, int32_t culm) {
    const BambooCulm *of = &bamboo->culms[culm];
    for (int32_t i = 0; i < bamboo->count; i++) {
        const float dx = bamboo->culms[i].x_m - of->x_m, dy = bamboo->culms[i].y_m - of->y_m;
        if (i != culm && dx > -COMES_FROM_M - 0.4f && dx < 0.6f && fabsf(dy) < 0.6f) {
            return false;
        }
    }
    return true;
}

/* how near her middle comes to its axis when she walks straight at it, for two seconds */
static float nearest_on_a_walk_m(Sim *sim, const BambooCulm *to) {
    const Entity *she = &sim->world.ents[sim->hero_entity];
    float nearest_m = COMES_FROM_M;
    sim_place_hero(sim, (Vec2){ to->x_m - COMES_FROM_M, to->y_m });
    for (int32_t step = 0; step < 2 * STEPS_PER_S; step++) {
        Input in = input_neutral();
        in.move = (Vec2){ 1, 0 };
        sim_step(sim, &in);
        nearest_m = fminf(nearest_m, hypotf(she->pos.x - to->x_m, she->pos.y - to->y_m));
    }
    return nearest_m;
}
