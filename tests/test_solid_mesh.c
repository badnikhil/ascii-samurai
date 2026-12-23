/* nets of points become surfaces with normals, and letters that stay where they are on them */
#include "check.h"

#include <math.h>
#include <string.h>

#include "solid_mesh.h"

#define BALL_COLS 24
#define BALL_ROWS 13
#define RADIUS_M 0.5f
static const Vec2 LETTER_M = { 0.05f, 0.08f };

typedef struct {
    SolidMesh mesh;
    Vec3 points[BALL_COLS * BALL_ROWS];
} Ball;

static bool ball_setup(Ball *fixture);
static void ball_teardown(Ball *fixture);
static MeshNet ball_net(Ball *b, float stretch);

FIXTURE(Ball, ball_setup, ball_teardown)

TEST_F(Ball, normals_point_outwards_and_have_length_one) {
    const MeshNet net = ball_net(fixture, 1);
    mesh_add_net(&fixture->mesh, &net);
    CHECK(fixture->mesh.vertex_count >= BALL_COLS * BALL_ROWS);
    CHECK_INT(fixture->mesh.index_count % 3, 0);
    for (int32_t i = 0; i < fixture->mesh.vertex_count; i++) {
        const MeshVertex *v = &fixture->mesh.vertices[i];
        CHECK_NEAR(vec3_len(v->normal), 1, 1e-4);
        CHECK(vec3_dot(v->normal, vec3_norm(v->pos)) > 0.96f);
    }
    for (int32_t i = 0; i < fixture->mesh.index_count; i++) {
        CHECK(fixture->mesh.indices[i] < (uint32_t)fixture->mesh.vertex_count);
    }
}

TEST_F(Ball, letters_lie_in_the_surface_and_stand_upright) {
    const MeshNet net = ball_net(fixture, 1);
    mesh_add_letters(&fixture->mesh, &net, LETTER_M);
    CHECK(fixture->mesh.letter_count > 100);
    for (int32_t i = 0; i < fixture->mesh.letter_count; i++) {
        const MeshLetter *letter = &fixture->mesh.letters[i];
        CHECK_NEAR(vec3_len(letter->pos), RADIUS_M, 0.03f * RADIUS_M);
        CHECK(vec3_dot(letter->normal, vec3_norm(letter->pos)) > 0.94f);
        CHECK_NEAR(vec3_dot(letter->normal, letter->grain), 0, 1e-3);
        CHECK(letter->grain.z <= 0.05f); /* down the net */
    }
}

/* cloth stretches all the time: its letters must not be dealt out anew */
TEST_F(Ball, letters_keep_their_number_while_the_net_stretches_a_little) {
    MeshNet net = ball_net(fixture, 1);
    mesh_add_letters(&fixture->mesh, &net, LETTER_M);
    const int32_t count = fixture->mesh.letter_count;
    const uint32_t seed = fixture->mesh.letters[count / 2].seed;
    for (int32_t i = 0; i < 20; i++) {
        mesh_clear(&fixture->mesh);
        net = ball_net(fixture, 1 + 0.15f * sinf((float)i));
        mesh_add_letters(&fixture->mesh, &net, LETTER_M);
        CHECK_INT(fixture->mesh.letter_count, count);
        CHECK(fixture->mesh.letters[count / 2].seed == seed);
    }
    mesh_clear(&fixture->mesh);
    net = ball_net(fixture, 2);
    mesh_add_letters(&fixture->mesh, &net, LETTER_M);
    CHECK(fixture->mesh.letter_count > 3 * count); /* twice as large is another matter */
}

TEST_F(Ball, letter_size_changes_in_steps_and_not_back_and_forth_at_a_border) {
    SolidMesh *mesh = &fixture->mesh;
    mesh_scale_letters(mesh, 0.5f);
    CHECK_NEAR(mesh->letter_scale, 0.5f, 1e-4);
    const float border = 0.5f * exp2f(0.25f); /* half a step up */
    for (int32_t i = 0; i < 10; i++) {
        mesh_scale_letters(mesh, border * (i & 1 ? 1.05f : 0.95f));
        CHECK_NEAR(mesh->letter_scale, 0.5f, 1e-4);
    }
    mesh_scale_letters(mesh, 0.7f);
    CHECK_NEAR(mesh->letter_scale, 0.7071f, 1e-3);
}

TEST(what_does_not_fit_is_left_out_and_counted) {
    Ball small;
    memset(&small, 0, sizeof small);
    REQUIRE(mesh_init(&small.mesh, 10, 10, 10));
    const MeshNet net = ball_net(&small, 1);
    mesh_add_net(&small.mesh, &net);
    mesh_add_letters(&small.mesh, &net, LETTER_M);
    CHECK_INT(small.mesh.vertex_count, 0);
    CHECK_INT(small.mesh.letter_count, 0);
    CHECK_INT(small.mesh.left_out, 2);
    mesh_shutdown(&small.mesh);
}

static bool ball_setup(Ball *fixture) {
    return mesh_init(&fixture->mesh, 1000, 6000, 20000);
}

static void ball_teardown(Ball *fixture) {
    mesh_shutdown(&fixture->mesh);
}

/* from the top down */
static MeshNet ball_net(Ball *b, float stretch) {
    MeshRing rings[BALL_ROWS];
    for (int32_t i = 0; i < BALL_ROWS; i++) {
        const float angle = PI_F * (0.01f + 0.98f * (float)i / (BALL_ROWS - 1));
        const float wide_m = RADIUS_M * stretch * sinf(angle);
        rings[i] = (MeshRing){ { 0, 0, RADIUS_M * stretch * cosf(angle) },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    mesh_net_round(rings, BALL_ROWS, BALL_COLS, b->points);
    return (MeshNet){ b->points, BALL_COLS, BALL_ROWS, true, 1, 1 };
}
