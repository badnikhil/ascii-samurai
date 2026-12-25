/* Her mesh in every move she knows, and in a gale: nothing turned inside out, no hole where two
 * parts meet, nothing torn, letters that stay where they are, and her face hidden below her eyes.
 */
#include "check.h"

#include <stdlib.h>
#include <string.h>

#include "hero_dress.h"
#include "hero_form.h"
#include "hero_head.h"
#include "hero_katana.h"
#include "hero_mesh.h"
#include "hero_shape.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define PARTS_MAX 112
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
    PART_EYE = 19,
    PART_SCARF = 21, /* then its loops, its knot */
    PART_HAND = 26,
    PART_HAKAMA = 38,
    PART_SLEEVE = 39,
    PART_ENDS = 68, /* of the scarf */
    PART_LEG = 70,
    PART_SOCK,
    PART_FOOT,
    PART_BLADE = 82,
    PART_HILT = 84,
    PART_HAT = 91,    /* its frayed rim and two cords; out of sight, as is */
    PART_THROWN = 95, /* a katana that is thrown at her */
    PART_COUNT = 100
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
    if (!scene_init(&s->scene, &config) || !mesh_init(&s->mesh, 46000, 260000, 1)) {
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
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword, NULL, NULL, false };
    mesh_clear(mesh);
    hero_mesh_add(mesh, &her, sim->gait.body.joint[JOINT_PELVIS], 1, NULL, NULL);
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
#define SLEEVE_ROWS \
    48 /* of hero_sleeve.c: rings over the shoulder, the seam, the rest, the lining */
#define SLEEVE_SEAM_ROW 10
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
            if (i == PART_EYE || i == PART_EYE + 1) {
                continue; /* a patch has no inside */
            }
            const bool is_hidden =
                (i == PART_BLADE || i >= PART_HAT) && fabsf(volume_m3(fixture, i)) < SMALLEST_M3;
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
            const bool is_open = (p >= PART_ROBE && p <= PART_ROBE + 2) || /* the two collars */
                                 p == PART_EYE || p == PART_EYE + 1;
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

/* A hole that is open for one picture is a flash: so nearly every step is looked at. */
TEST_F(Studio, her_forearms_end_in_her_sleeves_at_any_moment) {
    int32_t outside = 0;
    while (next_move(fixture, test_part(5) < 5 ? 9 : 3)) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const int32_t is_out =
                end_outside(fixture, PART_HAND + side * PARTS_OF_A_HAND, false, PART_SLEEVE + side);
            outside += is_out > 0;
        }
    }
    CHECK_INT(outside, 0);
}

/* A thread that runs down her sleeve goes on from ring to ring by the seam. When the cloth that
 * hangs from her arm blew to the front, half of the sleeve was turned round against the other. */
TEST_F(Studio, her_sleeves_are_never_wrung) {
    int32_t wrung = 0;
    float longest_m = 0;
    while (next_move(fixture, test_part(5) < 5 ? 9 : 3)) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Part *part = &fixture->part[PART_SLEEVE + side];
            const MeshVertex *v = &fixture->mesh.vertices[part->first_vertex];
            const int32_t round = part->vertices / SLEEVE_ROWS;
            float step_m = 0;
            for (int32_t i = SLEEVE_SEAM_ROW * round; i < (SLEEVE_SEAM_ROW + 5) * round; i++) {
                step_m = fmaxf(step_m, vec3_len(vec3_sub(v[i + round].pos, v[i].pos)));
            }
            longest_m = fmaxf(longest_m, step_m);
            wrung += step_m > 0.07f; /* wrung ones: 0.10 to 0.16 */
        }
    }
    printf("    a thread by the seam is %.0f mm from ring to ring at most, %d times over 70\n",
           (double)longest_m * 1e3, wrung);
    CHECK_INT(wrung, 0);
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

/* the letters are laid by it on the card: what does not change here cannot jump there */
TEST_F(Studio, the_weave_of_her_clothes_never_changes) {
    const SolidMesh *m = &fixture->mesh;
    const int32_t count = m->vertex_count;
    MeshVertex *first = malloc((size_t)count * sizeof *first);
    REQUIRE(first != NULL);
    memcpy(first, m->vertices, (size_t)count * sizeof *first);
    while (next_move(fixture, 41)) {
        int32_t wrong = 0;
        CHECK_INT(m->vertex_count, count);
        for (int32_t i = 0; i < count; i++) {
            const MeshVertex *v = &m->vertices[i];
            wrong += v->part != first[i].part || v->weave.x < 0 || v->weave.x > 1 ||
                     vec3_len(vec3_sub(v->weave, first[i].weave)) > 0;
        }
        CHECK_INT(wrong, 0);
    }
    free(first);
}

/* Her hands are bare, her face has a stuff of its own; and each part has its own number, which her
 * outlines are drawn by. */
TEST_F(Studio, only_her_hands_are_skin_and_each_part_has_its_number) {
    CHECK_INT(fixture->part_count, PART_COUNT);
    for (int32_t nth = 0; nth < fixture->part_count; nth++) {
        const Part *part = &fixture->part[nth];
        const bool is_hand = nth >= PART_HAND && nth < PART_HAND + 2 * PARTS_OF_A_HAND;
        int32_t skin = 0, other_number = 0;
        for (int32_t i = part->first_vertex; i < part->first_vertex + part->vertices; i++) {
            skin += fixture->mesh.vertices[i].stuff == STUFF_SKIN;
            other_number += fixture->mesh.vertices[i].part != nth + 1;
        }
        CHECK_INT(skin, is_hand ? part->vertices : 0);
        CHECK_INT(other_number, 0);
    }
}

static bool is_robe(int32_t part) {
    return part == PART_ROBE || part == PART_SLEEVE || part == PART_SLEEVE + 1;
}

/* across from 0 to 1, and down in metres: without it she has no letters */
TEST_F(Studio, the_weave_spans_every_part) {
    for (int32_t nth = 0; nth < fixture->part_count; nth++) {
        const Part *part = &fixture->part[nth];
        const uint32_t *index = fixture->mesh.indices + part->first_index;
        const int32_t cols = (int32_t)(index[1] - index[0]);
        const MeshVertex *v = fixture->mesh.vertices + part->first_vertex;
        float left = 1, right = 0;
        int32_t upwards = 0;
        for (int32_t i = 0; i < part->vertices; i++) {
            left = fminf(left, v[i].weave.x);
            right = fmaxf(right, v[i].weave.x);
            upwards += i >= cols && v[i].weave.y < v[i - cols].weave.y;
        }
        CHECK(v[part->vertices - 1].weave.y > 0);
        if (is_robe(nth)) { /* these lie side by side in one cloth */
            CHECK(right - left > 0.15f);
            continue;
        }
        CHECK(left < 0.01f && right > 0.99f);
        CHECK_INT(upwards, 0);
    }
}

typedef struct {
    float away_m; /* of the place from the part */
    Vec3 weave;   /* there */
} OnPart;

/* the place on a part that is nearest to a point, looked for on a grid over every triangle near */
static OnPart nearest_on(const Studio *s, int32_t nth, Vec3 at) {
    enum { STEPS = 6 };
    const Part *part = &s->part[nth];
    OnPart best = { 1e9f, { 0, 0, 0 } };
    for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
        const MeshVertex *v[3];
        for (int32_t k = 0; k < 3; k++) {
            v[k] = &s->mesh.vertices[s->mesh.indices[i + k]];
        }
        if (vec3_len(vec3_sub(v[0]->pos, at)) > 0.05f) {
            continue;
        }
        for (int32_t k = 0; k < (STEPS + 1) * (STEPS + 1); k++) {
            const float a = (float)(k % (STEPS + 1)) / STEPS, b = (float)(k / (STEPS + 1)) / STEPS;
            if (a + b > 1) {
                continue;
            }
            const Vec3 on = vec3_lerp(v[0]->pos, v[1]->pos, a);
            const Vec3 place = vec3_add(on, vec3_scale(vec3_sub(v[2]->pos, v[0]->pos), b));
            const float away_m = vec3_len(vec3_sub(place, at));
            if (away_m < best.away_m) {
                const Vec3 weave = vec3_lerp(v[0]->weave, v[1]->weave, a);
                best =
                    (OnPart){ away_m,
                              vec3_add(weave, vec3_scale(vec3_sub(v[2]->weave, v[0]->weave), b)) };
            }
        }
    }
    return best;
}

/* However she moves, the cloth of a sleeve begins on her robe, all round the shoulder; and above
 * her arm its threads go on where those of the robe end. */
TEST_F(Studio, her_sleeves_go_on_out_of_her_robe) {
    while (next_move(fixture, 53)) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Part *sleeve = &fixture->part[PART_SLEEVE + side];
            const uint32_t *index = fixture->mesh.indices + sleeve->first_index;
            const int32_t cols = (int32_t)(index[1] - index[0]);
            for (int32_t col = 0; col < cols; col++) {
                const MeshVertex *v = &fixture->mesh.vertices[sleeve->first_vertex + col];
                const OnPart robe = nearest_on(fixture, PART_ROBE, v->pos);
                CHECK(robe.away_m < 0.005f);
                const bool is_above = col < cols / 5 || col > cols - cols / 5;
                /* at the ridge of the shoulder front and back meet */
                if (is_above && col > 1 && col < cols - 2) {
                    CHECK_NEAR(robe.weave.x * robe.weave.z, v->weave.x * v->weave.z, 0.012);
                    CHECK_NEAR(robe.weave.y, v->weave.y, 0.012);
                }
            }
        }
    }
}

/* m2 on her for each m2 of the cloth, taken over all of a part from one row of its place on */
static float cloth_stretched(const Studio *s, int32_t nth, float from, float to) {
    const Part *part = &s->part[nth];
    float on_her_m2 = 0, in_cloth_m2 = 0;
    for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
        const MeshVertex *v[3];
        for (int32_t k = 0; k < 3; k++) {
            v[k] = &s->mesh.vertices[s->mesh.indices[i + k]];
        }
        if (v[0]->place.y < from || v[0]->place.y > to) {
            continue;
        }
        const Vec3 a = vec3_sub(v[1]->pos, v[0]->pos), b = vec3_sub(v[2]->pos, v[0]->pos);
        const Vec3 p = vec3_sub(v[1]->weave, v[0]->weave), q = vec3_sub(v[2]->weave, v[0]->weave);
        on_her_m2 += vec3_len(vec3_cross(a, b)) / 2;
        in_cloth_m2 += fabsf(p.x * q.y - p.y * q.x) * v[0]->weave.z / 2;
    }
    return on_her_m2 / in_cloth_m2;
}

/* One bolt of cloth: the signs are laid by it, so nowhere may it be another size. */
TEST_F(Studio, signs_are_as_large_on_her_sleeves_as_on_her_breast) {
    const float breast = cloth_stretched(fixture, PART_ROBE, 0.15f, 0.55f);
    CHECK_NEAR(breast, 1.1, 0.2);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK_NEAR(cloth_stretched(fixture, PART_SLEEVE + side, 0, 0.22f) / breast, 1.2, 0.35);
        CHECK_NEAR(cloth_stretched(fixture, PART_SLEEVE + side, 0.25f, 0.95f) / breast, 0.9, 0.25);
    }
    for (int32_t i = 0; i < fixture->mesh.vertex_count; i++) {
        const MeshVertex *v = &fixture->mesh.vertices[i];
        CHECK(!is_robe(v->part - 1) || v->weave.z == DRESS_CLOTH_WIDE_M);
    }
}

/* how far from `from` along `way` the part is met; a large number where it is not */
static float met_at_m(const Studio *s, int32_t nth, Vec3 from, Vec3 way) {
    const SolidMesh *m = &s->mesh;
    const Part *part = &s->part[nth];
    float nearest_m = 1e9f;
    for (int32_t i = part->first_index; i < part->first_index + part->indices; i += 3) {
        const Vec3 a = m->vertices[m->indices[i]].pos;
        const Vec3 ab = vec3_sub(m->vertices[m->indices[i + 1]].pos, a);
        const Vec3 ac = vec3_sub(m->vertices[m->indices[i + 2]].pos, a);
        const Vec3 square = vec3_cross(way, ac), to_a = vec3_sub(from, a);
        const float area = vec3_dot(ab, square);
        if (fabsf(area) < 1e-14f) {
            continue;
        }
        const Vec3 other = vec3_cross(to_a, ab);
        const float u = vec3_dot(to_a, square) / area, v = vec3_dot(way, other) / area;
        const float far_m = vec3_dot(ac, other) / area;
        if (u >= 0 && v >= 0 && u + v <= 1 && far_m > 0) {
            nearest_m = fminf(nearest_m, far_m);
        }
    }
    return nearest_m;
}

/* The owner's word: her face stays hidden. From the middle of the nose to her chin and round to her
 * ears the scarf lies over it; over that her eyes and brows are free. */
TEST_F(Studio, the_scarf_covers_her_face_up_to_her_nose) {
    const Part *face = &fixture->part[PART_FACE];
    const BodyPose pose = body_pose_at(&fixture->scene.sim.gait.body, 1);
    const BodyAxes *head = &pose.axes[TURNS_WITH_HEAD];
    const Vec3 skull = vec3_sub(pose.joint[JOINT_HEAD], pose.joint[JOINT_PELVIS]);
    int32_t looked_at = 0, bare = 0, free = 0, covered = 0;
    for (int32_t i = face->first_vertex; i < face->first_vertex + face->vertices; i++) {
        const MeshVertex *v = &fixture->mesh.vertices[i];
        const Vec3 at = vec3_sub(v->pos, skull);
        const float up_m = vec3_dot(at, head->up), ahead_m = vec3_dot(at, head->fwd);
        const Vec3 out = vec3_norm(vec3_sub(at, vec3_scale(head->up, up_m)));
        if (ahead_m < 0.030f || up_m < -0.105f || up_m > 0.030f) {
            continue;
        }
        const bool is_over =
            met_at_m(fixture, PART_SCARF, vec3_sub(v->pos, vec3_scale(out, 0.001f)), out) < 0.05f;
        if (up_m < -0.030f) {
            looked_at++;
            bare += !is_over;
        } else if (up_m > -0.008f) {
            free++;
            covered += is_over;
        }
    }
    CHECK(looked_at > 60 && free > 60);
    CHECK_INT(bare, 0);
    CHECK_INT(covered, 0);
}

/* The card carries what is rigid by its bones, as shaders do it: in every move it has to come to
 * the place that is worked out here point by point. */
TEST_F(Studio, bones_carry_her_to_the_same_places) {
    SolidMesh carried;
    REQUIRE(mesh_init(&carried, 46000, 1, 1));
    FormBones bones = { .moving_first = 0 };
    float furthest_m = 0, most_turned = 0;
    while (next_move(fixture, 29)) {
        const Sim *sim = &fixture->scene.sim;
        const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword, NULL, NULL, false };
        hero_mesh_add(&carried, &her, sim->gait.body.joint[JOINT_PELVIS], 1, &bones, NULL);
        REQUIRE(carried.vertex_count == fixture->mesh.vertex_count);
        for (int32_t i = 0; i < carried.vertex_count; i++) {
            const MeshVertex *v = &carried.vertices[i], *built = &fixture->mesh.vertices[i];
            const Vec3 pos = form_carried(&bones, v, v->pos, 1);
            const Vec3 out = form_carried(&bones, v, v->normal, 0);
            furthest_m = fmaxf(furthest_m, vec3_len(vec3_sub(pos, built->pos)));
            if (v->stuff != STUFF_BLADE) { /* a sheathed one is a single point, without normals */
                most_turned = fmaxf(most_turned, vec3_len(vec3_sub(out, built->normal)));
            }
        }
    }
    mesh_shutdown(&carried);
    CHECK(furthest_m < 0.0005f); /* a share is one of 256 */
    CHECK(most_turned < 0.01f);
}

/* the triangles of the far picture: far fewer, of the same points, and all of the parts have some
 */
TEST_F(Studio, from_afar_she_has_fewer_triangles) {
    int32_t near_count, far_count;
    forms_indices(false, &near_count);
    const uint32_t *far = forms_indices(true, &far_count);
    CHECK(far_count < near_count / 2);
    bool has_some[PART_COUNT + 1] = { false };
    for (int32_t i = 0; i < far_count; i++) {
        REQUIRE((int32_t)far[i] < fixture->mesh.vertex_count);
        has_some[fixture->mesh.vertices[far[i]].part] = true;
    }
    for (int32_t part = 1; part <= PART_COUNT; part++) {
        CHECK(has_some[part]);
    }
}

/* What the ends of the scarf pass moves both their edges together. One by one it stretched them to
 * a sail behind her back while she put the sword away. */
TEST_F(Studio, the_ends_of_the_scarf_stay_ribbons) {
    const int32_t cols = 21, half_round = 10, rows = 26; /* as cut_scarf_end cuts them */
    float widest_m = 0;
    while (next_move(fixture, 3)) {
        for (int32_t end = 0; end < 2; end++) {
            const MeshVertex *v =
                fixture->mesh.vertices + fixture->part[PART_ENDS + end].first_vertex;
            CHECK_INT(v->stuff, STUFF_SCARF);
            for (int32_t row = 0; row < rows; row++) {
                const Vec3 wide = vec3_sub(v[row * cols + half_round].pos, v[row * cols].pos);
                widest_m = fmaxf(widest_m, vec3_len(wide));
            }
        }
    }
    CHECK(widest_m > 0.08f);
    CHECK(widest_m < 0.16f);
}

/* The camera stands 42 to 48 degrees above her. When she looks towards it nothing is before her
 * eyes: no lock of hair, no edge of the scarf. */
TEST_F(Studio, nothing_hangs_over_her_eyes) {
    while (next_move(fixture, 37)) {
        const BodyPose pose = body_pose_at(&fixture->scene.sim.gait.body, 1);
        const BodyAxes *head = &pose.axes[TURNS_WITH_HEAD];
        const Vec3 skull = vec3_sub(pose.joint[JOINT_HEAD], pose.joint[JOINT_PELVIS]);
        const Vec3 way = body_axes_vector(head, (Vec3){ cosf(0.8f), 0, sinf(0.8f) });
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 at = { HEAD_EYE_M.x + 0.012f, HEAD_EYE_M.y * side_sign(side), HEAD_EYE_M.z };
            const Vec3 eye = vec3_add(skull, body_axes_vector(head, at));
            for (int32_t nth = PART_FACE; nth < PART_HAND; nth++) {
                CHECK(nth == PART_EYE + side || met_at_m(fixture, nth, eye, way) > 1);
            }
        }
    }
}

/* What the owner saw: the guard in her sleeve. While she wears the sword its middle line meets
 * neither the left sleeve nor her hakama nor a hand, and no blade is drawn beside it. */
TEST_F(Studio, the_sword_she_wears_goes_through_nothing) {
    int32_t worn = 0;
    while (next_move(fixture, 7)) {
        const HeroSword *sword = &fixture->scene.sim.sword;
        const BodyPose pose = body_pose_at(&fixture->scene.sim.gait.body, 1);
        const KatanaPlace katana = hero_katana_at(sword, &pose, 1);
        if (!katana.is_in || sword->channel[SWORD_RIGHT] > 0 || sword->channel[SWORD_LEFT] > 0 ||
            sword->channel[SWORD_LEFT_MOUTH] > 0) {
            continue;
        }
        worn++;
        const Vec3 way = katana.worn.axes.fwd;
        const Vec3 pommel =
            vec3_sub(vec3_sub(katana.worn.at, pose.joint[JOINT_PELVIS]), vec3_scale(way, HILT_M));
        const float long_m = HILT_M + 0.70f; /* to just before the end of the sheath */
        CHECK(met_at_m(fixture, PART_HAKAMA, pommel, way) > long_m);
        CHECK(met_at_m(fixture, PART_SLEEVE + SIDE_LEFT, pommel, way) > long_m);
        CHECK(met_at_m(fixture, PART_HAND, pommel, way) > long_m);
        CHECK(fabsf(volume_m3(fixture, PART_BLADE)) < SMALLEST_M3);
    }
    CHECK(worn > 60);
}

/* She stands with the drawn sword held low: her arm lies across the sheath, the sleeve over it. */
TEST_F(Studio, the_empty_sheath_stays_out_of_her_sleeve) {
    enum { DRAWS = 20, STANDS = 140, ENDS = 200 };
    int32_t inside = 0;
    for (int32_t i = 0; i < ENDS; i++) {
        Input in = input_neutral();
        in.pressed[ACT_ATTACK] = i == DRAWS || i == DRAWS + 35;
        scene_step(&fixture->scene, &in);
        if (i < STANDS || i % 10 > 0) {
            continue;
        }
        put_her_on(fixture);
        const Sim *sim = &fixture->scene.sim;
        const BodyPose pose = body_pose_at(&sim->gait.body, 1);
        const KatanaPlace katana = hero_katana_at(&sim->sword, &pose, 1);
        CHECK(!katana.is_in);
        const Vec3 mouth = vec3_sub(katana.worn.at, sim->gait.body.joint[JOINT_PELVIS]);
        for (int32_t k = 0; k < 20; k++) {
            const Vec3 at = vec3_add(mouth, vec3_scale(katana.worn.axes.fwd, 0.01f * (float)k));
            inside += times_round(fixture, PART_SLEEVE, at) > 0.5f;
        }
    }
    CHECK_INT(inside, 0);
}

TEST_F(Studio, the_same_arguments_give_the_same_mesh) {
    SolidMesh other;
    next_move(fixture, 60);
    REQUIRE(mesh_init(&other, 46000, 260000, 1));
    add_her(&other, &fixture->scene);
    const SolidMesh *m = &fixture->mesh;
    CHECK_INT(other.vertex_count, m->vertex_count);
    CHECK(memcmp(other.vertices, m->vertices, (size_t)m->vertex_count * sizeof *m->vertices) == 0);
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
