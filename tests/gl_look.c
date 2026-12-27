/* The 3D picture on the graphics card: that it is there, that the same moment gives the same
 * picture, and that every trick can be left out on its own. Not how it looks. */
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "gl_studio.h"
#include "look_fixture.h"
#include "look_tricks.h"

#define CUT_STEPS 20 /* of the draw cut: its arc is at its brightest */
#define NIGHT_H 23
#define DIM 24.0f /* of 255 */
#define BRIGHT 110.0f
#define HER_PX 130 /* she, her glow and her picture in the pond: so far to each side at 11 m */
#define UNLIT 3    /* of 255 */

static int32_t shining_in(const uint8_t *px, PixelBox box);
static int32_t lit_in(const uint8_t *px, PixelBox box);
static int32_t sum_in(const uint8_t *px, PixelBox box, int32_t channel);
static bool is_inside(PixelBox box, int32_t x, int32_t y);

FIXTURE(Studio, meadow_setup, studio_teardown)
FIXTURE(Lane, lane_setup, studio_teardown)

TEST_F(Studio, same_moment_gives_the_same_picture) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_RIM },
                 other)); /* another one in between leaves no trace */
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
    int32_t lit = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        lit += whole[i] > 40;
    }
    CHECK(lit > FB_W * FB_H / 10); /* the rest is black between the strokes */
}

TEST_F(Studio, every_trick_can_be_left_out_alone_and_does_something) {
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = true;
    for (int32_t i = 0; i < CUT_STEPS; i++) { /* she cuts, or there is no arc to leave out */
        scene_step(&fixture->scene, &in);
        in.pressed[ACT_ATTACK] = false;
    }
    const LookClouds fair = { .share = 0.5f };
    REQUIRE(take(fixture, (Change){ .clouds = &fair }, whole));
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        /* only round a lamp: damp_air_shines_round_a_lantern; or with water, houses, a fish, deer;
         * or in the next test. Leaves (app.c gives them to the picture) and the drops of a skipped
         * stone are in no picture here, it does not rain and nobody asked for the lens or motion blur */
        if ((UINT64_C(1) << i) & (LOOK_AIR | LOOK_TREES | LOOK_SKY | LOOK_SNOW | LOOK_RAYS | LOOK_RINGS |
                         LOOK_CATCH | LOOK_DEER | LOOK_SKYSHADE | LOOK_THROUGH | LOOK_REEDS |
                         LOOK_LEAVES | LOOK_SKIM | LOOK_CUT | LOOK_LENS | LOOK_MOTION |
                         LOOK_MIST | LOOK_FIRE | LOOK_WET)) {
            continue;
        }
        REQUIRE(take(fixture, (Change){ .tricks_off = UINT64_C(1) << i, .clouds = &fair }, other));
        const int32_t apart = pixels_apart(whole, other);
        if (apart == 0) {
            printf("    without %s nothing changes\n", look_trick_name(i));
        }
        CHECK(apart > 0);
    }
}

TEST(what_only_some_places_have_can_be_left_out_there) {
    static const struct {
        const char *scene;
        uint64_t trick;
        float pitch_rad;
        bool in_snow;
    } SEEN[] = { { "trees", LOOK_TREES, 0.75f, false },
                 { "meadow", LOOK_SKY, -0.05f, false },
                 { "skim", LOOK_REEDS, 0.30f, false },
                 { "meadow", LOOK_SNOW, 0.75f, true } };
    static Studio studio;
    for (size_t i = 0; i < sizeof SEEN / sizeof SEEN[0]; i++) {
        memset(&studio, 0, sizeof studio);
        if (!studio_setup(&studio, SEEN[i].scene)) {
            return; /* no display, or it has failed already */
        }
        if (SEEN[i].in_snow) {
            scene_hold_snow(&studio.scene, 2, -1.5f);
        }
        turn_to_camera(&studio, studio.scene.orbit.yaw_rad, SEEN[i].pitch_rad, 24);
        REQUIRE(take(&studio, (Change){ 0 }, whole));
        REQUIRE(take(&studio, (Change){ .tricks_off = SEEN[i].trick }, other));
        CHECK(pixels_apart(whole, other) > FB_W * FB_H / 100);
        studio_teardown(&studio);
    }
}

/* it takes light and gives none; what it takes from her is only the glow of the world on her */
TEST_F(Studio, dimming_darkens_the_world_and_not_her) {
    fixture->scene.blow.breath_steps = 25;
    /* without the colours of the hour: they make what is dimmer bluer, on her edge too */
    REQUIRE(take(fixture, (Change){ .no_dim = true, .tricks_off = LOOK_GRADE }, whole));
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GRADE }, other));
    int64_t was = 0, is = 0;
    int32_t brighter = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        was += whole[i];
        is += other[i];
        brighter += other[i] > whole[i] + 1;
    }
    CHECK_INT(brighter, 0);
    CHECK(is < was * 3 / 4);
    const Vec3 breast = vec3_add(fixture->look.her, (Vec3){ 0, 0, 1.15f });
    const PixelBox her = box_round(fixture, breast, 3);
    CHECK_INT(changed_in(whole, other, her), 0);
}

/* Every shader of the world has to multiply its finished colour by world_left(). With nothing left
 * of its light only she is seen, in every scene there is: what still shines belongs to a shader
 * that forgot. By day, or the lamps would burn on. */
TEST(nothing_of_the_world_shines_when_it_is_all_dark) {
    static Studio studio;
    for (int32_t i = 0; i < scene_count(); i++) {
        memset(&studio, 0, sizeof studio);
        if (!studio_setup(&studio, scene_at(i)->name)) {
            return; /* no display, or it has failed already */
        }
        turn_to_camera(&studio, studio.scene.orbit.yaw_rad, 0.75f, 11);
        /* in the middle, also where the scene has the camera look past her */
        orbit_come_to(&studio.scene.orbit, sim_hero_motion(&studio.scene.sim).pos);
        /* farther than 11 m: the sword she has stopped is hers too */
        studio.scene.orbit.distance_m = studio.scene.orbit.prev_distance_m = 14;
        REQUIRE(take(&studio, (Change){ 0 }, whole));
        REQUIRE(take(&studio, (Change){ .all_dark = true }, other));
        const PixelBox left = { 0, 0, FB_W / 2 - HER_PX, FB_H };
        const PixelBox right = { FB_W / 2 + HER_PX, 0, FB_W, FB_H };
        const int32_t shine = lit_in(other, left) + lit_in(other, right);
        if (shine > 0) {
            printf("    %s: %d pixels shine\n", scene_at(i)->name, shine);
        }
        CHECK_INT(shine, 0);
        CHECK(lit_in(whole, left) + lit_in(whole, right) > FB_W * FB_H / 10);
        studio_teardown(&studio);
    }
}

/* and those that no picture of a test shows: a new file in assets/look counts by itself */
TEST(every_shader_of_the_world_knows_the_dimming) {
    static const char *const NOT_THE_WORLD[] = {
        "blow.glsl",         "develop.glsl",   "glow.glsl",         "her.glsl",
        "overlay.glsl",      "her_under.glsl", "stuff.glsl",        "letter_ramp.glsl",
        "sky_shade.glsl",    "cutaway.glsl",
        "rings.glsl", "waves.glsl", "strewn.glsl",    "lamps.glsl",        "lamp_ground.glsl",
        "lamp_shadow.glsl",  "letter_lamps.glsl", "meadow.glsl",    "falling_water.glsl",
        "seen.glsl",         "her_cover.glsl",  "yards.glsl",
        "fire_step.glsl", /* draws nothing */
        "still_water.glsl",  "snow.glsl"
    };
    static char text[1 << 16];
    DIR *folder = opendir("assets/look");
    REQUIRE(folder);
    int32_t count = 0;
    for (const struct dirent *entry; (entry = readdir(folder));) {
        bool is_world = strstr(entry->d_name, ".glsl") != NULL;
        for (size_t i = 0; i < sizeof NOT_THE_WORLD / sizeof NOT_THE_WORLD[0]; i++) {
            is_world = is_world && strcmp(entry->d_name, NOT_THE_WORLD[i]) != 0;
        }
        if (!is_world) {
            continue;
        }
        char path[300];
        snprintf(path, sizeof path, "assets/look/%s", entry->d_name);
        FILE *file = fopen(path, "rb");
        REQUIRE(file);
        text[fread(text, 1, sizeof text - 1, file)] = '\0';
        fclose(file);
        if (!strstr(text, "world_left(")) {
            printf("    %s does not multiply by world_left()\n", path);
        }
        CHECK(strstr(text, "world_left("));
        count++;
    }
    closedir(folder);
    CHECK(count >= 9);
}

/* an L is no letter of hers, but it tells left from right and above from below */
TEST_F(Studio, letters_of_a_blow_are_not_mirrored) {
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, whole));
    const Vec3 eye = fixture->look.camera.eye, to_eye = vec3_norm(vec3_sub(eye, fixture->look.her));
    const Vec3 at = vec3_add(fixture->look.her, vec3_scale(to_eye, 3));
    const Vec3 right = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, to_eye));
    for (int32_t side = -1; side <= 1; side += 2) { /* whichever way she cut */
        const Vec3 along = vec3_scale(right, 0.5f * (float)side);
        const BlowLetter letter = { .pos = vec3_sub(at, fixture->look.origin),
                                    .along = along,
                                    .over = vec3_cross(to_eye, right),
                                    .light = 1,
                                    .white = 1,
                                    .glyph = 'L' - ' ' };
        REQUIRE(take(fixture, (Change){ .letter = &letter, .tricks_off = LOOK_GLOW }, other));
        const PixelBox box = box_round(fixture, at, 60);
        const int32_t x = (box.left + box.right) / 2, y = (box.top + box.bottom) / 2;
        const PixelBox above_left = { box.left, box.top, x, y },
                       above_right = { x, box.top, box.right, y };
        const PixelBox below_right = { x, y, box.right, box.bottom };
        const int32_t left = brighter_in(other, whole, above_left);
        CHECK(left > 50);
        CHECK(left > 2 * brighter_in(other, whole, above_right));
        CHECK(brighter_in(other, whole, below_right) > 2 * brighter_in(other, whole, above_right));
    }
}

/* by night: each of them, open; and shut there is next to nothing left of the light */
TEST_F(Studio, her_eyes_shine_and_shut) {
    const float open = 1, shut = 0;
    scene_start_at(&fixture->scene, SOLSTICE_DAY, NIGHT_H * 3600);
    turn_to_camera(fixture, fixture->scene.orbit.yaw_rad, 0.75f, 4);
    REQUIRE(take(fixture, (Change){ .eyes_open = &open }, whole));
    REQUIRE(take(fixture, (Change){ .eyes_open = &shut }, other));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const PixelBox eye = box_round(fixture, fixture->look.eyes[side], 7);
        const int32_t shine = shining_in(whole, eye);
        CHECK(shine > 10); /* 15 and 18 in the light of the night; shut or not painted 0 */
        CHECK(shining_in(other, eye) < shine / 3);
    }
    /* two lights, not one: between them is skin, and no blue haze */
    const Vec3 middle = vec3_lerp(fixture->look.eyes[0], fixture->look.eyes[1], 0.5f);
    const PixelBox between = box_round(fixture, middle, 3);
    CHECK(sum_in(whole, between, 0) > sum_in(whole, between, 2));
}

/* `whole` is without the toe */
TEST_F(Studio, dim_signs_sink_into_black_and_bright_ones_stay) {
    static const double HOURS[] = { 12.5, 0 };
    for (size_t h = 0; h < ARRAY_LEN(HOURS); h++) {
        double dim[2] = { 0 }, bright[2] = { 0 };
        scene_start_at(&fixture->scene, SOLSTICE_DAY, HOURS[h] * 3600);
        REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_TOE }, whole));
        REQUIRE(take(fixture, (Change){ 0 }, other));
        for (int32_t i = 0; i < FB_W * FB_H; i++) {
            const float was = grey_at(whole, i % FB_W, i / FB_W);
            double *sum = was < DIM ? dim : was > BRIGHT ? bright : NULL;
            if (sum) {
                sum[0] += (double)was;
                sum[1] += (double)grey_at(other, i % FB_W, i / FB_W);
            }
        }
        CHECK(dim[1] < 0.65 * dim[0]);
        CHECK(bright[1] > 0.98 * bright[0]);
        CHECK(bright[1] < 1.15 * bright[0]);
    }
}

/* With the scarf: 0.81 at night, 0.94 by day. Before, a glint on her hair made it 1.17 and 1.33. */
TEST_F(Lane, she_is_among_the_brightest_at_every_hour) {
    static const double HOURS[] = { 9, 12.5, 20, 23 };
    for (size_t h = 0; h < ARRAY_LEN(HOURS); h++) {
        scene_start_at(&fixture->scene, SOLSTICE_DAY, HOURS[h] * 3600);
        REQUIRE(take(fixture, (Change){ 0 }, whole));
        const Vec3 feet = fixture->look.her;
        const PixelBox her = box_round(fixture, (Vec3){ feet.x, feet.y, feet.z + 1.0f }, 26);
        float hers = 0, rest = 0;
        for (int32_t y = 0; y + BLOCK_PX <= FB_H; y++) {
            for (int32_t x = 0; x + BLOCK_PX <= FB_W; x++) {
                float *most = is_inside(her, x, y) ? &hers : &rest;
                *most = fmaxf(*most, grey_of_block(whole, x, y));
            }
        }
        printf("    %.0f h: she %.0f, the rest %.0f\n", HOURS[h], (double)hers, (double)rest);
        CHECK(hers > 0.75f * rest);
    }
}

TEST_F(Studio, flat_picture_is_the_same_before_and_after_the_3d_one) {
    grid_put(&fixture->hud, (CellPos){ 5, 5 }, cell_glyph('A', (Rgb){ 255, 255, 255 }));
    fixture->picture.look = NULL;
    glr_draw(&fixture->picture);
    REQUIRE(read_picture(whole));
    fixture->picture.look = &fixture->look;
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 10);
    fixture->picture.look = NULL;
    glr_draw(&fixture->picture);
    REQUIRE(read_picture(other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, picture_in_the_pond_leaves_the_rest_as_it_was) {
    REQUIRE(take(fixture, (Change){ .no_pond = true }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > 0);
    REQUIRE(take(fixture, (Change){ .no_pond = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

/* one top of cut grass in the air a metre before her: a few letters, and only there */
TEST_F(Studio, cut_top_in_the_air_is_drawn) {
    Sim *sim = &fixture->scene.sim;
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, whole));
    Clipping piece = { .at = sim->world.ents[sim->hero_entity].pos,
                       .way = { 1, 0, 0 },
                       .length_m = 0.5f };
    piece.at.y -= 1;
    piece.at.z += 1;
    clippings_add(&sim->clippings, &piece);
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, other));
    const int32_t apart = pixels_apart(whole, other);
    CHECK(apart > 0);
    CHECK(apart < FB_W * FB_H / 50);
}

/* by day and with the evening's fireflies put in by hand: both show, and leave no trace */
TEST_F(Lane, koi_and_fireflies_are_in_the_picture_and_nowhere_else) {
    REQUIRE(take(fixture, (Change){ .no_koi = true, .tricks_off = LOOK_GLOW }, whole));
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, other));
    const int32_t of_koi = pixels_apart(whole, other);
    const Change with_a_fly = { .no_koi = true, .a_firefly = true, .tricks_off = LOOK_GLOW };
    REQUIRE(take(fixture, with_a_fly, other));
    const int32_t of_a_fly = pixels_apart(whole, other);
    printf("    koi change %d pixels, a firefly %d\n", of_koi, of_a_fly);
    CHECK(of_koi > 100 && of_koi < FB_W * FB_H / 10);
    CHECK(of_a_fly > 4 && of_a_fly < FB_W * FB_H / 10);
    REQUIRE(take(fixture, (Change){ .no_koi = true, .tricks_off = LOOK_GLOW }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

/* pale blue and bright, as nothing else on her or round her */
static int32_t shining_in(const uint8_t *px, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
            count += at[2] > 150 && at[2] > at[0] + 30;
        }
    }
    return count;
}

static int32_t lit_in(const uint8_t *px, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
            count += at[0] > UNLIT || at[1] > UNLIT || at[2] > UNLIT;
        }
    }
    return count;
}

/* of red 0, green 1 or blue 2 */
static int32_t sum_in(const uint8_t *px, PixelBox box, int32_t channel) {
    int32_t sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            sum += px[(size_t)(y * FB_W + x) * 3 + (size_t)channel];
        }
    }
    return sum;
}

static bool is_inside(PixelBox box, int32_t x, int32_t y) {
    return x >= box.left && x < box.right && y >= box.top && y < box.bottom;
}
