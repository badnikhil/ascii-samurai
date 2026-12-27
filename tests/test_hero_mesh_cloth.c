#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "hero_dress.h"
#include "hero_mesh.h"
#include "hero_mesh_fixture.h"

/* Stands, walks, runs, jumps, draws, cuts five times, puts the sword away; in the second half the
 * same in a gale. False at the end. */
#define SLEEVE_ROWS \
    48 /* of hero_sleeve.c: rings over the shoulder, the seam, the rest, the lining */
#define SLEEVE_SEAM_ROW 10

typedef struct {
    float away_m; /* of the place from the part */
    Vec3 weave;   /* there */
} OnPart;

FIXTURE(Studio, studio_open, studio_close)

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
