/* what the 3D picture is told about the world, without a graphics card */
#include "check.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hero_mesh.h"
#include "look_scene.h"
#include "look_tricks.h"
#include "scene.h"

#define WALK_STEPS 90
#define ASPECT (16.0f / 9.0f)

typedef struct {
    Scene scene;
    LookScene look, again;
} Meadow;

static bool meadow_setup(Meadow *fixture);
static void meadow_teardown(Meadow *fixture);
static void collect(const Meadow *m, LookScene *out);
static uint32_t mesh_hash(const SolidMesh *mesh);
static Vec3 eye_in_mesh(const LookScene *look, int32_t side);
static bool has_tile_at(const LookScene *look, float x, float y);

FIXTURE(Meadow, meadow_setup, meadow_teardown)

TEST_F(Meadow, clouds_take_the_blue_out_of_the_sky_and_hide_the_sun) {
    const Eye *eye = &fixture->scene.eye;
    SkyLight sky = *sim_sky(&fixture->scene.sim);
    const LookLight clear = look_light(&sky, eye, NIGHT_READABLE);
    sky = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(clear.zenith.b > 4 * clear.zenith.r);
    CHECK(closed.zenith.b < 1.3f * closed.zenith.r);
    CHECK(closed.zenith.b < clear.zenith.b);
}

/* under it rain shows against the grass: a quarter less than with the 1.0 of a white paper */
TEST_F(Meadow, light_of_an_overcast_noon_is_dull) {
    SkyLight sky = *sim_sky(&fixture->scene.sim);
    sky.sun_dir = (Vec3){ 0.2f, 0, 0.98f };
    sky = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&sky, &fixture->scene.eye, NIGHT_READABLE);
    CHECK_NEAR(rgbf_luminance(closed.lit), 0.77, 0.04);
}

/* a quarter into a step: what moves is drawn three quarters of a step back */
TEST_F(Meadow, drops_move_between_two_steps) {
    const LookFrom from = { &fixture->scene.sim,
                            &fixture->scene.orbit,
                            &fixture->scene.eye,
                            NIGHT_READABLE,
                            0.25f,
                            ASPECT,
                            NULL };
    look_scene_collect(&fixture->look, &from);
    CHECK_NEAR(fixture->look.back_s, 0.75 / 60, 1e-6);
}

TEST_F(Meadow, hour_is_told_by_the_colour_of_the_light) {
    const Eye *eye = &fixture->scene.eye;
    SkyLight sky = *sim_sky(&fixture->scene.sim);
    sky.sun_dir = (Vec3){ 0.2f, 0, 0.98f };
    const LookLight noon = look_light(&sky, eye, NIGHT_READABLE);
    sky.sun_dir = (Vec3){ 0.99f, 0, 0.12f };
    const LookLight evening = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(evening.lit.r / evening.lit.b > 3 * noon.lit.r / noon.lit.b);
    CHECK(rgbf_luminance(evening.lit) > 4 * rgbf_luminance(evening.shade));
    CHECK_NEAR(noon.lamps, 0, 1e-6f);
    const SkyLight clouded = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&clouded, eye, NIGHT_READABLE);
    CHECK(closed.lit.r < closed.lit.b);
    sky = *sim_sky(&fixture->scene.sim);
    sky.sun_dir = (Vec3){ 0.999f, 0, -0.04f }; /* it has set, and the eye still sees colours */
    sky.sun_lux = 0;
    const LookLight dusk = look_light(&sky, eye, NIGHT_READABLE);
    CHECK(rgbf_luminance(dusk.lit) < 0.7f * rgbf_luminance(evening.lit));
    CHECK_NEAR(dusk.lamps, 1, 1e-6f);
}

/* no meadow shines under a sky that has gone out: ever darker from noon to a night without a moon,
 * and what the full moon lights is dimmer than the last of the dusk and blue */
TEST_F(Meadow, land_goes_dark_with_the_sky) {
    static const float SUN_Z[] = { 0.98f, 0.12f, -0.02f, -0.052f, -0.09f };
    const Vec3 no_moon = { 0, 0.6f, -0.8f };
    float last = 9, last_of_noon = 2;
    for (size_t i = 0; i < sizeof SUN_Z / sizeof SUN_Z[0]; i++) {
        const Vec3 sun = { sqrtf(1 - SUN_Z[i] * SUN_Z[i]), 0, SUN_Z[i] };
        const SkyLight sky = sky_light_from(sun, no_moon, 0);
        const LookLight light = look_light(&sky, &fixture->scene.eye, NIGHT_DARK);
        CHECK(rgbf_luminance(light.lit) < 0.95f * last);
        CHECK(light.of_noon < last_of_noon);
        last = rgbf_luminance(light.lit);
        last_of_noon = light.of_noon;
    }
    const SkyLight night = sky_light_from((Vec3){ 0.6f, 0, -0.8f }, (Vec3){ 0, 0.6f, 0.8f }, 0);
    const LookLight moon = look_light(&night, &fixture->scene.eye, NIGHT_DARK);
    CHECK(rgbf_luminance(moon.lit) < 0.4f);
    CHECK(moon.lit.b > 2 * moon.lit.g);
}

/* a full moon high in the sky while the sun goes down, a twentieth of a degree at a time */
TEST_F(Meadow, nothing_flashes_when_the_moon_takes_over_from_the_sun) {
    const Eye *eye = &fixture->scene.eye;
    LookLight last = { 0 };
    int32_t changes = 0;
    for (int32_t i = 0; i < 160; i++) {
        const float down = (float)i / 20 * PI_F / 180;
        const Vec3 sun = { cosf(down), 0, -sinf(down) }, moon = { -0.5f, 0, 0.866f };
        const SkyLight sky = sky_light_from(sun, moon, 0);
        const LookLight light = look_light(&sky, eye, NIGHT_DARK);
        if (i > 0) {
            CHECK_NEAR(rgbf_luminance(light.sky), rgbf_luminance(last.sky), 0.02f);
            CHECK_NEAR(light.sky.b, last.sky.b, 0.04f);
            CHECK_NEAR(rgbf_luminance(light.lit), rgbf_luminance(last.lit), 0.1f);
        }
        if (i > 0 && vec3_dot(light.to_light, last.to_light) < 0.9f) {
            changes++; /* only then may the way of the light jump */
            CHECK(light.shaded < 0.05f && last.shaded < 0.05f);
        }
        last = light;
    }
    CHECK_INT(changes, 1);
}

TEST_F(Meadow, readable_night_keeps_a_share_of_the_light_without_a_moon) {
    const SkyLight sky = sky_light_from((Vec3){ 0.6f, 0, -0.8f }, (Vec3){ 0, 0.6f, -0.8f }, 0);
    const Eye eye = eye_used_to(&sky);
    CHECK_NEAR(look_light(&sky, &eye, NIGHT_DARK).least, 0, 1e-6f);
    CHECK(look_light(&sky, &eye, NIGHT_READABLE).least > 0.4f);
    const SkyLight noon = *sim_sky(&fixture->scene.sim);
    CHECK_NEAR(look_light(&noon, &fixture->scene.eye, NIGHT_READABLE).least, 0, 0.05f);
}

TEST_F(Meadow, grass_leans_in_the_picture_as_it_does_in_the_simulation) {
    const Grass *grass = &fixture->scene.sim.grass;
    collect(fixture, &fixture->look);
    const LookLean *lean = fixture->look.grass.lean;
    float most = 0;
    for (int32_t i = 0; i < GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS; i++) {
        const float shown = (float)lean[i].x * (LOOK_LEAN_MAX_RAD / 32767);
        const float before = grass->lean_x[i] - grass->rate_x[i] * SIM_DT_S;
        const float low = fminf(before, grass->lean_x[i]), high = fmaxf(before, grass->lean_x[i]);
        CHECK(shown > low - 1e-3f && shown < high + 1e-3f);
        most = fmaxf(most, fabsf(shown));
    }
    CHECK(most > 0.05f);
}

/* twenty in one place, every other one in the air: those that lie sink into the heap once they have
 * lain there for a while, and slowly; none goes in the step in which it lands */
TEST_F(Meadow, cut_tops_come_to_rest_slowly_and_few_of_a_heap_stay) {
    static const struct {
        float down_s, lies, shown_of_ten;
    } AT[] = { { 1 / 60.0f, 0.0f, 10 },
               { 0.15f, 0.5f, 10 },
               { 1.0f, 1.0f, 10 },
               { 4.5f, 1.0f, 7.5f },
               { CLIPPING_SETTLES_S, 1.0f, 5 } };
    Sim *sim = &fixture->scene.sim;
    Clipping piece = { .at = sim->world.ents[sim->hero_entity].pos,
                       .way = { 1, 0, 0 },
                       .length_m = 0.4f };
    for (int32_t i = 0; i < 20; i++) {
        clippings_add(&sim->clippings, &piece);
    }
    for (size_t t = 0; t < sizeof AT / sizeof AT[0]; t++) {
        for (int32_t i = 0; i < 20; i += 2) {
            sim->clippings.pieces[i].down_s = AT[t].down_s;
        }
        collect(fixture, &fixture->look);
        const LookClippings *look = &fixture->look.clippings;
        float shown = 0, lies = 0;
        for (int32_t i = 0; i < look->count; i++) {
            shown += look->pieces[i].shown;
            lies = fmaxf(lies, look->pieces[i].lies);
        }
        CHECK_NEAR(shown, 10 + AT[t].shown_of_ten, 0.2);
        CHECK_NEAR(lies, AT[t].lies, 0.1);
    }
}

/* trodden long grass lies, trodden stubble stands: the picture is told how much was cut off */
TEST_F(Meadow, stubble_is_told_from_grass_that_was_trodden_down) {
    Grass *grass = &fixture->scene.sim.grass;
    const GroundRect awake = grass->sway_rect;
    const int32_t cell = ground_index(grass->grid, awake.ix0 + 9, awake.iy0 + 9);
    const LookTuft *tuft = &fixture->look.grass.near[9 * GROUND_ACTIVE_COLS + 9];
    grass->max_length_cm[cell] = 80;
    grass->length_cm[cell] = 80;
    grass->lying[cell] = UINT8_MAX;
    collect(fixture, &fixture->look);
    CHECK(tuft->lying > 0);
    grass->length_cm[cell] = 20;
    collect(fixture, &fixture->look);
    CHECK_INT(tuft->lying, 0);
    CHECK_INT(tuft->way, 191); /* three quarters of 255 */
}

/* a blink is short, comes in every few seconds and shuts them wholly; two eyes on her head */
TEST_F(Meadow, her_eyes_are_open_and_blink_now_and_then) {
    const Input in = input_neutral();
    int32_t looks = 0, open = 0, blinks = 0;
    float before = 1;
    for (int32_t i = 0; i < 1320; i++) { /* 22 s: four times BLINK_EVERY_S */
        scene_step(&fixture->scene, &in);
        if (i % 3) {
            continue;
        }
        collect(fixture, &fixture->look);
        const LookScene *look = &fixture->look;
        CHECK(look->eyes_open >= 0 && look->eyes_open <= 1);
        looks++;
        open += look->eyes_open > 0.99f;
        blinks += look->eyes_open < 0.02f && before >= 0.02f;
        before = look->eyes_open;
        for (int32_t side = 0; side < SIDE_COUNT; side++) { /* where her mesh has them */
            CHECK(vec3_len(vec3_sub(look->eyes[side], eye_in_mesh(look, side))) < 0.015f);
        }
    }
    CHECK(open > looks * 8 / 10);
    CHECK(blinks >= 3 && blinks <= 5);
}

TEST_F(Meadow, grass_that_has_risen_again_is_told_no_way_to_lie) {
    Grass *grass = &fixture->scene.sim.grass;
    const int32_t cells = grass->grid->cols * grass->grid->rows;
    memset(grass->lying_way, 77, (size_t)cells);
    for (int32_t i = 0; i < cells; i++) {
        grass->lying[i] = i % 2 ? UINT8_MAX : 0;
    }
    collect(fixture, &fixture->look);
    int32_t down = 0, wrong = 0;
    for (int32_t i = 0; i < GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS; i++) {
        const LookTuft tuft = fixture->look.grass.near[i];
        down += tuft.lying > 0;
        wrong += tuft.way != (tuft.lying ? 77 : 0);
    }
    CHECK_INT(down, GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS / 2);
    CHECK_INT(wrong, 0);
}

TEST(tricks_are_switched_off_by_name) {
    uint32_t off = 0;
    CHECK(look_tricks_parse("glow", &off) && off == LOOK_GLOW);
    CHECK(look_tricks_parse("letters,rim", &off) && off == (LOOK_LETTERS | LOOK_RIM));
    CHECK(look_tricks_parse("", &off) && off == 0);
    CHECK(!look_tricks_parse("letter", &off));
    CHECK(!look_tricks_parse("glow,sparkle", &off));
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        CHECK(look_tricks_parse(look_trick_name(i), &off) && off == 1u << i);
    }
}

TEST_F(Meadow, looking_changes_nothing_in_the_world_and_twice_gives_the_same) {
    const uint32_t before = sim_hash(&fixture->scene.sim);
    collect(fixture, &fixture->look);
    collect(fixture, &fixture->again);
    CHECK(sim_hash(&fixture->scene.sim) == before);
    CHECK(memcmp(&fixture->look.bones, &fixture->again.bones, sizeof fixture->look.bones) == 0);
    CHECK_INT(fixture->look.tile_count, fixture->again.tile_count);
    CHECK(memcmp(fixture->look.tiles, fixture->again.tiles,
                 (size_t)fixture->look.tile_count * sizeof *fixture->look.tiles) == 0);
}

TEST_F(Meadow, she_fits_into_the_mesh_and_every_part_of_her_is_near_her) {
    collect(fixture, &fixture->look);
    const LookScene *look = &fixture->look;
    CHECK(look->has_her && look->hero.vertex_count > 10000);
    CHECK_INT(look->hero.left_out, 0);
    CHECK_INT(look->things.left_out, 0);
    const Vec3 middle = vec3_add(vec3_sub(look->her, look->origin), (Vec3){ 0, 0, 0.9f });
    for (int32_t i = 0; i < look->hero.vertex_count; i++) {
        const MeshVertex *v = &look->hero.vertices[i];
        CHECK(isfinite(v->normal.x) &&
              vec3_len(vec3_sub(form_carried(&look->bones, v, v->pos, 1), middle)) < 2.0f);
    }
}

/* a tile left out of the picture is a hole in the meadow */
TEST_F(Meadow, every_place_in_the_picture_has_its_tile_of_grass) {
    const float distances_m[3] = { 7, 24, 40 };
    for (int32_t i = 0; i < 3; i++) {
        fixture->scene.orbit.distance_m = fixture->scene.orbit.prev_distance_m = distances_m[i];
        collect(fixture, &fixture->look);
        const LookScene *look = &fixture->look;
        CHECK(look->tile_count < LOOK_TILES_MAX);
        for (int32_t sample = 0; sample < 81; sample++) {
            const float x = (float)(sample % 9) / 4 - 1, y = (float)(sample / 9) / 4 - 1;
            const Vec3 way = vec3_add(
                look->camera.fwd,
                vec3_add(vec3_scale(look->camera.right, x * ORBIT_HALF_VIEW * look->aspect),
                         vec3_scale(look->camera.up, y * ORBIT_HALF_VIEW)));
            const float far = (look->her.z - look->camera.eye.z) / way.z; /* level ground */
            const Vec3 at = vec3_add(look->camera.eye, vec3_scale(way, far));
            CHECK(has_tile_at(look, at.x, at.y));
        }
    }
}

/* a path of two metres shows its puddles, a bare metre in the turf does not */
TEST_F(Meadow, grass_hides_water_and_closes_over_a_narrow_gap) {
    Sim *sim = &fixture->scene.sim;
    const GroundGrid *grid = sim->grass.grid;
    collect(fixture, &fixture->look);
    const GroundRect awake = fixture->look.grass.awake;
    const int32_t ix = awake.ix0 + 40, iy = awake.iy0 + 40;
    for (int32_t wide = 0; wide <= 8; wide += 4) {
        for (int32_t i = 0; i < 24 * 24; i++) {
            const int32_t x = i % 24 - 8, y = i / 24 - 8;
            const int32_t cell = ground_index(grid, ix + x, iy + y);
            const bool is_bare = x >= 0 && x < wide && y >= 0 && y < wide;
            sim->grass.cover[cell] = is_bare ? 0 : 255;
            sim->puddles.water[cell] = PUDDLES_SKIN + 1500; /* 15 mm */
        }
        collect(fixture, &fixture->look);
        const LookWet middle = fixture->look.wet[41 + 41 * GROUND_ACTIVE_COLS];
        CHECK_INT(middle.wetness, 255);
        CHECK_INT(middle.depth > 0, wide == 8);
        CHECK_INT(fixture->look.has_puddles, wide == 8);
    }
}

TEST_F(Meadow, water_shows_where_the_grass_is_mown) {
    Sim *sim = &fixture->scene.sim;
    collect(fixture, &fixture->look);
    const GroundRect awake = fixture->look.grass.awake;
    for (int32_t mown = 0; mown < 2; mown++) {
        for (int32_t i = 0; i < 12 * 12; i++) {
            const int32_t cell =
                ground_index(sim->grass.grid, awake.ix0 + 36 + i % 12, awake.iy0 + 36 + i / 12);
            sim->grass.cover[cell] = 255;
            sim->grass.max_length_cm[cell] = 60;
            sim->grass.length_cm[cell] = mown ? 45 : 60;    /* as the low cut leaves it */
            sim->puddles.water[cell] = PUDDLES_SKIN + 1500; /* 15 mm */
        }
        collect(fixture, &fixture->look);
        CHECK_INT(fixture->look.wet[41 + 41 * GROUND_ACTIVE_COLS].depth > 0, mown);
    }
}

/* the simulation says how fast the air drifts; the wave in the grass has no speed of its own */
TEST_F(Meadow, wave_in_the_grass_moves_with_the_air_and_waits_when_time_stands) {
    LookScene *look = &fixture->look;
    const WindField *wind = &fixture->scene.sim.wind;
    const Input still = input_neutral();
    for (int32_t i = 0; i < SIM_HZ; i++) { /* she has walked, and comes to a stand first */
        scene_step(&fixture->scene, &still);
    }
    collect(fixture, look);
    const float before_m = look->wave.at_her_m;
    collect(fixture, look);
    CHECK(look->wave.at_her_m == before_m);
    const double from_x_m = wind->drift_x_m, from_y_m = wind->drift_y_m;
    float passed = 0, last = before_m;
    const Vec2 air_from_m = look->air_m;
    for (int32_t i = 0; i < SIM_HZ * 2; i++) {
        scene_step(&fixture->scene, &still);
        collect(fixture, look);
        passed += remainderf(last - look->wave.at_her_m, LOOK_AIR_M);
        last = look->wave.at_her_m;
    }
    const float air_m =
        hypotf((float)(wind->drift_x_m - from_x_m), (float)(wind->drift_y_m - from_y_m));
    CHECK(air_m > 2);
    CHECK_NEAR(passed, air_m, 0.1f);
    const float again_m = 8 * LOOK_SEED_BOX_M; /* and what floats in it goes as far */
    CHECK_NEAR(remainderf(look->air_m.x - air_from_m.x, again_m), wind->drift_x_m - from_x_m, 0.1);
    CHECK_NEAR(remainderf(look->air_m.y - air_from_m.y, again_m), wind->drift_y_m - from_y_m, 0.1);
}

TEST(set_of_the_lane_is_built_once_and_fits) {
    static Meadow lane;
    const SceneConfig config = {
        .def = scene_find("lane"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&lane.scene, &config) && look_scene_init(&lane.look));
    collect(&lane, &lane.look);
    const LookSet *set = &lane.look.set;
    CHECK(set->mesh.letter_count > 5000 && set->lamp_count > 4 && set->pond.z > 0);
    CHECK_INT(set->mesh.left_out, 0);
    CHECK(set->mesh.letter_count < set->mesh.letter_max && set->lamp_count < LOOK_LAMPS);
    const uint32_t hash = mesh_hash(&set->mesh);
    const int32_t vertices = set->mesh.vertex_count;
    collect(&lane, &lane.look);
    CHECK(mesh_hash(&set->mesh) == hash && set->mesh.vertex_count == vertices);
    look_scene_shutdown(&lane.look);
    scene_shutdown(&lane.scene);
}

/* the keys as they arrive from a window: W is up on the screen, and the picture does not turn */
TEST_F(Meadow, keys_move_her_by_the_screen_and_the_wheel_comes_nearer) {
    static const struct {
        Key key;
        Vec2 on_screen;
    } WAYS[4] = {
        { KEY_W, { 0, 1 } }, { KEY_D, { 1, 0 } }, { KEY_S, { 0, -1 } }, { KEY_A, { -1, 0 } }
    };
    Scene *scene = &fixture->scene;
    InputConfig config;
    input_config_defaults(&config);
    InputState *keys = input_create(&config);
    REQUIRE(keys);
    const float yaw_rad = scene->orbit.yaw_rad;
    for (int32_t i = 0; i < 4; i++) {
        input_key_down(keys, WAYS[i].key);
        input_wheel(keys, 1);
        const float wanted_m = scene->orbit.wanted_m;
        scene_run_steps(scene, keys, SIM_HZ);
        CHECK(scene->orbit.wanted_m < wanted_m && scene->orbit.yaw_rad == yaw_rad);
        const Vec3 from = scene->sim.world.ents[scene->marker].pos;
        scene_run_steps(scene, keys, SIM_HZ);
        const Vec3 way = vec3_sub(scene->sim.world.ents[scene->marker].pos, from);
        const OrbitView view = orbit_view(&scene->orbit, &scene->sim.terrain, 1);
        const Vec3 up = { view.up.x, view.up.y, 0 };
        const Vec2 moved =
            vec2_norm((Vec2){ vec3_dot(way, view.right), vec3_dot(way, vec3_norm(up)) });
        CHECK(vec3_len(way) > 0.4f); /* tall grass slows her */
        CHECK(vec2_dot(moved, WAYS[i].on_screen) > 0.98f);
        input_key_up(keys, WAYS[i].key);
    }
    input_destroy(keys);
}

TEST_F(Meadow, stone_flies_up_the_screen_when_she_aims_there) {
    Scene *scene = &fixture->scene;
    Input in = input_neutral();
    in.aim = (Vec2){ 0, 1 };
    in.released[ACT_THROW] = true;
    in.throw_charge_s = 0.5f;
    scene_step(scene, &in);
    const Stones *stones = &scene->sim.stones;
    REQUIRE(stones->thrown == 1);
    const Vec3 from = bodies_pos_at(&scene->sim.bodies, stones->ids[0], 1);
    const Input still = input_neutral();
    for (int32_t i = 0; i < SIM_HZ / 6; i++) {
        scene_step(scene, &still);
    }
    const Vec3 way = vec3_sub(bodies_pos_at(&scene->sim.bodies, stones->ids[0], 1), from);
    const OrbitView view = orbit_view(&scene->orbit, &scene->sim.terrain, 1);
    const Vec2 up = vec2_norm((Vec2){ view.up.x, view.up.y });
    CHECK(vec2_dot(vec2_norm((Vec2){ way.x, way.y }), up) > 0.98f);
}

static bool has_tile_at(const LookScene *look, float x, float y) {
    for (int32_t i = 0; i < look->tile_count; i++) {
        const LookTile tile = look->tiles[i];
        if (x >= tile.x && x <= tile.x + LOOK_TILE_M && y >= tile.y && y <= tile.y + LOOK_TILE_M) {
            return true;
        }
    }
    return false;
}

static bool meadow_setup(Meadow *fixture) {
    const SceneConfig config = {
        .def = scene_find("meadow"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !look_scene_init(&fixture->again)) {
        return false;
    }
    Input in = input_neutral();
    in.move = (Vec2){ 0, 1 };
    for (int32_t i = 0; i < WALK_STEPS; i++) {
        scene_step(&fixture->scene, &in);
    }
    return true;
}

static void meadow_teardown(Meadow *fixture) {
    look_scene_shutdown(&fixture->look);
    look_scene_shutdown(&fixture->again);
    scene_shutdown(&fixture->scene);
}

static void collect(const Meadow *m, LookScene *out) {
    const LookFrom from = { &m->scene.sim, &m->scene.orbit, &m->scene.eye,      NIGHT_DARK,
                            0.5f,          ASPECT,          m->scene.def->dress };
    look_scene_collect(out, &from);
}

/* the middle of the patch it is painted on; the left one comes first */
static Vec3 eye_in_mesh(const LookScene *look, int32_t side) {
    Vec3 sum = { 0, 0, 0 };
    int32_t count = 0, first_part = 0;
    for (int32_t i = 0; i < look->hero.vertex_count; i++) {
        const MeshVertex *v = &look->hero.vertices[i];
        if (v->stuff != STUFF_EYE) {
            continue;
        }
        first_part = first_part ? first_part : v->part;
        if (v->part - first_part == side) {
            sum = vec3_add(sum, form_carried(&look->bones, v, v->pos, 1));
            count++;
        }
    }
    return vec3_add(look->origin, vec3_scale(sum, 1 / fmaxf((float)count, 1)));
}

static uint32_t mesh_hash(const SolidMesh *mesh) {
    uint32_t hash = FNV1A_OFFSET_BASIS;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        hash = fnv1a_bytes(hash, &mesh->letters[i].pos, sizeof mesh->letters[i].pos);
        hash = fnv1a_bytes(hash, &mesh->letters[i].seed, sizeof mesh->letters[i].seed);
    }
    return hash;
}
