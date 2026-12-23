/* what the ground is made of, as bodies feel it: the material map, and how a body's own bounce and
 * grip combine with the ground's */
#include <math.h>

#include "bodies_fixture.h"

#define EVENT_TOLERANCE 0.01

static const SurfaceProps ELASTIC_ICE = { .friction = 0,
                                          .restitution = 1,
                                          .rolling_resistance = 0 };

static float rebound_speed_mps(BodiesFixture *f, const SurfaceQuery *surface, BodySpawn stone);

TEST_F(BodiesFixture, the_material_under_the_contact_sets_the_bounce) {
    const SurfaceProps materials[] = { ELASTIC_ICE, SURFACE_HARD_SOIL };
    const uint8_t west_ice_east_soil[] = { 0, 1 };
    SurfaceQuery map = { materials, west_ice_east_soil, 2, 1, 2.0f / FIXTURE_POSTS };
    BodySpawn west = fixture_stone(1), east = west;
    east.pos.x = FIXTURE_POSTS - FIXTURE_X_M;
    /* the map gives ice in the west half and soil in the east half */
    CHECK_INT(surface_material_at(&map, west.pos.x, west.pos.y), 0);
    CHECK_INT(surface_material_at(&map, east.pos.x, east.pos.y), 1);
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    const double soil_restitution = SURFACE_HARD_SOIL.restitution;
    /* a stone comes back off the ice as fast as it hit */
    CHECK_REL(rebound_speed_mps(fixture, &map, west), fall_mps, EVENT_TOLERANCE);
    /* and off the soil at 0.3 of that */
    CHECK_REL(rebound_speed_mps(fixture, &map, east), soil_restitution * fall_mps, EVENT_TOLERANCE);
}

/* three columns and two rows of 32 x 64 m, each its own material */
TEST(material_map_is_read_by_column_and_row) {
    const SurfaceProps materials[6] = { 0 };
    const uint8_t ids[] = { 0, 1, 2, 3, 4, 5 };
    SurfaceQuery map = { materials, ids, 3, 2, 1.0f / 32 };
    for (int32_t row = 0; row < 2; row++) {
        for (int32_t col = 0; col < 3; col++) {
            float x = 32 * ((float)col + 0.9f), y = 32 * ((float)row + 0.1f);
            CHECK_INT(surface_material_at(&map, x, y), col + 3 * row);
        }
    }
    CHECK_INT(surface_material_at(&map, -5, 1000), 3); /* past the edge: the nearest cell */
}

/* a ball rolled over material 1 beside perfect ice: it stops after v^2 / (2 * 5/7 c_rr g), and its
 * landing is reported on material 1 */
TEST_F(BodiesFixture, rolling_resistance_friction_and_impact_are_those_of_the_ground_there) {
    const SurfaceProps materials[] = {
        ELASTIC_ICE, { .friction = 0.5f, .restitution = 0, .rolling_resistance = 0.05f }
    };
    const uint8_t ice_then_grass[] = { 0, 1 };
    fixture->surface = (SurfaceQuery){ materials, ice_then_grass, 2, 1, 2.0f / FIXTURE_POSTS };
    BodySpawn ball = fixture_stone(0);
    ball.pos.x = FIXTURE_POSTS - 40;
    ball.vel_mps.x = 2;
    ball.spin_rad_s.y = 2 / STONE_RADIUS_M;
    BodyId id = bodies_add(&fixture->bodies, &ball);
    fixture_run(fixture, 10 * SIM_HZ);
    double stops_after_m = 2 * 2 / (2 * 5.0 / 7 * 0.05 * (double)GRAVITY_MPS2);
    CHECK_REL(fixture->bodies.pos_x[id] - ball.pos.x, stops_after_m, 0.01);
    BodySpawn slider = ball; /* not rolling yet: friction makes it, 5/7 of its speed is left */
    slider.spin_rad_s.y = 0;
    id = bodies_add(&fixture->bodies, &slider);
    fixture_run(fixture, SIM_HZ / 2);
    CHECK(fixture->bodies.vel_x[id] < 2 * 5.0f / 7);
    BodySpawn dropped = ball;
    dropped.pos.z += 1;
    bodies_add(&fixture->bodies, &dropped);
    int32_t material = -1;
    for (int32_t i = 0; i < SIM_HZ && material < 0; i++) {
        fixture_run(fixture, 1);
        material = fixture->bodies.impact_count > 0 ? fixture->bodies.impacts[0].material : -1;
    }
    CHECK_INT(material, 1);
}

TEST_F(BodiesFixture, the_lesser_restitution_of_body_and_ground_wins) {
    fixture->props = ELASTIC_ICE;
    BodySpawn dull = fixture_stone(1);
    dull.restitution = 0.5f;
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    /* a body of restitution 0.5 on a perfectly elastic floor rebounds at half speed */
    CHECK_REL(rebound_speed_mps(fixture, &fixture->surface, dull), 0.5 * fall_mps, EVENT_TOLERANCE);
}

/* drops `stone` on level ground and returns its upward speed just after the first impact */
static float rebound_speed_mps(BodiesFixture *f, const SurfaceQuery *surface, BodySpawn stone) {
    BodyId id = bodies_add(&f->bodies, &stone);
    int32_t steps = 0;
    do { /* step first: the list still holds the impacts of whatever was dropped before */
        bodies_step(&f->bodies, &(BodySurroundings){ &f->ground, surface, NULL }, SIM_DT_S);
    } while (f->bodies.impact_count == 0 && ++steps < 2 * SIM_HZ);
    /* the step ended a moment after the impact, a little higher and slower: v0^2 = v^2 + 2 g h */
    float risen_m = f->bodies.pos_z[id] - STONE_RADIUS_M, rising_mps = f->bodies.vel_z[id];
    float rebound_mps = sqrtf(rising_mps * rising_mps + 2 * GRAVITY_MPS2 * risen_m);
    bodies_remove(&f->bodies, id);
    return rebound_mps;
}
