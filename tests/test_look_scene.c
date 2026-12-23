/* what the 3D picture is told about the world, without a graphics card */
#include "check.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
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

FIXTURE(Meadow, meadow_setup, meadow_teardown)

TEST_F(Meadow, clouds_take_the_blue_out_of_the_sky_and_hide_the_sun) {
    const Eye *eye = &fixture->scene.eye;
    SkyLight sky = *sim_sky(&fixture->scene.sim);
    const LookLight clear = look_light(&sky, eye, NIGHT_READABLE);
    sky = sky_light_under_clouds(&sky, 1);
    const LookLight closed = look_light(&sky, eye, NIGHT_READABLE);
    CHECK_NEAR(clear.disc_seen, 1, 1e-6f);
    CHECK_NEAR(closed.disc_seen, 0, 1e-6f);
    CHECK(clear.zenith.b > 4 * clear.zenith.r);
    CHECK(closed.zenith.b < 1.3f * closed.zenith.r);
    CHECK(closed.zenith.b < clear.zenith.b);
}

TEST(tricks_are_switched_off_by_name) {
    uint32_t off = 0;
    CHECK(look_tricks_parse("glow", &off) && off == LOOK_GLOW);
    CHECK(look_tricks_parse("letters,haze", &off) && off == (LOOK_LETTERS | LOOK_HAZE));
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
    CHECK(mesh_hash(&fixture->look.hero) == mesh_hash(&fixture->again.hero));
    CHECK_INT(fixture->look.tile_count, fixture->again.tile_count);
    CHECK(memcmp(fixture->look.tiles, fixture->again.tiles,
                 (size_t)fixture->look.tile_count * sizeof *fixture->look.tiles) == 0);
}

TEST_F(Meadow, she_fits_into_the_mesh_and_every_part_of_her_is_near_her) {
    collect(fixture, &fixture->look);
    const LookScene *look = &fixture->look;
    CHECK(look->has_her && look->hero.letter_count > 1000);
    CHECK_INT(look->hero.left_out, 0);
    CHECK_INT(look->things.left_out, 0);
    const Vec3 middle = vec3_add(vec3_sub(look->her, look->origin), (Vec3){ 0, 0, 0.9f });
    for (int32_t i = 0; i < look->hero.vertex_count; i++) {
        const MeshVertex *v = &look->hero.vertices[i];
        CHECK(isfinite(v->normal.x) && vec3_len(vec3_sub(v->pos, middle)) < 2.0f);
    }
}

TEST_F(Meadow, closest_camera_still_has_room_for_all_her_letters) {
    fixture->scene.orbit.distance_m = fixture->scene.orbit.prev_distance_m = 1.6f;
    collect(fixture, &fixture->look);
    CHECK_INT(fixture->look.hero.left_out, 0);
}

TEST_F(Meadow, tiles_of_grass_come_nearest_first) {
    collect(fixture, &fixture->look);
    const Vec3 eye = fixture->look.camera.eye;
    float last_m = 0;
    CHECK(fixture->look.tile_count > 100);
    for (int32_t i = 0; i < fixture->look.tile_count; i++) {
        const LookTile *tile = &fixture->look.tiles[i];
        const float far_m = hypotf(tile->x + 1 - eye.x, tile->y + 1 - eye.y);
        CHECK(far_m >= last_m - 0.01f);
        last_m = far_m;
    }
}

/* the keys as they arrive from a window: ahead is where the camera looks, and she goes there */
TEST_F(Meadow, she_walks_away_from_the_camera_wherever_the_mouse_turned_it) {
    Scene *scene = &fixture->scene;
    InputConfig config;
    input_config_defaults(&config);
    InputState *keys = input_create(&config);
    REQUIRE(keys);
    input_key_down(keys, KEY_W);
    for (int32_t i = 0; i < 4; i++) {
        input_mouse(keys, (Vec2){ 600, 0 }); /* pixels: about a quarter turn */
        input_wheel(keys, 1);
        const float wanted_m = scene->orbit.wanted_m;
        scene_run_steps(scene, keys, SIM_HZ);
        CHECK(scene->orbit.wanted_m < wanted_m);
        const Vec3 from = scene->sim.world.ents[scene->marker].pos;
        scene_run_steps(scene, keys, SIM_HZ);
        const Vec3 way = vec3_sub(scene->sim.world.ents[scene->marker].pos, from);
        const Vec2 ahead = orbit_to_ground(&scene->orbit, (Vec2){ 0, 1 });
        CHECK(vec2_len((Vec2){ way.x, way.y }) > 0.8f);
        CHECK(vec2_norm((Vec2){ way.x, way.y }).x * ahead.x +
                  vec2_norm((Vec2){ way.x, way.y }).y * ahead.y >
              0.98f);
    }
    input_destroy(keys);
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
    const LookFrom from = {
        &m->scene.sim, &m->scene.orbit, &m->scene.eye, NIGHT_DARK, 0.5f, ASPECT
    };
    look_scene_collect(out, &from);
}

static uint32_t mesh_hash(const SolidMesh *mesh) {
    uint32_t hash = FNV1A_OFFSET_BASIS;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        hash = fnv1a_bytes(hash, &mesh->letters[i].pos, sizeof mesh->letters[i].pos);
        hash = fnv1a_bytes(hash, &mesh->letters[i].seed, sizeof mesh->letters[i].seed);
    }
    return hash;
}
