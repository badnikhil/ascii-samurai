/* The people of the village of seed 7 through parts of their day, without the rest of the sim: they
 * are given an hour and some rain, and are watched. */
#include "check.h"

#include <math.h>

#include "scene_list.h"
#include "sim.h"
#include "villager_day.h"

#define DAY 186.0
#define HOUR_STEPS (60 * SIM_HZ)
#define SINKS_IN_M 0.06f /* between two posts of a wall, see village.md */

typedef struct {
    Sim sim;
    VillagersAround around;
} Hours;

static bool hours_setup(Hours *h);
static void hours_teardown(Hours *h);
static void go_to(Hours *h, double hour);
static void step(Hours *h);
static float inside_solid_m(const Hours *h, const Villager *v);
static int32_t out_of_doors(const Hours *h);

FIXTURE(Hours, hours_setup, hours_teardown)

TEST_F(Hours, from_every_house_a_way_that_touches_nothing_leads_to_the_well) {
    const VillageWays *ways = &fixture->sim.ways;
    const int32_t well = village_spot_of(ways, SPOT_WELL, -1, 0);
    REQUIRE(well >= 0);
    for (int32_t i = 0; i < fixture->sim.villagers.count; i++) {
        const Villager *v = &fixture->sim.villagers.all[i];
        if (v->day.stage == DAY_NONE) {
            continue;
        }
        const int32_t to = ways->spot[well].node;
        int32_t at = ways->spot[v->day.home].node, pieces = 0;
        for (; at != to && pieces < WAYS_NODES_MAX; pieces++) {
            const int32_t next = ways->next[at][to];
            REQUIRE(next != WAYS_NOWHERE);
            for (int32_t k = 0; k <= 40; k++) {
                const Vec2 p = vec2_lerp(ways->node[at], ways->node[next], (float)k / 40);
                Villager there = { .body = v->body };
                there.body.pos =
                    (Vec3){ p.x, p.y, terrain_height(&fixture->sim.terrain, p.x, p.y) };
                CHECK_NEAR(inside_solid_m(fixture, &there), 0, 1e-6f);
            }
            at = next;
        }
        CHECK(pieces < 40);
    }
}

TEST_F(Hours, they_leave_in_the_morning_and_are_in_by_night_and_go_through_nothing) {
    go_to(fixture, 5.4);
    CHECK_INT(out_of_doors(fixture), 0);
    int32_t most = 0;
    for (int32_t i = 0; i < 2 * HOUR_STEPS; i++) {
        step(fixture);
        for (int32_t k = 0; k < fixture->sim.villagers.count; k++) {
            const Villager *v = &fixture->sim.villagers.all[k];
            if (v->on_ground && !villager_is_in(v)) {
                CHECK(inside_solid_m(fixture, v) < SINKS_IN_M);
            }
        }
        const int32_t out = out_of_doors(fixture);
        most = out > most ? out : most;
    }
    CHECK(most >= 5);
    go_to(fixture, 17.9);
    CHECK(out_of_doors(fixture) >= 3);
    for (int32_t i = 0; i < 3 * HOUR_STEPS; i++) {
        step(fixture);
    }
    CHECK_INT(out_of_doors(fixture), 0);
}

TEST_F(Hours, when_it_rains_they_go_under_a_roof_and_afterwards_on_with_their_work) {
    go_to(fixture, 7.5);
    const int32_t before = out_of_doors(fixture);
    REQUIRE(before >= 3);
    fixture->around.rain_mm_h = 4;
    bool worked_on = false;
    for (int32_t i = 0; i < 90 * SIM_HZ; i++) {
        step(fixture);
        for (int32_t k = 0; k < fixture->sim.villagers.count; k++) {
            const Villager *v = &fixture->sim.villagers.all[k];
            worked_on |= v->day.cape && v->day.stage == DAY_WAY;
        }
    }
    CHECK(worked_on);
    for (int32_t i = 0; i < fixture->sim.villagers.count; i++) {
        const Villager *v = &fixture->sim.villagers.all[i];
        CHECK(v->day.stage == DAY_NONE || villager_is_in(v) || v->day.cape
                || v->day.spot == v->day.home ||
              fixture->sim.ways.spot[v->day.spot].is_dry);
    }
    fixture->around.rain_mm_h = 0;
    for (int32_t i = 0; i < 40 * SIM_HZ; i++) {
        step(fixture);
    }
    CHECK(out_of_doors(fixture) >= 3);
}

TEST_F(Hours, one_of_them_lights_the_lanterns_at_dusk_and_puts_them_out_at_dawn) {
    const Villagers *folk = &fixture->sim.villagers;
    const uint32_t every = (1u << fixture->sim.village.post_count) - 1;
    go_to(fixture, 18.9);
    CHECK_INT(folk->lit, 0);
    int32_t changes = 0;
    for (int32_t i = 0; i < 2 * HOUR_STEPS; i++) {
        const uint32_t before = folk->lit;
        fixture->around.sun_z = 0;
        step(fixture);
        changes += folk->lit != before;
    }
    CHECK_INT(folk->lit, every);
    CHECK_INT(changes, fixture->sim.village.post_count); /* one after the other */
    fixture->around.calendar_day += 7.5 / 24;
    fixture->around.sun_z = -0.5f;
    step(fixture); /* the clock has jumped into the night */
    CHECK_INT(folk->lit, every);
    for (int32_t i = 0; i < 3 * HOUR_STEPS; i++) {
        fixture->around.sun_z = 0.05f;
        step(fixture);
    }
    CHECK_INT(folk->lit, 0);
}

/* a new player looks at the square at ten: it is full of people, and they are at work */
TEST_F(Hours, at_ten_the_square_is_alive) {
    const Vec2 middle = fixture->sim.village.middle_m, her = { middle.x + 4.5f, middle.y - 1.5f };
    fixture->around.sun_z = 0.8f;
    fixture->around.her = (HerSigns){
        .is_there = true, .pos = { her.x, her.y, terrain_height(&fixture->sim.terrain, her.x, her.y) }
    };
    go_to(fixture, 10);
    for (int32_t second = 1; second <= 60; second++) {
        int32_t near = 0, busy = 0;
        for (int32_t i = 0; i < SIM_HZ; i++) {
            step(fixture);
        }
        for (int32_t i = 0; i < fixture->sim.villagers.count; i++) {
            const Villager *v = &fixture->sim.villagers.all[i];
            const Vec2 off = { v->body.pos.x - her.x, v->body.pos.y - her.y };
            const bool is_near = v->day.stage > DAY_INSIDE && vec2_len(off) < 11;
            near += is_near;
            busy += is_near && (vec2_len(v->vel_mps) > 0.1f || v->does == VILLAGER_WORKS ||
                                v->bow.depth > 0 || v->looks_at > 0);
        }
        CHECK(near >= (second <= 10 ? 5 : 3));
        CHECK(busy >= (second <= 10 ? 4 : 2));
    }
}

static bool hours_setup(Hours *h) {
    if (!sim_init(&h->sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND })) {
        return false;
    }
    scene_find("island")->setup(&h->sim);
    h->around = (VillagersAround){ .ground = { &h->sim.terrain, &h->sim.colliders },
                                   .bodies = &h->sim.bodies,
                                   .ways = &h->sim.ways,
                                   .village = &h->sim.village,
                                   .dt_s = SIM_DT_S };
    return true;
}

static void hours_teardown(Hours *h) {
    sim_shutdown(&h->sim);
}

static void go_to(Hours *h, double hour) {
    h->around.calendar_day = DAY + hour / 24;
    step(h);
}

static void step(Hours *h) {
    villagers_walk(&h->sim.villagers, &h->around);
    villagers_pose(&h->sim.villagers, &h->around);
    h->around.calendar_day += 1.0 / (24 * HOUR_STEPS);
}

/* how deep his body is in what he cannot step on */
static float inside_solid_m(const Hours *h, const Villager *v) {
    const Vec2 at = { v->body.pos.x, v->body.pos.y };
    ColliderId near[16];
    const int32_t count =
        colliders_query_circle(&h->sim.colliders, at, v->body.radius_m, near, 16);
    float deep_m = 0;
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(&h->sim.colliders, near[i])->shape;
        const bool stands_before_him =
            shape->z1 > v->body.pos.z + v->body.step_m && shape->z0 < v->body.pos.z + 1.5f;
        const float gap_m = shape_footprint_gap(shape, at).gap_m - v->body.radius_m;
        deep_m = stands_before_him ? fmaxf(deep_m, -gap_m) : deep_m;
    }
    return deep_m;
}

static int32_t out_of_doors(const Hours *h) {
    int32_t count = 0;
    for (int32_t i = 0; i < h->sim.villagers.count; i++) {
        count += h->sim.villagers.all[i].day.stage > DAY_INSIDE;
    }
    return count;
}
