/* which trees the 3D picture gets, and how */
#include "check.h"

#include <math.h>

#include "look_trees.h"

#define FOCUS (Vec3){ 100, 100, 0 }

typedef struct {
    Trees trees;
    Colliders colliders;
    LookTrees look;
    TreesSeen seen;
    OrbitView camera;
} Grove;
static bool wood_setup(Grove *fixture);
static void wood_teardown(Grove *fixture);
FIXTURE(Grove, wood_setup, wood_teardown)

static void plant(Grove *wood, TreeKind kind, Vec2 at);
static void look_from(Grove *wood, float distance_m);
static void collect(Grove *wood);

TEST_F(Grove, tree_in_the_picture_is_there_whole) {
    plant(fixture, TREE_PINE, (Vec2){ 101, 102 });
    look_from(fixture, 60); /* so that all of it fits in */
    collect(fixture);
    static TreeForm form;
    tree_form(&fixture->trees.items[0], &form);
    CHECK_INT(fixture->look.clouds.count, form.cloud_count);
    CHECK_INT(fixture->look.cast_wood[1].count, form.wood_count);
    CHECK_NEAR(fixture->look.clouds.items[0].at.x, 1 + form.clouds[0].middle.x, 0.05f);
}

TEST_F(Grove, tree_beside_the_picture_only_throws_its_shadow_into_it) {
    plant(fixture, TREE_PINE, (Vec2){ 100 + 17.3f, 100 - 10 }); /* 20 m to the right */
    collect(fixture);
    CHECK_INT(fixture->look.clouds.count, 0);
    CHECK_INT(fixture->look.wood.count, 0);
    CHECK(fixture->look.cast_clouds[1].count > 5);
}

TEST_F(Grove, tree_far_away_costs_nothing) {
    plant(fixture, TREE_PINE, (Vec2){ 300, 100 });
    collect(fixture);
    CHECK_INT(fixture->look.cast_clouds[1].count + fixture->look.clouds.count, 0);
}

/* near signs fade as the far ones come, and one or the other is always there */
TEST_F(Grove, signs_change_to_the_far_ones_without_a_gap) {
    plant(fixture, TREE_CHERRY, (Vec2){ 100, 100 });
    float last = 0;
    bool saw_both = false;
    for (float distance_m = 26; distance_m <= 56; distance_m += 0.25f) {
        look_from(fixture, distance_m);
        collect(fixture);
        const LookTrees *look = &fixture->look;
        float far = 0, near = 0;
        for (int32_t run = 0; run < TREE_SIGN_RUNS; run++) {
            for (int32_t i = 0; i < look->by_pattern[run].count; i++) {
                const float share =
                    look->signed_clouds.items[look->by_pattern[run].first + i].own.x;
                *(run % SIGN_RANGES >= SIGNS_FAR ? &far : &near) += share;
            }
        }
        const float clouds = (float)look->clouds.count;
        CHECK_NEAR((far + near) / clouds, 1, 1e-4f);
        CHECK(fabsf(far / clouds - last) < 0.12f);
        last = far / clouds;
        saw_both = saw_both || (far > 0 && near > 0);
    }
    CHECK_NEAR(last, 1, 1e-4f);
    CHECK(saw_both);
}

/* as much crown and wood as before, by a fraction of the signs */
TEST_F(Grove, far_tree_has_fewer_clouds_and_ever_larger_signs) {
    plant(fixture, TREE_MAPLE, (Vec2){ 100, 100 });
    look_from(fixture, 45);
    collect(fixture);
    const int32_t whole = fixture->look.clouds.count + fixture->look.far_clouds.count;
    look_from(fixture, 160);
    collect(fixture);
    CHECK_INT(fixture->look.clouds.count, 0);
    CHECK(fixture->look.far_clouds.count > 0 && fixture->look.far_clouds.count < whole / 2);
    CHECK_INT(fixture->look.signed_wood[SIGNS_FAR].count, 0);
    CHECK(fixture->look.signed_wood[SIGNS_FARTHER].count > 0);
}

/* through a lens seven times as wide it is as small as from seven times as far */
TEST_F(Grove, wide_lens_counts_as_far_off) {
    plant(fixture, TREE_MAPLE, (Vec2){ 100, 100 });
    look_from(fixture, 24);
    fixture->camera.half_view = 7 * ORBIT_HALF_VIEW;
    collect(fixture);
    CHECK_INT(fixture->look.clouds.count, 0);
    CHECK(fixture->look.far_clouds.count > 0);
}

TEST_F(Grove, crown_does_not_close_round_the_lens) {
    const Vec3 back = vec3_scale(fixture->camera.fwd, -7);
    plant(fixture, TREE_MAPLE, (Vec2){ 100 + back.x, 100 + back.y });
    look_from(fixture, 7);
    collect(fixture);
    const LookTrees *look = &fixture->look;
    for (int32_t i = 0; i < look->clouds.count; i++) {
        const Vec4 at = look->clouds.items[i].at;
        const Vec3 way = vec3_sub((Vec3){ at.x + 100, at.y + 100, at.z }, fixture->camera.eye);
        CHECK(vec3_len(way) - at.w > 1.0f);
    }
}

TEST_F(Grove, picture_follows_the_wind_between_two_steps) {
    plant(fixture, TREE_CEDAR, (Vec2){ 100, 100 });
    collect(fixture);
    const float still = fixture->look.clouds.items[0].at.x;
    const float part =
        tree_bend_at(&fixture->trees.items[0], fixture->look.shapes.clouds[0].middle.z);
    fixture->trees.sway[0].tip_m = (Vec2){ 0.8f, 0 };
    fixture->seen.alpha = 0.5f;
    collect(fixture);
    CHECK_NEAR(fixture->look.clouds.items[0].at.x - still, 0.4f * part, 1e-3f);
}

TEST(leaves_follow_the_year) {
    const Tree maple = tree_grown((TreeSort){ TREE_MAPLE, 0, 1 }, FOCUS);
    const Tree cherry = tree_grown((TreeSort){ TREE_CHERRY, 0, 1 }, FOCUS);
    const Tree pine = tree_grown((TreeSort){ TREE_PINE, 0, 1 }, FOCUS);
    const TreeDress june = tree_dress(&maple, 172), november = tree_dress(&maple, 326);
    CHECK(june.colour.y > 1.5f * june.colour.x);
    CHECK(november.colour.x > 3 * november.colour.y);
    CHECK_NEAR(tree_dress(&maple, 20).leaves, 0, 1e-6f);
    const TreeDress bloom = tree_dress(&cherry, 96);
    CHECK(bloom.colour.x > bloom.colour.y && bloom.colour.z > bloom.colour.y);
    CHECK_NEAR(tree_dress(&pine, 20).leaves, 1, 1e-6f);
}

TEST_F(Grove, bare_tree_keeps_its_wood) {
    plant(fixture, TREE_MAPLE, (Vec2){ 100, 100 });
    fixture->seen.day_of_year = 20;
    collect(fixture);
    CHECK_INT(fixture->look.clouds.count, 0);
    CHECK(fixture->look.wood.count > 5);
}

static bool wood_setup(Grove *fixture) {
    look_from(fixture, 24);
    fixture->seen = (TreesSeen){ .trees = &fixture->trees,
                                 .camera = &fixture->camera,
                                 .origin = FOCUS,
                                 .about = FOCUS,
                                 .to_light = { 0.6f, 0, 0.8f },
                                 .aspect = 16.0f / 9,
                                 .alpha = 1,
                                 .far_quality = 1,
                                 .day_of_year = 172 };
    return trees_init(&fixture->trees, 4) && colliders_init(&fixture->colliders, 4) &&
           look_trees_init(&fixture->look);
}

static void wood_teardown(Grove *fixture) {
    trees_shutdown(&fixture->trees);
    colliders_shutdown(&fixture->colliders);
    look_trees_shutdown(&fixture->look);
}

static void plant(Grove *wood, TreeKind kind, Vec2 at) {
    const Tree tree = tree_grown((TreeSort){ kind, 0.5f, 9 }, (Vec3){ at.x, at.y, 0 });
    trees_add(&wood->trees, &tree);
    CHECK(trees_settle(&wood->trees, &wood->colliders));
}

/* down at 45 degrees, over the ground as the game's camera looks */
static void look_from(Grove *wood, float distance_m) {
    const float s = sqrtf(0.5f);
    const Vec3 fwd = { 0.5f * s, 0.8660254f * s, -s }, right = { 0.8660254f, -0.5f, 0 };
    wood->camera = (OrbitView){ vec3_sub(FOCUS, vec3_scale(fwd, distance_m)), fwd, right,
                                vec3_cross(right, fwd), distance_m, ORBIT_HALF_VIEW, 0 };
}

static void collect(Grove *wood) {
    look_trees_collect(&wood->look, &wood->seen);
}
