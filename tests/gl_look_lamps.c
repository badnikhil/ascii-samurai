#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "gl_studio.h"
#include "lane_set.h"
#include "look_fixture.h"

#define WATER_UNDER_M 0.05f /* WATER_M in common.glsl */

static const Vec2 STONE_LANTERN = { 2.55f, 0.15f }; /* LANE_LANTERN_M */

static double red_in(const uint8_t *px, PixelBox box);
static PixelBox box_at(const Studio *studio, Vec2 lane, float up_m, int32_t half_px);
static void place_her(Studio *studio, Vec2 lane);

FIXTURE(Lane, lane_setup, studio_teardown)

/* she stands at the pond and looks over it, without a koi that swims across; the ripples tear a
 * picture, so it is several */
TEST_F(Lane, her_eyes_shine_in_the_pond) {
    const float open = 1, shut = 0;
    const Input still = input_neutral();
    int32_t shine = 0, left = 0;
    for (int32_t i = 0; i < 6; i++) {
        turn_to_camera(fixture, (115 + 2 * (float)i) * PI_F / 180, 25 * PI_F / 180, 16);
        REQUIRE(take(fixture, (Change){ .no_koi = true, .eyes_open = &open }, whole));
        REQUIRE(take(fixture, (Change){ .no_koi = true, .eyes_open = &shut }, other));
        const Vec2 lane = LANE_AT_M;
        const Vec4 pond = LANE_POND_M;
        const float water_m =
            terrain_height(fixture->look.terrain, lane.x + pond.x, lane.y + pond.y) - WATER_UNDER_M;
        Vec3 eyes = vec3_lerp(fixture->look.eyes[0], fixture->look.eyes[1], 0.5f);
        eyes.z = 2 * water_m - eyes.z;
        const PixelBox box = box_round(fixture, eyes, 14);
        shine += brighter_in(whole, other, box);
        left += brighter_in(other, whole, box);
        for (int32_t k = 0; k < 10; k++) {
            scene_step(&fixture->scene, &still);
        }
    }
    CHECK(shine > 6); /* 12, two in each */
    CHECK(left < shine / 3);
}

TEST_F(Lane, lamps_leave_the_day_as_it_is) {
    Sim *sim = &fixture->scene.sim; /* the fire burns by day too: behind a shut door nobody sees it */
    house_set_door(&sim->house, 0, &sim->colliders);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, lamps_shine_and_throw_shadows_in_the_evening) {
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .no_lamp_shadows = true }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 50);
}

/* What the lamps see is kept from picture to picture: it must be drawn anew when they swing. A
 * studio that has only seen the later moment tells what is right. */
TEST_F(Lane, shadows_of_a_lantern_are_not_those_of_another_moment) {
    const Change later = { .later_s = 0.8f };
    static uint8_t fresh[FB_W * FB_H * 3];
    for (int32_t round = 0; round < 2; round++) {
        if (round > 0) {
            studio_teardown(fixture);
            memset(fixture, 0, sizeof *fixture);
            REQUIRE(lane_setup(fixture));
        }
        go_to_hour(fixture, 22);
        wind_set_mean(&fixture->scene.sim.wind, (Vec2){ 14, 6 });
        const Input still = input_neutral();
        for (int32_t i = 0; i < SIM_HZ; i++) { /* the lamps feel it from the next step on */
            scene_step(&fixture->scene, &still);
        }
        if (round == 0) {
            REQUIRE(take(fixture, (Change){ 0 }, whole));
        }
        REQUIRE(take(fixture, later, round > 0 ? fresh : other));
    }
    CHECK(pixels_apart(whole, fresh) > 1000);
    /* a lamp may sway a little before it is drawn anew: 294; 10033 when it never is */
    CHECK(pixels_apart(other, fresh) < 2000);
}

/* She stands beside the only lamp: the ground behind her, as seen from it, is darker than without
 * her, and in the three other directions it is as it was. */
TEST_F(Lane, her_shadow_lies_behind_her_as_the_lamp_sees_it) {
    static const Vec2 WAYS[] = { { -0.8f, 0.6f }, { -0.8f, -0.6f } };
    const Change with_her = { .only_lamp = &STONE_LANTERN, .tricks_off = LOOK_GLOW };
    Change without = with_her;
    without.no_her = true;
    go_to_hour(fixture, 22);
    for (size_t w = 0; w < ARRAY_LEN(WAYS); w++) {
        place_her(fixture, vec2_add(STONE_LANTERN, vec2_scale(WAYS[w], 1.2f)));
        REQUIRE(take(fixture, with_her, whole));
        REQUIRE(take(fixture, without, other));
        Vec2 to = WAYS[w];
        for (int32_t turn = 0; turn < 4; turn++) {
            const Vec2 at = vec2_add(STONE_LANTERN, vec2_scale(to, 2.6f));
            const PixelBox box = box_at(fixture, at, 0.05f, 7);
            if (turn == 0) { /* 0.4 and 0.7 of it */
                CHECK(red_in(whole, box) < 0.85 * red_in(other, box));
            } else {
                CHECK_NEAR(red_in(whole, box), red_in(other, box), 0.5);
            }
            to = (Vec2){ -to.y, to.x };
        }
    }
}

/* on the soil by the pond 38 and 3 of 255 on one card, 18 and 3 on the other; light that stayed the
 * same all the way would be 1.8 and 3.6 times as bright near by, for it comes in ever flatter */
TEST_F(Lane, light_of_a_lamp_falls_off_with_the_distance) {
    static const Vec2 WAY = { -0.8f, -0.6f };
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .no_her = true }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true, .no_her = true }, other));
    double light[2];
    for (int32_t i = 0; i < 2; i++) {
        const Vec2 at = vec2_add(STONE_LANTERN, vec2_scale(WAY, i ? 4.0f : 1.6f));
        const PixelBox box = box_at(fixture, at, 0.05f, 7);
        light[i] = red_in(whole, box) - red_in(other, box);
    }
    CHECK(light[1] > 1);
    CHECK(light[0] > 5 * light[1]);
}

TEST_F(Lane, grass_and_she_take_the_light_of_a_lamp) {
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 2.2f, 1.4f });
    double light[2];
    for (int32_t bare = 0; bare < 2; bare++) {
        const uint64_t off = LOOK_GLOW | (bare ? LOOK_GRASS : 0);
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .tricks_off = off }, whole));
        REQUIRE(take(fixture, (Change){ .no_lamps = true, .tricks_off = off }, other));
        const PixelBox box = box_at(fixture, (Vec2){ 3.8f, 1.4f }, 0.1f, 9);
        light[bare] = red_in(whole, box) - red_in(other, box);
    }
    CHECK(light[0] > 1.1 * light[1]); /* more than the soil under it: 24 and 19 */
    const Vec3 breast = vec3_add(fixture->look.her, (Vec3){ 0, 0, 1.1f });
    const PixelBox on_her = box_round(fixture, breast, 8);
    CHECK(red_in(whole, on_her) > red_in(other, on_her) + 15); /* 29 */
}

TEST_F(Lane, light_of_a_door_is_stopped_by_her_and_the_house) {
    static const Vec2 DOOR = { 0.8f, 2.25f }; /* the eastern one */
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 0.8f, 1.2f });
    REQUIRE(take(fixture, (Change){ .only_lamp = &DOOR }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &DOOR, .no_her = true }, other));
    const PixelBox behind = box_at(fixture, (Vec2){ 0.8f, -0.1f }, 0.05f, 7);
    const PixelBox beside = box_at(fixture, (Vec2){ -0.6f, -0.1f }, 0.05f, 7);
    CHECK(red_in(whole, behind) < 0.75 * red_in(other, behind)); /* 0.5 */
    CHECK_NEAR(red_in(whole, beside), red_in(other, beside), 0.5);
    place_her(fixture, (Vec2){ 0, 9 });
    turn_to_camera(fixture, 1.5f * PI_F, 0.9f, 24);
    static const Vec2 DOORS[] = { { 0.8f, 2.25f }, { -4.0f, 2.25f } };
    for (size_t d = 0; d < ARRAY_LEN(DOORS); d++) {
        REQUIRE(take(fixture, (Change){ .only_lamp = &DOORS[d] }, whole));
        REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
        for (int32_t x = -4; x < 2; x++) {
            const PixelBox box = box_at(fixture, (Vec2){ (float)x, 7.5f }, 0.05f, 10);
            CHECK_NEAR(red_in(whole, box), red_in(other, box), 0.05);
        }
    }
}

TEST_F(Lane, lantern_swings_and_paper_goes_dark_with_its_house) {
    static const Vec2 WINDS[] = { { 0, 0 }, { 14, 6 } };
    const Input still = input_neutral();
    int32_t swung[2];
    Sim *sim = &fixture->scene.sim; /* the fire moves by day too, and shines out at the lantern */
    house_set_door(&sim->house, 0, &sim->colliders);
    for (int32_t w = 0; w < 2; w++) {
        wind_set_mean(&fixture->scene.sim.wind, WINDS[w]);
        for (int32_t i = 0; i < SIM_HZ; i++) { /* the lamps feel it from the next step on */
            scene_step(&fixture->scene, &still);
        }
        REQUIRE(take(fixture, (Change){ 0 }, whole)); /* by day no flame flickers */
        /* half a swing takes 0.75 s: after a whole one it would be where it was */
        REQUIRE(take(fixture, (Change){ .later_s = 0.9f }, other));
        const PixelBox western = box_at(
            fixture, (Vec2){ LANE_HOUSE_WEST_M + 2.4f, LANE_HOUSE_SOUTH_M - 0.74f }, 2.58f, 12);
        swung[w] = changed_in(whole, other, western);
    }
    CHECK_INT(swung[0], 0);
    CHECK(swung[1] > 60);
    const PixelBox paper = box_at(fixture, (Vec2){ 1.0f, 2.85f }, 1.5f, 6);
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    go_to_hour(fixture, 3);
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(red_in(other, paper) < 0.6 * red_in(whole, paper)); /* 58 of 157 */
}

/* she between the lamp and the eye: the air behind her does not shine through her */
TEST_F(Lane, halo_stays_behind_what_stands_before_it) {
    go_to_hour(fixture, 22);
    const float yaw = 1.0f, pitch = 0.35f;
    const Vec2 to_eye = { -cosf(yaw), -sinf(yaw) };
    const Vec2 before = vec2_add(STONE_LANTERN, vec2_scale(to_eye, 1.1f));
    place_her(fixture, before);
    turn_to_camera(fixture, yaw, pitch, 9);
    place_her(fixture, before);
    fixture->scene.sim.atmosphere.dew_point_c = fixture->scene.sim.atmosphere.temp_c;
    const uint64_t mist = LOOK_MIST; /* it would come too, and lies over all of it */
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .tricks_off = mist }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .tricks_off = mist | LOOK_AIR },
                 other));
    const Vec3 her = fixture->look.her;
    const PixelBox on_her = box_round(fixture, vec3_add(her, (Vec3){ 0, 0, 0.65f }), 5);
    PixelBox beside = box_round(fixture, vec3_add(her, (Vec3){ 0, 0, 1 }), 5);
    beside.left += 90;
    beside.right += 90;
    const double hers = red_in(whole, on_her) - red_in(other, on_her);
    const double air = red_in(whole, beside) - red_in(other, beside);
    CHECK(air > 20);
    CHECK(hers < 0.22 * air); /* 0.16; 0.29 and more if what hides the lamp has some before it */
}

/* from HER_SHADOW_M on a lamp throws none of hers; it must not stop there at once */
TEST_F(Lane, her_shadow_grows_pale_before_it_ends) {
    go_to_hour(fixture, 22);
    static uint8_t dark[FB_W * FB_H * 3];
    double gone[2]; /* of the lamp's light, without that of the night */
    for (int32_t i = 0; i < 2; i++) {
        const float far = i ? 4.6f : 3.8f;
        place_her(fixture, vec2_add(STONE_LANTERN, (Vec2){ 0, -far }));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN }, whole));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .no_her = true }, other));
        REQUIRE(take(fixture, (Change){ .no_lamps = true, .no_her = true }, dark));
        const Vec2 behind = vec2_add(STONE_LANTERN, (Vec2){ 0, -far - 1.3f });
        const PixelBox box = box_at(fixture, behind, 0.05f, 7);
        const double night = red_in(dark, box);
        gone[i] = 1 - (red_in(whole, box) - night) / (red_in(other, box) - night);
    }
    CHECK(gone[0] > 0.6);                 /* 0.87 */
    CHECK(gone[1] > 0 && gone[1] < 0.45); /* 0.20; as much as nearer by when it just breaks off */
}

TEST_F(Lane, halo_of_the_lamp_in_the_room_ends_at_the_back_wall) {
    static const Vec2 ROOM = { -1.72f, 3.92f };
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 0, 9 });
    turn_to_camera(fixture, 1.5f * PI_F, 0.78f, 18);
    fixture->scene.sim.atmosphere.dew_point_c = fixture->scene.sim.atmosphere.temp_c;
    REQUIRE(take(fixture, (Change){ .only_lamp = &ROOM }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &ROOM, .tricks_off = LOOK_AIR }, other));
    int64_t more = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        more += whole[i] - other[i];
    }
    CHECK(more < 10000); /* 1072; 101284 through the wall */
}

TEST_F(Lane, damp_air_shines_round_a_lantern) {
    go_to_hour(fixture, 22);
    Atmosphere *air = &fixture->scene.sim.atmosphere;
    int64_t more[2] = { 0, 0 };
    for (int32_t damp = 0; damp < 2; damp++) {
        air->dew_point_c = air->temp_c - (damp ? 0.0f : 20.0f);
        REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_AIR }, whole));
        REQUIRE(take(fixture, (Change){ 0 }, other));
        int32_t darker = 0; /* it only adds light */
        for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
            more[damp] += other[i] - whole[i];
            darker += other[i] < whole[i];
        }
        CHECK_INT(darker, 0);
    }
    CHECK(more[1] > FB_W * FB_H / 2);
    CHECK(more[0] < more[1] / 4);
}

/* lit paper sets its surroundings aglow; her white silk, the brightest thing when they are out,
 * does not */
TEST_F(Lane, lamps_glow_and_her_silk_does_not) {
    double glow[2];
    for (int32_t is_late = 0; is_late < 2; is_late++) {
        go_to_hour(fixture, is_late ? 3 : 22);
        REQUIRE(take(fixture, (Change){ 0 }, whole));
        REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, other));
        /* her sleeves: the metal of hilt and sheath may */
        const Vec3 sleeves = vec3_add(fixture->look.her, (Vec3){ 0, 0, 0.95f });
        const PixelBox round_her = box_round(fixture, sleeves, 10), all = { 0, 0, FB_W, FB_H };
        const PixelBox box = is_late ? round_her : all;
        glow[is_late] = red_in(whole, box) - red_in(other, box);
    }
    printf("    glow of the lamps %.2f, of her silk %.2f\n", glow[0], glow[1]);
    CHECK(glow[0] > 3);
    CHECK(glow[1] < 0.5);
}

TEST_F(Lane, lamps_are_out_long_after_midnight) {
    go_to_hour(fixture, 3);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

static double red_in(const uint8_t *px, PixelBox box) {
    double sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            sum += px[(y * FB_W + x) * 3];
        }
    }
    return sum / size_of(box);
}

static PixelBox box_at(const Studio *studio, Vec2 lane, float up_m, int32_t half_px) {
    const Vec3 at = studio->look.set.at;
    return box_round(studio, (Vec3){ at.x + lane.x, at.y + lane.y, at.z + up_m }, half_px);
}

/* the camera stays where it is */
static void place_her(Studio *studio, Vec2 lane) {
    const Vec2 at = LANE_AT_M;
    sim_place_hero(&studio->scene.sim, vec2_add(at, lane));
}
