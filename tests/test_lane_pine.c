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
#define SLANT_RAD 0.43f   /* of a / in the font */
#define HALF_STROKE 0.30f /* of the ink of | and /, in heights of a letter */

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

typedef struct {
    Vec2 from, to;
} Stroke;

/* | / and \ as the font draws them, a little short of their ends; false: another letter */
static bool stroke_of(const MeshLetter *letter, Stroke *out_stroke) {
    const char sign = (char)(' ' + letter->place.x);
    if (letter->stuff != THING_NEEDLE || !(sign == '|' || sign == '/' || sign == '\\')) {
        return false;
    }
    const Vec3 right = look_picture_right(), up = vec3_cross(look_to_eye(), right);
    const Vec2 at = { vec3_dot(letter->pos, right), vec3_dot(letter->pos, up) };
    const Vec2 head = { -vec3_dot(letter->grain, right), -vec3_dot(letter->grain, up) };
    const float turn =
        atan2f(head.x, head.y) + (sign == '/' ? SLANT_RAD : 0) - (sign == '\\' ? SLANT_RAD : 0);
    const float half_m = HALF_STROKE * 2 * letter->half_m.y;
    const Vec2 way = { sinf(turn) * half_m, cosf(turn) * half_m };
    *out_stroke = (Stroke){ vec2_sub(at, way), vec2_add(at, way) };
    return true;
}

static float side_of(Stroke line, Vec2 at) {
    const Vec2 way = vec2_sub(line.to, line.from), off = vec2_sub(at, line.from);
    return way.x * off.y - way.y * off.x;
}

static bool cross(Stroke a, Stroke b) {
    return side_of(a, b.from) * side_of(a, b.to) < 0 && side_of(b, a.from) * side_of(b, a.to) < 0;
}

/* each needle is whole: none lies across another */
TEST_F(Tree, no_needle_crosses_another) {
    const SolidMesh *mesh = &fixture->mesh;
    static Stroke strokes[LETTERS];
    int32_t count = 0, crossings = 0;
    for (int32_t i = 0; i < mesh->letter_count; i++) {
        if (stroke_of(&mesh->letters[i], &strokes[count])) {
            for (int32_t k = 0; k < count; k++) {
                crossings += cross(strokes[k], strokes[count]);
            }
            count++;
        }
    }
    CHECK(count > 1000);
    CHECK_INT(crossings, 0);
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
