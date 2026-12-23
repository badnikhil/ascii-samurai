/* The pine of the 3D picture: made of characters, each whole, and full enough to hide who is
 * under it. How it looks is for the eye. */
#include "check.h"

#include <math.h>

#include "lane_pine.h"
#include "look_set.h"

#define VERTICES 24000
#define INDICES 130000
#define LETTERS 60000
#define SPACE 0.0f
#define NEEDLE_THICK_M 0.004f /* less than the thinnest stroke: closer middles are one on another \
                               */

typedef struct {
    SolidMesh mesh;
} Tree;

static bool tree_setup(Tree *fixture) {
    if (!mesh_init(&fixture->mesh, VERTICES, INDICES, LETTERS)) {
        return false;
    }
    pine_grow(&fixture->mesh, (Vec3){ 3, -2, 0.5f });
    return true;
}

static void tree_teardown(Tree *fixture) {
    mesh_shutdown(&fixture->mesh);
}

FIXTURE(Tree, tree_setup, tree_teardown)

static Vec2 seen_at(Vec3 pos) {
    const Vec3 right = look_picture_right(), up = vec3_cross(look_to_eye(), right);
    return (Vec2){ vec3_dot(pos, right), vec3_dot(pos, up) };
}

TEST_F(Tree, every_letter_has_room_and_is_in_the_font) {
    const SolidMesh *mesh = &fixture->mesh;
    CHECK_INT(mesh->left_out, 0);
    int32_t needles = 0, bark = 0;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        const MeshLetter *letter = &mesh->letters[i];
        CHECK(letter->place.x >= 0 && letter->place.x <= '~' - ' ');
        CHECK(isfinite(letter->pos.x) && isfinite(letter->normal.x));
        needles += letter->stuff == THING_NEEDLE && letter->place.x > SPACE;
        bark += letter->stuff == THING_BARK;
    }
    CHECK(needles > 1500 && bark > 200);
}

TEST_F(Tree, no_needle_stands_on_another) {
    const SolidMesh *mesh = &fixture->mesh;
    int32_t on_another = 0;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        const MeshLetter *one = &mesh->letters[i];
        for (int32_t k = 0; k < i && one->stuff == THING_NEEDLE && one->place.x > SPACE; k++) {
            const MeshLetter *two = &mesh->letters[k];
            on_another += two->stuff == THING_NEEDLE && two->place.x > SPACE &&
                          vec2_len(vec2_sub(seen_at(one->pos), seen_at(two->pos))) < NEEDLE_THICK_M;
        }
    }
    CHECK_INT(on_another, 0);
}

/* bark, the dark behind the needles, needles: a later letter covers an earlier one */
TEST_F(Tree, letters_come_in_the_order_in_which_they_hide_each_other) {
    const SolidMesh *mesh = &fixture->mesh;
    int32_t before = 0;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        const MeshLetter *letter = &mesh->letters[i];
        const int32_t rank = letter->stuff == THING_BARK ? 0 : letter->place.x > SPACE ? 2 : 1;
        CHECK(rank >= before);
        before = rank;
    }
}

TEST_F(Tree, same_tree_wherever_it_stands) {
    SolidMesh other;
    REQUIRE(mesh_init(&other, VERTICES, INDICES, LETTERS));
    pine_grow(&other, (Vec3){ 0, 0, 0 });
    CHECK_INT(other.letter_count, fixture->mesh.letter_count);
    mesh_shutdown(&other);
}
