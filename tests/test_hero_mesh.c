/* Her mesh in every move she knows, and in a gale: nothing turned inside out, no hole where two
 * parts meet, nothing torn, and letters that stay where and what they are. */
#include "check.h"

#include <stdlib.h>
#include <string.h>

#include "hero_form.h"
#include "hero_mesh.h"
#include "hero_shape.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define PARTS_MAX 96
#define GALE_MPS 18.0f
/* of any triangle: torn cloth would have longer ones; a sleeve is closed across its bag */
#define LONGEST_EDGE_M 0.20f
#define LONGEST_IN_SLEEVE_M 0.32f
#define SMALLEST_M3 1e-9f

/* by the order they are put on in */
enum {
    PART_NECK = 0,
    PART_ROBE = 1,
    PART_WAISTBAND = 5,
    PART_FACE = 8,
    PART_HAND = 24,
    PART_HAKAMA = 36,
    PART_SLEEVE = 37,
    PART_LEG = 49,
    PART_SOCK,
    PART_FOOT,
    PART_BLADE = 61,
    PART_HILT = 63,
    PART_COUNT = 70
};
#define PARTS_OF_A_HAND 6
#define PARTS_OF_A_LEG 6

typedef struct {
    int32_t first_vertex, vertices, first_index, indices;
} Part;

typedef struct {
    Scene scene;
    SolidMesh mesh;
    Part part[PARTS_MAX];
    int32_t part_count, step;
} Studio;

static void put_her_on(Studio *s);

static bool studio_open(Studio *s) {
    Settings settings;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, VIEW_SIDE, 16 };
    if (!scene_init(&s->scene, &config) || !mesh_init(&s->mesh, 24000, 130000, 60000)) {
        return false;
    }
    put_her_on(s);
    return true;
}

static void studio_close(Studio *s) {
    mesh_shutdown(&s->mesh);
    scene_shutdown(&s->scene);
}

FIXTURE(Studio, studio_open, studio_close)

static void add_her(SolidMesh *mesh, const Scene *scene) {
    const Sim *sim = &scene->sim;
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword };
    mesh_clear(mesh);
    hero_mesh_add(mesh, &her, sim->gait.body.joint[JOINT_PELVIS], 1);
}

/* The parts are found by what hangs together: the first index of one is above all before it. */
static void put_her_on(Studio *s) {
    add_her(&s->mesh, &s->scene);
    const SolidMesh *m = &s->mesh;
    s->part_count = 0;
    uint32_t beyond = 0;
    for (int32_t i = 0; i < m->index_count; i += 6) {
        if (m->indices[i] >= beyond && s->part_count < PARTS_MAX) {
            s->part[s->part_count++] =
                (Part){ .first_vertex = (int32_t)m->indices[i], .first_index = i };
        }
        beyond = m->indices[i + 5] >= beyond ? m->indices[i + 5] + 1 : beyond;
        Part *part = &s->part[s->part_count - 1];
        part->indices = i + 6 - part->first_index;
        part->vertices = (int32_t)beyond - part->first_vertex;
    }
}

/* Stands, walks, runs, jumps, draws, cuts five times, puts the sword away; in the second half the
 * same in a gale. False at the end. */
#define SHOW_STEPS 1100
static bool next_move(Studio *s, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        const int32_t at = s->step++ % (SHOW_STEPS / 2);
        if (s->step == SHOW_STEPS / 2) {
            wind_set_mean(&s->scene.sim.wind, (Vec2){ 0.6f * GALE_MPS, 0.8f * GALE_MPS });
        }
        Input in = input_neutral();
        if (at > 30 && at < 260) {
            in.move = (Vec2){ cosf(0.02f * (float)at), sinf(0.02f * (float)at) };
            in.held[ACT_RUN] = at > 110;
        }
        in.pressed[ACT_JUMP] = in.held[ACT_JUMP] = at == 200;
        in.pressed[ACT_ATTACK] = at >= 280 && at < 460 && at % 36 == 28;
        in.pressed[ACT_SHEATHE] = at == 480;
        scene_step(&s->scene, &in);
    }
    put_her_on(s);
    return s->step <= SHOW_STEPS;
}

static Vec3 corner(const SolidMesh *m, int32_t index) {
    return m->vertices[m->indices[index]].pos;
}

/* How often the part goes round the point: 1 inside, 0 outside, between them near an opening
 * (van Oosterom and Strackee 1983, the solid angle of a triangle). */
static float times_round(const Studio *s, int32_t nth, Vec3 at) {
    const Part *part = &s->part[nth];
    float sum = 0;
    for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
        const Vec3 a = vec3_sub(corner(&s->mesh, i), at), b = vec3_sub(corner(&s->mesh, i + 1), at);
        const Vec3 c = vec3_sub(corner(&s->mesh, i + 2), at);
        const float la = vec3_len(a), lb = vec3_len(b), lc = vec3_len(c);
        const float whole = vec3_dot(a, vec3_cross(b, c));
        const float base =
            la * lb * lc + vec3_dot(a, b) * lc + vec3_dot(b, c) * la + vec3_dot(c, a) * lb;
        sum += 2 * atan2f(whole, base);
    }
    return sum / (2 * TAU_F);
}

static float volume_m3(const Studio *s, int32_t nth) {
    const Part *part = &s->part[nth];
    Vec3 middle = { 0, 0, 0 };
    for (int32_t i = 0; i < part->vertices; i++) {
        middle = vec3_add(middle, vec3_scale(s->mesh.vertices[part->first_vertex + i].pos,
                                             1 / (float)part->vertices));
    }
    float sum = 0;
    for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
        sum += vec3_dot(vec3_sub(corner(&s->mesh, i), middle),
                        vec3_cross(vec3_sub(corner(&s->mesh, i + 1), middle),
                                   vec3_sub(corner(&s->mesh, i + 2), middle))) /
               6;
    }
    return sum;
}

TEST_F(Studio, all_her_parts_are_there_and_there_is_room_for_them) {
    CHECK_INT(form_count(), PART_COUNT);
    CHECK_INT(fixture->part_count, PART_COUNT);
    while (next_move(fixture, 37)) {
        CHECK_INT(fixture->mesh.left_out, 0);
    }
}

TEST_F(Studio, no_part_is_ever_inside_out) {
    while (next_move(fixture, 23)) {
        for (int32_t i = 0; i < fixture->part_count; i++) {
            const bool is_hidden = i == PART_BLADE && fabsf(volume_m3(fixture, i)) < SMALLEST_M3;
            CHECK(is_hidden || volume_m3(fixture, i) > SMALLEST_M3);
        }
    }
}

/* Light falls by the normals: they have to be units and look out of the triangles they are on. */
TEST_F(Studio, normals_look_outwards) {
    while (next_move(fixture, 23)) {
        const SolidMesh *m = &fixture->mesh;
        float right_m2 = 0, wrong_m2 = 0;
        for (int32_t i = 0; i < m->index_count; i += 3) {
            const MeshVertex *v = &m->vertices[m->indices[i]];
            const Vec3 a = corner(m, i), out = vec3_cross(vec3_sub(corner(m, i + 1), a),
                                                          vec3_sub(corner(m, i + 2), a));
            *(vec3_dot(out, v->normal) >= 0 ? &right_m2 : &wrong_m2) += vec3_len(out) / 2;
        }
        CHECK(right_m2 > 2.0f);             /* m2: more than her skin */
        CHECK(wrong_m2 < 0.02f * right_m2); /* at a hem that is turned in they look between */
        for (int32_t i = 0; i < m->vertex_count; i += 7) {
            CHECK_NEAR(vec3_len(m->vertices[i].normal), 1, 0.3);
        }
    }
}

TEST_F(Studio, nothing_is_torn_and_every_net_is_closed) {
    while (next_move(fixture, 11)) {
        const SolidMesh *m = &fixture->mesh;
        for (int32_t p = 0; p < fixture->part_count; p++) { /* the seam: first and last column */
            const Part *part = &fixture->part[p];
            const uint32_t *index = m->indices + part->first_index;
            const int32_t cols = (int32_t)(index[1] - index[0]);
            const MeshVertex *v = m->vertices + part->first_vertex;
            float longest_m = 0;
            for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
                const Vec3 a = corner(m, i), b = corner(m, i + 1), c = corner(m, i + 2);
                longest_m =
                    fmaxf(longest_m, fmaxf(vec3_len(vec3_sub(a, b)), vec3_len(vec3_sub(a, c))));
            }
            const bool is_sleeve = p == PART_SLEEVE || p == PART_SLEEVE + 1;
            CHECK(longest_m < (is_sleeve ? LONGEST_IN_SLEEVE_M : LONGEST_EDGE_M));
            const bool is_open = p >= PART_ROBE && p <= PART_ROBE + 2; /* and the two collars */
            for (int32_t i = 0; i < part->vertices && !is_open; i += cols) {
                CHECK(vec3_len(vec3_sub(v[i].pos, v[i + cols - 1].pos)) < 1e-6f);
            }
        }
    }
}

/* Where one part ends, its open end is inside the next one: how many of its points are not. */
static int32_t end_outside(const Studio *s, int32_t part, bool last_row, int32_t in_part) {
    const Part *p = &s->part[part];
    const uint32_t *index = s->mesh.indices + p->first_index;
    const int32_t cols = (int32_t)(index[1] - index[0]);
    const int32_t from = p->first_vertex + (last_row ? p->vertices - cols : 0);
    int32_t outside = 0;
    for (int32_t i = 0; i < cols; i += 3) {
        outside += !(times_round(s, in_part, s->mesh.vertices[from + i].pos) > 0.5f);
    }
    return outside;
}

TEST_F(Studio, there_is_no_hole_where_two_parts_meet) {
    while (next_move(fixture, 29)) {
        CHECK_INT(end_outside(fixture, PART_NECK, false, PART_FACE), 0);
        CHECK_INT(end_outside(fixture, PART_NECK, true, PART_ROBE), 0);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const int32_t hand = PART_HAND + side * PARTS_OF_A_HAND;
            const int32_t leg = side * PARTS_OF_A_LEG;
            CHECK_INT(end_outside(fixture, hand, false, PART_SLEEVE + side), 0);
            for (int32_t finger = 1; finger < PARTS_OF_A_HAND; finger++) {
                const Part *root = &fixture->part[hand + finger];
                Vec3 middle = { 0, 0, 0 };
                for (int32_t i = 0; i < 8; i++) {
                    const Vec3 at = fixture->mesh.vertices[root->first_vertex + i].pos;
                    middle = vec3_add(middle, vec3_scale(at, 1 / 8.0f));
                }
                CHECK(times_round(fixture, hand, middle) > 0.5f);
            }
            CHECK_INT(end_outside(fixture, PART_LEG + leg, true, PART_SOCK + leg), 0);
            CHECK_INT(end_outside(fixture, PART_SOCK + leg, true, PART_FOOT + leg), 0);
        }
    }
}

/* What is painted by a place on a part would be smeared over a triangle that jumps in it. */
TEST_F(Studio, surface_coordinates_run_on_without_a_jump) {
    const SolidMesh *m = &fixture->mesh;
    float largest = 0;
    for (int32_t i = 0; i < m->index_count; i += 3) {
        const Vec2 a = m->vertices[m->indices[i]].place;
        for (int32_t k = 1; k < 3; k++) {
            const Vec2 step = vec2_sub(m->vertices[m->indices[i + k]].place, a);
            largest = fmaxf(largest, fmaxf(fabsf(step.x), fabsf(step.y)));
        }
    }
    CHECK(largest > 0);
    CHECK(largest < 0.34f); /* a ring of three rows has thirds */
}

TEST_F(Studio, letters_keep_their_number_and_their_seeds) {
    const SolidMesh *m = &fixture->mesh;
    const int32_t count = m->letter_count; /* with the blade in its sheath */
    uint32_t *seeds = malloc((size_t)count * sizeof *seeds);
    REQUIRE(seeds != NULL && count > 3000);
    for (int32_t i = 0; i < count; i++) {
        seeds[i] = m->letters[i].seed;
    }
    while (next_move(fixture, 41)) {
        int32_t at = 0, wrong = 0;
        for (int32_t i = 0; i < m->letter_count; i++) {
            if (m->letters[i].stuff == STUFF_BLADE) {
                continue; /* the one part that comes and goes */
            }
            wrong += at >= count || m->letters[i].seed != seeds[at];
            at++;
        }
        CHECK_INT(at, count);
        CHECK_INT(wrong, 0);
    }
    free(seeds);
}

TEST_F(Studio, letters_come_smaller_and_more_when_asked_for) {
    const int32_t before = fixture->mesh.letter_count;
    mesh_scale_letters(&fixture->mesh, 0.5f);
    put_her_on(fixture);
    CHECK(fixture->mesh.letter_count > 3 * before);
    CHECK_INT(fixture->mesh.left_out, 0);
}

TEST_F(Studio, the_same_arguments_give_the_same_mesh) {
    SolidMesh other;
    next_move(fixture, 60);
    REQUIRE(mesh_init(&other, 24000, 130000, 60000));
    add_her(&other, &fixture->scene);
    const SolidMesh *m = &fixture->mesh;
    CHECK_INT(other.vertex_count, m->vertex_count);
    CHECK_INT(other.letter_count, m->letter_count);
    CHECK(memcmp(other.vertices, m->vertices, (size_t)m->vertex_count * sizeof *m->vertices) == 0);
    CHECK(memcmp(other.letters, m->letters, (size_t)m->letter_count * sizeof *m->letters) == 0);
    mesh_shutdown(&other);
}

/* 40 mm: half a hilt of 35 mm, a finger of 17 and some room */
TEST_F(Studio, her_fingers_close_round_the_hilt) {
    int32_t held = 0;
    while (next_move(fixture, 5)) {
        const HeroSword *sword = &fixture->scene.sim.sword;
        if (sword->channel[SWORD_RIGHT] < 0.999f) {
            continue;
        }
        held++;
        const Vec3 origin = fixture->scene.sim.gait.body.joint[JOINT_PELVIS];
        const SwordHold hold = hero_sword_at(sword, 1);
        const int32_t hand = PART_HAND + SIDE_RIGHT * PARTS_OF_A_HAND;
        for (int32_t finger = 1; finger < PARTS_OF_A_HAND; finger++) {
            const Part *part = &fixture->part[hand + finger];
            const Vec3 tip = fixture->mesh.vertices[part->first_vertex + part->vertices - 1].pos;
            const Vec3 way = vec3_sub(vec3_add(tip, origin), hold.base);
            const float along_m = vec3_dot(way, hold.axes.fwd);
            CHECK(along_m < 0 && along_m > -HILT_M);
            CHECK(vec3_len(vec3_sub(way, vec3_scale(hold.axes.fwd, along_m))) < 0.040f);
        }
    }
    CHECK(held > 10);
}

/* Hidarimae: the left half of a robe lies over the right one; the other way round is for the dead.
 */
TEST_F(Studio, the_left_half_of_her_robe_lies_over_the_right_one) {
    const BodyAxes *chest = &fixture->scene.sim.gait.body.chest;
    const Part *robe = &fixture->part[PART_ROBE];
    const MeshVertex *v = fixture->mesh.vertices + robe->first_vertex;
    const uint32_t *index = fixture->mesh.indices + robe->first_index;
    const int32_t cols = (int32_t)(index[1] - index[0]), row = robe->vertices / cols * 9 / 20;
    const Vec3 left_edge = v[row * cols].pos;
    const Vec3 right_edge = v[row * cols + cols - 1].pos;
    CHECK(vec3_dot(vec3_sub(right_edge, left_edge), chest->left) > 0.03f); /* past each other */
    const MeshVertex *nearest = NULL;
    float near_m = 1;
    for (int32_t col = cols / 2; col < cols; col++) {
        const Vec3 off = vec3_sub(v[col + row * cols].pos, left_edge);
        const float aside_m = fabsf(vec3_dot(off, chest->left));
        if (aside_m < near_m && vec3_dot(off, chest->fwd) > -0.1f) {
            near_m = aside_m;
            nearest = &v[col + row * cols];
        }
    }
    REQUIRE(nearest != NULL);
    CHECK(vec3_dot(vec3_sub(left_edge, nearest->pos), chest->fwd) > 0.001f);
}

TEST(a_curve_through_measures_hits_them_and_never_swings_past) {
    static const float TABLE[][2] = { { 3, 1 }, { 2, 1 }, { 1.5f, 4 }, { 0, 4.5f } };
    for (int32_t i = 0; i < SHAPE_COUNT(TABLE); i++) {
        float at;
        shape_measure(TABLE[0], SHAPE_COUNT(TABLE), 2, TABLE[i][0], &at);
        CHECK_NEAR(at, TABLE[i][1], 1e-5);
    }
    float before = 0;
    for (int32_t i = 0; i <= 100; i++) {
        float at;
        shape_measure(TABLE[0], SHAPE_COUNT(TABLE), 2, 3.5f - 0.04f * (float)i, &at);
        CHECK(at >= before - 1e-5f && at >= 1 && at <= 4.50001f);
        before = at;
    }
}
