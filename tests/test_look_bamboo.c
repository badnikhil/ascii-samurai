#include "check.h"

#include <math.h>

#include "look_bamboo.h"

#define TILES 16
#define SIDE_M (TILES * BAMBOO_TILE_M)
#define CULMS (SIDE_M * SIDE_M / 4)

typedef struct { /* a culm every 2 m on level ground, seen from the south */
    Bamboo bamboo;
    LookBamboo look;
    BambooSight sight;
    BambooCulm culms[CULMS];
    int32_t first[TILES * TILES + 1];
    float lean_x[CULMS], lean_y[CULMS], rate_x[CULMS], rate_y[CULMS];
} Rows;

static bool rows_setup(Rows *fixture);
static void rows_teardown(Rows *fixture);
static bool holds(const Rows *rows, BambooGroup group, int32_t culm);
static bool is_point_seen(const BambooSight *sight, Vec3 at);

FIXTURE(Rows, rows_setup, rows_teardown)

TEST_F(Rows, every_culm_of_which_a_point_is_in_the_picture_is_drawn) {
    look_bamboo_collect(&fixture->look, &fixture->bamboo, &fixture->sight);
    int32_t seen = 0, missing = 0;
    for (int32_t i = 0; i < CULMS; i++) {
        const BambooCulm *culm = &fixture->culms[i];
        bool is_seen = false;
        for (float up_m = 0; up_m <= culm->height_m; up_m += 0.25f) {
            is_seen |= is_point_seen(&fixture->sight, (Vec3){ culm->x_m, culm->y_m, up_m });
        }
        seen += is_seen;
        missing += is_seen && !holds(fixture, BAMBOO_IN_SIGHT, i);
    }
    CHECK(seen > 25);
    CHECK_INT(missing, 0);
    CHECK(fixture->look.group[BAMBOO_IN_SIGHT].count < 2 * seen); /* and not many for nothing */
}

/* followed along the light, not as the module does it */
TEST_F(Rows, every_culm_whose_shadow_falls_into_the_picture_throws_it) {
    look_bamboo_collect(&fixture->look, &fixture->bamboo, &fixture->sight);
    const Vec3 to = fixture->sight.to_light;
    int32_t only_shadow = 0, missing = 0;
    for (int32_t i = 0; i < CULMS; i++) {
        const BambooCulm *culm = &fixture->culms[i];
        bool is_shading = false;
        for (float up_m = 0; up_m <= culm->height_m; up_m += 0.25f) {
            const Vec3 on_ground = { culm->x_m - to.x / to.z * up_m, culm->y_m - to.y / to.z * up_m,
                                     0 };
            is_shading |= is_point_seen(&fixture->sight, on_ground);
        }
        missing += is_shading && !holds(fixture, BAMBOO_SHADES_FAR, i);
        only_shadow += is_shading && !holds(fixture, BAMBOO_IN_SIGHT, i);
    }
    CHECK(only_shadow > 5);
    CHECK_INT(missing, 0);
}

TEST_F(Rows, sharp_shadows_are_only_drawn_of_what_stands_near_her) {
    look_bamboo_collect(&fixture->look, &fixture->bamboo, &fixture->sight);
    const Vec3 her = fixture->sight.her;
    const LookCulms near = fixture->look.group[BAMBOO_SHADES_NEAR];
    CHECK(near.count > 4 && near.count < 200);
    for (int32_t i = 0; i < CULMS; i++) {
        const float dx = fixture->culms[i].x_m - her.x, dy = fixture->culms[i].y_m - her.y;
        CHECK(hypotf(dx, dy) > 4 || holds(fixture, BAMBOO_SHADES_NEAR, i));
    }
}

TEST_F(Rows, culm_comes_with_its_lean_at_the_moment_of_the_picture) {
    for (int32_t i = 0; i < CULMS; i++) {
        fixture->lean_x[i] = 0.3f;
        fixture->rate_x[i] = 2;
    }
    fixture->sight.back_s = 0.01f;
    fixture->sight.origin = (Vec3){ 10, 20, 1 };
    look_bamboo_collect(&fixture->look, &fixture->bamboo, &fixture->sight);
    const LookCulms seen = fixture->look.group[BAMBOO_IN_SIGHT];
    REQUIRE(seen.count > 0);
    const LookCulm culm = fixture->look.culms[seen.first];
    CHECK_NEAR(culm.lean.x, 0.28, 1e-6);
    const BambooCulm *planted = &fixture->culms[culm.seed];
    CHECK_NEAR(culm.foot.x, planted->x_m - 10, 1e-5);
    CHECK_NEAR(culm.foot.y, planted->y_m - 20, 1e-5);
    CHECK_NEAR(culm.foot.z, -1, 1e-5);
}

TEST_F(Rows, shoots_are_only_drawn_in_their_season) {
    int32_t drawn[2];
    for (int32_t i = 0; i < CULMS; i++) {
        fixture->culms[i].leaf_from = i % 2 ? 1 : 0.5f;
    }
    for (int32_t in_season = 0; in_season < 2; in_season++) {
        fixture->bamboo.shoots_stand = in_season;
        look_bamboo_collect(&fixture->look, &fixture->bamboo, &fixture->sight);
        const LookCulms seen = fixture->look.group[BAMBOO_IN_SIGHT];
        drawn[in_season] = 0;
        for (int32_t i = seen.first; i < seen.first + seen.count; i++) {
            drawn[in_season] += fixture->look.culms[i].has_leaves == 0;
        }
    }
    CHECK_INT(drawn[0], 0);
    CHECK(drawn[1] > 10);
}

static bool rows_setup(Rows *fixture) {
    fixture->bamboo = (Bamboo){ .count = CULMS,
                                .tiles_x = TILES,
                                .tiles_y = TILES,
                                .first = fixture->first,
                                .culms = fixture->culms,
                                .lean_x = fixture->lean_x,
                                .lean_y = fixture->lean_y,
                                .rate_x = fixture->rate_x,
                                .rate_y = fixture->rate_y };
    int32_t count = 0;
    for (int32_t tile = 0; tile < TILES * TILES; tile++) {
        fixture->first[tile] = count;
        for (int32_t i = 0; i < BAMBOO_TILE_M * BAMBOO_TILE_M / 4; i++, count++) {
            fixture->culms[count] = (BambooCulm){
                .x_m = (float)(tile % TILES * BAMBOO_TILE_M + i % 4 * 2) + 1,
                .y_m = (float)(tile / TILES * BAMBOO_TILE_M + i / 4 * 2) + 1,
                .height_m = 12,
                .radius_m = 0.04f,
                .leaf_from = 0.5f,
                .seed = (uint32_t)count,
            };
        }
    }
    fixture->first[TILES * TILES] = count;
    const Vec3 her = { SIDE_M / 2, SIDE_M / 2, 0 };
    fixture->sight = (BambooSight){
        .camera = { .eye = { her.x, her.y - 14.4f, 19.2f },
                    .fwd = { 0, 0.6f, -0.8f },
                    .right = { 1, 0, 0 },
                    .up = { 0, 0.8f, 0.6f } },
        .across = 0.29f,
        .over = 0.16f,
        .her = her,
        .to_light = { 0.64f, 0.48f, 0.6f },
        .shadow_near_m = 5.5f,
    };
    return look_bamboo_init(&fixture->look);
}

static void rows_teardown(Rows *fixture) {
    look_bamboo_shutdown(&fixture->look);
}

static bool holds(const Rows *rows, BambooGroup group, int32_t culm) {
    const LookCulms in = rows->look.group[group];
    for (int32_t i = in.first; i < in.first + in.count; i++) {
        if (rows->look.culms[i].seed == (uint32_t)culm) {
            return true;
        }
    }
    return false;
}

static bool is_point_seen(const BambooSight *sight, Vec3 at) {
    const Vec3 way = vec3_sub(at, sight->camera.eye);
    const float ahead = vec3_dot(way, sight->camera.fwd);
    return ahead > 0.1f && fabsf(vec3_dot(way, sight->camera.right)) < sight->across * ahead &&
           fabsf(vec3_dot(way, sight->camera.up)) < sight->over * ahead;
}
