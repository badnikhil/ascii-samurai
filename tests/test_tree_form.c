/* the shape of a tree, and the signs it is made of */
#include "check.h"

#include <math.h>
#include <string.h>

#include "tree_form.h"
#include "tree_signs.h"

#define FORMS 200

static TreeForm form, other; /* too large for the stack */

typedef struct {
    TreeSigns signs;
} Pattern;
static bool pattern_setup(Pattern *fixture);
static void pattern_teardown(Pattern *fixture);
FIXTURE(Pattern, pattern_setup, pattern_teardown)

static Tree grown(int32_t kind, uint32_t seed);

TEST(tree_is_whole_and_stands_on_its_foot) {
    for (int32_t i = 0; i < FORMS; i++) {
        const Tree tree = grown(i % TREE_KINDS, (uint32_t)i);
        tree_form(&tree, &form);
        CHECK_INT(form.left_out, 0);
        CHECK(form.cloud_count > 5 && form.wood_count > 4);
        CHECK_NEAR(vec3_len(form.wood[0].from), 0, 1e-5f);
        float top_m = 0;
        for (int32_t c = 0; c < form.cloud_count; c++) {
            const TreeCloud *cloud = &form.clouds[c];
            const float high_m = TREE_CLOUD_SHAPE[tree.kind].high * cloud->half_m;
            top_m = fmaxf(top_m, cloud->middle.z + high_m);
            CHECK(cloud->half_m > 0.1f && cloud->half_m < tree.crown_m * 1.2f);
            CHECK(cloud->middle.z - high_m > 0.5f); /* none lies on the ground */
        }
        CHECK(top_m > 0.75f * tree.height_m && top_m < 1.15f * tree.height_m);
    }
}

TEST(wood_of_a_tree_hangs_together) {
    for (int32_t i = 0; i < FORMS; i++) {
        const Tree tree = grown(i % TREE_KINDS, (uint32_t)i);
        tree_form(&tree, &form);
        for (int32_t w = 1; w < form.wood_count; w++) {
            float gap_m = 1e9f; /* to the axis of any piece before it */
            for (int32_t b = 0; b < w; b++) {
                const Vec3 way = vec3_sub(form.wood[b].to, form.wood[b].from);
                const Vec3 off = vec3_sub(form.wood[w].from, form.wood[b].from);
                const float t = clampf(vec3_dot(off, way) / vec3_dot(way, way), 0, 1);
                gap_m = fminf(gap_m, vec3_len(vec3_sub(off, vec3_scale(way, t))));
            }
            CHECK(gap_m < 0.10f);
        }
    }
}

TEST(no_two_trees_of_a_kind_are_alike) {
    for (int32_t kind = 0; kind < TREE_KINDS; kind++) {
        Tree a = grown(kind, 1), b = a;
        b.seed = 2;
        tree_form(&a, &form);
        tree_form(&b, &other);
        float apart_m = 0;
        for (int32_t c = 0; c < form.cloud_count && c < other.cloud_count; c++) {
            apart_m =
                fmaxf(apart_m, vec3_len(vec3_sub(form.clouds[c].middle, other.clouds[c].middle)));
        }
        CHECK(apart_m > 0.5f);
        tree_form(&a, &other);
        CHECK(form.cloud_count == other.cloud_count &&
              !memcmp(form.clouds, other.clouds, sizeof(TreeCloud) * (size_t)form.cloud_count));
    }
}

TEST(tree_bends_from_its_foot_to_its_top) {
    const Tree tree = grown(TREE_CEDAR, 1);
    CHECK_NEAR(tree_bend_at(&tree, 0), 0, 1e-6f);
    CHECK_NEAR(tree_bend_at(&tree, tree.height_m), 1, 1e-6f);
    CHECK_NEAR(tree_bend_at(&tree, tree.height_m / 2), 0.3125f, 1e-6f); /* 1/4 * 5/4 */
}

TEST_F(Pattern, signs_can_spell_no_word) {
    for (int32_t i = 0; i < fixture->signs.count; i++) {
        const int32_t code = (int32_t)fixture->signs.signs[i].glyph + ' ';
        REQUIRE(code > ' ' && code < 127);
        CHECK(!strchr("AEIOUPSaeioups", code));
    }
}

TEST_F(Pattern, every_cloud_has_its_signs_and_a_far_one_fewer) {
    int32_t in_range[SIGN_RANGES] = { 0 };
    for (int32_t i = 0; i < SIGN_PATTERNS; i++) {
        const int32_t near = fixture->signs.foliage[i][SIGNS_NEAR].count;
        const int32_t far = fixture->signs.foliage[i][SIGNS_FAR].count;
        if (i % SIGN_SIZES > 0) { /* the smallest is for flowers, and nobody else wears it */
            CHECK(near > 60);
            CHECK(far > 20 && far < 0.65f * (float)near);
        }
        for (int32_t range = 0; range < SIGN_RANGES; range++) {
            CHECK(fixture->signs.foliage[i][range].count > 0);
            in_range[range] += fixture->signs.foliage[i][range].count;
        }
    }
    /* of all together: the smallest clouds have few in any */
    for (int32_t range = 1; range < SIGN_RANGES; range++) {
        CHECK(in_range[range] < in_range[range - 1] / 2);
    }
    const SignRun bark = fixture->signs.bark[SIGNS_FARTHEST];
    CHECK_INT(bark.first + bark.count, fixture->signs.count); /* all had room */
    CHECK_INT(fixture->signs.bark[SIGNS_NEAR].count, BARK_ROWS * BARK_COLS);
    CHECK_INT(fixture->signs.bark[SIGNS_FAR].count, BARK_ROWS * BARK_COLS / 4);
    CHECK(bark.count > 0);
}

/* A % or an 8 has ink out to a quarter of its height, so two of them that touch are less than half
 * a height apart. In the picture, from 46 degrees above. */
TEST_F(Pattern, no_sign_stands_on_another) {
    const CloudShape shape = TREE_CLOUD_SHAPE[TREE_CHERRY];
    const float up = hypotf(shape.deep * 0.717f, shape.high * 0.697f);
    int32_t touch = 0, seen = 0;
    for (int32_t p = FOLIAGE_CHERRY * SIGN_SIDES * SIGN_SIZES; p < (FOLIAGE_CHERRY + 1) * SIGN_SIDES * SIGN_SIZES; p++) {
        const SignRun run = fixture->signs.foliage[p][SIGNS_NEAR];
        const TreeSign *signs = &fixture->signs.signs[run.first];
        const float half_m = SIGN_CLOUD_M[p % SIGN_SIZES];
        for (int32_t i = 0; i < run.count * run.count; i++) {
            const TreeSign a = signs[i / run.count], b = signs[i % run.count];
            if (i / run.count >= i % run.count || !strchr("%&8x", (int)a.glyph + ' ') ||
                !strchr("%&8x", (int)b.glyph + ' ')) {
                continue;
            }
            const float x = (a.on.x - b.on.x) * half_m + a.aside_m.x - b.aside_m.x;
            const float y = (a.on.y - b.on.y) * half_m * up + a.aside_m.y - b.aside_m.y;
            touch += hypotf(x, y) < 0.42f * a.tall_m;
            seen++;
        }
    }
    CHECK(seen > 1000);
    CHECK_INT(touch, 0);
}

TEST(cloud_wears_the_pattern_nearest_to_its_size) {
    CHECK_INT(tree_signs_pattern(FOLIAGE_PINE, 0, 0.1f), 5);
    CHECK_INT(tree_signs_pattern(FOLIAGE_PINE, 0, 0.95f), 6);
    CHECK_INT(tree_signs_pattern(FOLIAGE_PINE, 0, 9), 7);
    CHECK_INT(tree_signs_pattern(FOLIAGE_PINE, -1, 0.1f), 1);
    CHECK_INT(tree_signs_pattern(FOLIAGE_CEDAR, 1, 9), 23);
    CHECK_INT(tree_signs_pattern(FOLIAGE_BLOSSOM, -1, 0.1f), 60);
}

static bool pattern_setup(Pattern *fixture) {
    return tree_signs_make(&fixture->signs);
}

static void pattern_teardown(Pattern *fixture) {
    tree_signs_free(&fixture->signs);
}

static Tree grown(int32_t kind, uint32_t seed) {
    const float open = (float)(seed % 3) / 2;
    return tree_grown((TreeSort){ (TreeKind)kind, open, seed }, (Vec3){ 100, 100, 5 });
}
