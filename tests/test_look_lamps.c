/* Lanterns and lit doors: when they burn, how they flicker and swing, and which light the picture.
 */
#include "check.h"

#include <math.h>
#include <string.h>

#include "look_lamps.h"
#include "scene.h"

#define SEED 4711u
#define SUMMER_NIGHT 200 /* the evening of this day; its noon is at 200.5 in calendar days */
#define DARK_SUN_Z -0.4f
#define HOUSES 12
#define FRAMES_PER_S 60

typedef struct {
    LookSet set;
    LookLamps lamps;
    WindField wind;
    SkyLight sky;
    LampMoment moment;
} Yard;

static bool yard_setup(Yard *yard);
static void yard_teardown(Yard *yard);
static void add_lamp(Yard *yard, float x, float y);
static double at_hour(double hour);
static float lit_at(double hour, float sun_z, int32_t house);
static const LampLight *light_of(const Yard *yard, int32_t lamp);
static Vec3 from_door(const LampLight *light, Vec3 at);

FIXTURE(Yard, yard_setup, yard_teardown)

TEST(lamps_burn_in_the_evening_and_not_by_day_or_before_dawn) {
    for (int32_t house = 0; house < HOUSES; house++) {
        CHECK_NEAR(lit_at(12.0, 0.9f, house), 0, 0);
        CHECK_NEAR(lit_at(17.0, 0.12f, house), 0, 0); /* the sun still 7 degrees high */
        CHECK_NEAR(lit_at(21.0, DARK_SUN_Z, house), 1, 0);
        CHECK_NEAR(lit_at(22.9, DARK_SUN_Z, house), 1, 0);
        CHECK_NEAR(lit_at(26.0, DARK_SUN_Z, house), 0, 0); /* two in the night */
        CHECK_NEAR(lit_at(28.5, -0.02f, house), 0, 0);     /* and at dawn */
        CHECK_NEAR(lit_at(31.0, 0.3f, house), 0, 0);
    }
}

TEST(houses_go_dark_one_after_the_other_and_not_in_the_same_order_every_night) {
    int32_t burning[5], other_night = 0;
    for (int32_t i = 0; i < 5; i++) {
        const double hour = 23.0 + 0.7 * i;
        burning[i] = 0;
        for (int32_t house = 0; house < HOUSES; house++) {
            burning[i] += lit_at(hour, DARK_SUN_Z, house) > 0.5f;
            other_night += lit_at(hour, DARK_SUN_Z, house) !=
                           look_lamp_lit(at_hour(hour) + 1, DARK_SUN_Z, (uint8_t)house, 0, SEED);
        }
    }
    CHECK_INT(burning[0], HOUSES);
    CHECK_INT(burning[4], 0);
    CHECK(burning[2] > 0 && burning[2] < HOUSES);
    CHECK(burning[1] >= burning[2] && burning[2] >= burning[3]);
    CHECK(other_night > 0);
}

TEST(houses_light_up_one_after_the_other_as_the_sun_sinks) {
    int32_t last = 0, steps = 0;
    for (float sun_z = 0.10f; sun_z > -0.08f; sun_z -= 0.005f) {
        int32_t burning = 0;
        for (int32_t house = 0; house < HOUSES; house++) {
            burning += lit_at(19.2, sun_z, house) > 0.5f;
        }
        CHECK(burning >= last);
        steps += burning > last;
        last = burning;
    }
    CHECK_INT(last, HOUSES);
    CHECK(steps >= 6);
}

/* LIGHT-03 asks for a mean of 1 within 1 % over a minute; a stroboscope changes by half in a frame
 */
TEST(flame_flickers_softly_about_its_mean) {
    for (uint32_t seed = 1; seed <= 5; seed++) {
        const int32_t frames = 600 * FRAMES_PER_S;
        double sum = 0, squares = 0;
        float least = 2, most = 0, jump = 0, last = look_lamp_flicker(0, seed);
        for (int32_t i = 0; i < frames; i++) {
            const float now = look_lamp_flicker((float)i / FRAMES_PER_S, seed);
            sum += (double)now;
            squares += (double)now * (double)now;
            least = fminf(least, now);
            most = fmaxf(most, now);
            jump = fmaxf(jump, fabsf(now - last));
            last = now;
        }
        const double mean = sum / frames, rms = sqrt(squares / frames - mean * mean);
        CHECK_NEAR(mean, 1, 0.01);
        CHECK(rms > 0.02 && rms < 0.09);
        CHECK(least > 0.65f && most < 1.3f);
        CHECK(jump < 0.03f);
    }
}

TEST_F(Yard, lantern_hangs_straight_in_a_calm_and_leans_with_the_wind) {
    add_lamp(fixture, 1, 0);
    look_lamps_hangs(&fixture->set, 0.6f);
    wind_set_mean(&fixture->wind, (Vec2){ 0, 0 });
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    CHECK_NEAR(vec2_len((Vec2){ fixture->lamps.state[0].x, fixture->lamps.state[0].y }), 0, 0.02f);
    /* drag against weight, 0.5 rho CdA v^2 / W: the log law makes 3.9 m/s of it at 2 m, so 0.31,
     * and 0.28 where the lean levels off; gusts add a little */
    wind_set_mean(&fixture->wind, (Vec2){ 6, 0 });
    float east = 0, north = 0, most = 0;
    for (int32_t i = 0; i < 40 * FRAMES_PER_S; i++) {
        wind_step(&fixture->wind, (Vec2){ 64, 64 }, (Vec2){ 0, 0 }, 1.0f / FRAMES_PER_S);
        fixture->moment.time_s = (float)i / FRAMES_PER_S;
        look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
        const Vec4 tilt = fixture->lamps.state[0];
        east += tilt.x / (40 * FRAMES_PER_S);
        north += tilt.y / (40 * FRAMES_PER_S);
        most = fmaxf(most, fabsf(tilt.x));
    }
    const LampLight *light = light_of(fixture, 0);
    CHECK_NEAR(east, 0.30f, 0.08f);
    CHECK(fabsf(north) < 0.5f * east);
    CHECK(most < 0.9f);
    /* its light goes with it */
    CHECK_NEAR(light->at.x - light->rest.x, 0.6f * fixture->lamps.state[0].x, 1e-5f);
}

TEST_F(Yard, sixteen_nearest_lamps_shine_and_the_first_eight_throw_shadows) {
    for (int32_t i = 0; i < 40; i++) { /* a row of them, 1 m apart, not in order */
        add_lamp(fixture, (float)(i * 17 % 40), 2);
        look_lamps_is_flame(&fixture->set);
    }
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    for (int32_t i = 0; i < 40; i++) {
        const float x = fixture->set.lamps[i].x;
        const LampLight *light = light_of(fixture, i);
        CHECK((light != NULL) == (x < LAMPS_SHINING));
        CHECK((light && light->shadow > 0) == (x < LAMPS_WITH_SHADOW));
    }
    const LampLight *nearest = light_of(fixture, 0);
    REQUIRE(nearest);
    CHECK_NEAR(nearest->shadow, 1, 1e-6f);
}

TEST_F(Yard, lamp_of_no_house_burns_all_night) {
    add_lamp(fixture, 1, 0);
    add_lamp(fixture, 2, 0);
    look_lamps_is_flame(&fixture->set);
    fixture->moment.calendar_day = at_hour(26);
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    CHECK_NEAR(fixture->lamps.state[0].w, 1, 1e-6f);
    CHECK_NEAR(fixture->lamps.state[1].w, 0, 1e-6f);
}

/* sixteen lamps of a house round her, and one of the street behind them */
TEST_F(Yard, lamps_that_are_out_make_room_for_one_that_burns) {
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        add_lamp(fixture, 0.1f * (float)i, 0);
        look_lamps_is_flame(&fixture->set);
    }
    add_lamp(fixture, 6, 0);
    fixture->moment.calendar_day = at_hour(26);
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    const LampLight *street = light_of(fixture, LAMPS_SHINING);
    REQUIRE(street);
    CHECK_NEAR(street->steady, 0.5f, 1e-6f);
    CHECK_NEAR(street->halo, 1, 1e-6f);
    /* as long as they burn they are nearer */
    fixture->moment.calendar_day = at_hour(21);
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    CHECK(!light_of(fixture, LAMPS_SHINING));
}

TEST_F(Yard, nothing_jumps_when_she_walks_past_a_row_of_lamps) {
    for (int32_t i = 0; i < 40; i++) {
        add_lamp(fixture, (float)i, 2);
        look_lamps_is_flame(&fixture->set);
    }
    float shadow[40] = { 0 }, light_now[40] = { 0 }, halo[40] = { 0 };
    for (int32_t step = 0; step < 700; step++) {
        fixture->moment.her.x = fixture->set.at.x + 5 + 0.04f * (float)step;
        LampLight before[LAMPS_SHINING];
        memcpy(before, fixture->lamps.lights, sizeof before);
        look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
        int32_t halos = 0;
        for (int32_t i = 0; i < 40; i++) {
            const LampLight *light = light_of(fixture, i);
            const float s = light ? light->shadow : 0, n = light ? light->steady : 0;
            const float h = light ? light->halo : 0;
            halos += h > 0;
            if (step > 0) {
                CHECK_NEAR(s, shadow[i], 0.06f);
                CHECK_NEAR(n, light_now[i], 0.06f);
                CHECK_NEAR(h, halo[i], 0.1f);
            }
            shadow[i] = s;
            light_now[i] = n;
            halo[i] = h;
        }
        CHECK(halos >= LAMPS_WITH_HALO - 1 && halos <= LAMPS_WITH_HALO);
        CHECK_NEAR(halo[(int32_t)(5.5f + 0.04f * (float)step)], 1, 1e-6f); /* where she stands */
        for (int32_t i = 0; step > 0 && i < LAMPS_WITH_SHADOW; i++) {      /* it keeps its place */
            for (int32_t j = 0; j < LAMPS_WITH_SHADOW; j++) {
                CHECK(before[i].lamp < 0 || before[i].lamp != fixture->lamps.lights[j].lamp ||
                      i == j);
            }
        }
    }
}

/* paper 1.4 m wide and 1.9 m high that looks south, and a flame behind it */
TEST_F(Yard, flame_behind_a_door_shines_through_the_paper_and_nowhere_else) {
    add_lamp(fixture, 2, -0.7f);
    const LampDoor door = { { 1.3f, 0, 2.4f }, { 2.7f, 0, 2.4f }, { 1.3f, 0, 0.5f }, { 4, 5 } };
    look_lamps_behind(&fixture->set, &door);
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    const LampLight *light = light_of(fixture, 0);
    REQUIRE(light);
    CHECK(light->inside.y > 0.5f); /* in the room */
    const Vec3 at = fixture->set.at;
    const Vec3 corner = from_door(light, vec3_add(at, door.right_up));
    CHECK_NEAR(corner.x / corner.z, 1, 1e-4f);
    CHECK_NEAR(corner.y / corner.z, 1, 1e-4f);
    const Vec3 low = from_door(light, vec3_add(at, door.left_low));
    CHECK_NEAR(low.x / low.z, -1, 1e-4f);
    CHECK_NEAR(low.y / low.z, -1, 1e-4f);
    /* on the way on from the flame through that corner it stays the corner */
    const Vec3 way =
        vec3_sub(vec3_add(at, door.left_low), vec3_add(light->inside, fixture->moment.origin));
    const Vec3 beyond = from_door(
        light, vec3_add(vec3_add(light->inside, fixture->moment.origin), vec3_scale(way, 2.5f)));
    CHECK_NEAR(beyond.x / beyond.z, -1, 1e-3f);
    CHECK_NEAR(beyond.y / beyond.z, -1, 1e-3f);
    CHECK(light->door_near_m > low.z && light->door_near_m < low.z + 0.2f);
}

TEST_F(Yard, things_added_since_the_mark_belong_to_the_lamp) {
    LookSet *set = &fixture->set;
    set->mesh.vertex_count = 3;
    set->mesh.letter_count = 2;
    add_lamp(fixture, 0, 0);
    add_lamp(fixture, 1, 0);
    const LampMark mark = look_lamps_mark(set);
    set->mesh.vertex_count = 5;
    set->mesh.letter_count = 4;
    look_lamps_own(set, mark, 7);
    CHECK_INT(set->mesh.vertices[2].part, 0);
    CHECK_INT(set->mesh.vertices[3].part, 2);
    CHECK_INT(set->mesh.vertices[4].part, 2);
    CHECK_INT(set->mesh.letters[1].lamp, 0);
    CHECK_INT(set->mesh.letters[3].lamp, 2);
    CHECK_INT(set->lamp[1].house, 7);
}

TEST(damp_air_shines_and_dry_air_hardly) {
    CHECK(look_lamp_haze(0.30f) < 0.06f);
    CHECK_NEAR(look_lamp_haze(1), 1, 1e-6);
    for (float humidity = 0.56f; humidity < 0.94f; humidity += 0.05f) {
        CHECK(look_lamp_haze(humidity + 0.05f) > look_lamp_haze(humidity));
    }
}

TEST_F(Yard, a_lamp_told_to_burn_burns_and_flares_without_losing_its_place) {
    static LampOrders orders;
    orders = (LampOrders){ 0 };
    add_lamp(fixture, 1, 0);
    const Vec4 at = fixture->set.lamps[0];
    const Vec2 there = { fixture->set.at.x + at.x, fixture->set.at.y + at.y };
    CHECK(lamp_orders_put_out(&orders, there, 0));
    fixture->moment.orders = &orders;
    fixture->moment.now_s = 5;
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    CHECK_NEAR(fixture->lamps.state[0].w, 0, 1e-4);
    CHECK(lamp_orders_light(&orders, there, 5));
    fixture->moment.now_s = 5.12;
    look_lamps_collect(&fixture->lamps, &fixture->set, &fixture->moment);
    CHECK(fixture->lamps.state[0].w > 1.4f);
}

static bool yard_setup(Yard *yard) {
    if (!mesh_init(&yard->set.mesh, 16, 16, 16)) {
        return false;
    }
    memset(yard->set.mesh.vertices, 0, 16 * sizeof *yard->set.mesh.vertices);
    memset(yard->set.mesh.letters, 0, 16 * sizeof *yard->set.mesh.letters);
    yard->set.at = (Vec3){ 64, 64, 10 };
    wind_init(&yard->wind, SEED, (Vec2){ 64, 64 }, (Vec2){ 0, 0 });
    yard->sky = sky_light_from((Vec3){ 0.9f, 0, DARK_SUN_Z }, (Vec3){ 0, 0, -1 }, 0);
    yard->moment = (LampMoment){ .sky = &yard->sky,
                                 .wind = &yard->wind,
                                 .calendar_day = at_hour(21),
                                 .time_s = 1,
                                 .seed = SEED,
                                 .dusk = 1,
                                 .origin = { 60, 60, 8 },
                                 .her = { 64, 64, 10 } };
    return true;
}

static void yard_teardown(Yard *yard) {
    mesh_shutdown(&yard->set.mesh);
}

static void add_lamp(Yard *yard, float x, float y) {
    yard->set.lamps[yard->set.lamp_count++] = (Vec4){ x, y, 2, 0.5f };
}

static double at_hour(double hour) {
    return SUMMER_NIGHT + hour / 24;
}

static float lit_at(double hour, float sun_z, int32_t house) {
    return look_lamp_lit(at_hour(hour), sun_z, (uint8_t)house, 0, SEED);
}

static const LampLight *light_of(const Yard *yard, int32_t lamp) {
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        if (yard->lamps.lights[i].lamp == lamp) {
            return &yard->lamps.lights[i];
        }
    }
    return NULL;
}

static Vec3 from_door(const LampLight *light, Vec3 at) {
    const Vec3 p = vec3_sub(at, (Vec3){ 60, 60, 8 });
    const Vec4 *to = light->to_door;
    return (Vec3){ to[0].x * p.x + to[0].y * p.y + to[0].z * p.z + to[0].w,
                   to[1].x * p.x + to[1].y * p.y + to[1].z * p.z + to[1].w,
                   to[2].x * p.x + to[2].y * p.y + to[2].z * p.z + to[2].w };
}
