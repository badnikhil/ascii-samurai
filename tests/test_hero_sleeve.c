/* Her sleeves from one step to the next, in all she does: cloth is flung about, but it does not
 * change over to the other side of her arm at once. */
#include "check.h"

#include <stdlib.h>
#include <string.h>

#include "hero_mesh.h"
#include "hero_shape.h"
#include "mesh_inside.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define GALE_MPS 18.0f
#define PART_SLEEVE 40 /* MeshVertex.part of the left one; the right one is the next */
#define PART_HAND 27   /* the left one; its first rows are of the forearm */
#define PARTS_OF_A_HAND 6
#define PART_SASH 67 /* the left one of its two ends */
#define ROWS 48      /* of hero_sleeve.c */
#define SEAM_ROW 10
#define POINTS_MAX 3000
#define JUMP_M 0.12f /* against her arm, in a step */
/* the acts, one after the other; each is played in calm air and in a gale */
enum { ACT_SHOW, ACT_TURNS, ACT_POSTS, ACT_POSTS_BACK, ACT_SEATED, ACTS };
#define ACT_STEPS 560
#define SASH_ROWS 14
#define NEARER_THE_HAND 0.35f
/* a ring over the forearm */
#define EDGE_RING 22
#define EDGE_ON_FOREARM 0.40f
#define UP_M 0.06f /* round her arm alone it is 0.044 to 0.058 thick */
#define DOWN_M 0.08f
#define UP_STEPS 5

typedef struct {
    Scene scene;
    SolidMesh mesh;
    SleeveMemory memory;
    BodyPose pose, pose_was;
    Vec3 at[SIDE_COUNT][POINTS_MAX], was[SIDE_COUNT][POINTS_MAX];
    int32_t count;
} Studio;

static bool studio_open(Studio *s) {
    return mesh_init(&s->mesh, 46000, 260000, 1);
}

static void studio_close(Studio *s) {
    mesh_shutdown(&s->mesh);
}

FIXTURE(Studio, studio_open, studio_close)

/* walks, runs in a bow, jumps, draws, cuts five times, puts the sword away */
static Input show(int32_t step) {
    Input in = input_neutral();
    if (step > 30 && step < 260) {
        in.move = (Vec2){ cosf(0.02f * (float)step), sinf(0.02f * (float)step) };
        in.held[ACT_RUN] = step > 110;
    }
    in.pressed[ACT_JUMP] = in.held[ACT_JUMP] = step == 200;
    in.pressed[ACT_ATTACK] = step >= 280 && step < 460 && step % 36 == 28;
    in.pressed[ACT_SHEATHE] = step == 480;
    return in;
}

/* runs straight on, turns back or aside on the spot, stops, and again */
static Input turns(int32_t step) {
    static const Vec2 WAYS[] = { { 1, 0 },  { -1, 0 }, { 0, 1 }, { 0, 0 },
                                 { 0, -1 }, { 1, 0 },  { 0, 0 } };
    Input in = input_neutral();
    in.move = WAYS[step / 45 % (int32_t)(sizeof WAYS / sizeof *WAYS)];
    in.held[ACT_RUN] = step / 45 % 4 != 2;
    return in;
}

/* runs into posts and stands before them, turns round into the next ones, ends in a turn; `way` 1
 * or -1: so that each sleeve is once the outer one */
static Input posts(int32_t step, float way) {
    Input in = input_neutral();
    const int32_t at = step % 280;
    if (at > 20) {
        in.move = at < 150   ? (Vec2){ way, 0 }
                  : at < 190 ? (Vec2){ 0, 0 }
                  : at < 230 ? (Vec2){ -way, 0 }
                  : at < 250 ? (Vec2){ 0, way }
                             : (Vec2){ 0, 0 };
        in.held[ACT_RUN] = true;
    }
    return in;
}

static void put_her_on(Studio *s) {
    const Sim *sim = &s->scene.sim;
    const HeroFigure her = {
        &sim->gait, &sim->outfit, &sim->sword, &sim->sit, &sim->thrown, false
    };
    memcpy(s->was, s->at, sizeof s->was);
    s->pose_was = s->pose;
    s->pose = hero_mesh_pose(&her, 1);
    s->memory.now_s = sim_time_s(sim);
    mesh_clear(&s->mesh);
    hero_mesh_add(&s->mesh, &her, (Vec3){ 0, 0, 0 }, 1, NULL, &s->memory);
    int32_t count[SIDE_COUNT] = { 0 };
    for (int32_t i = 0; i < s->mesh.vertex_count; i++) {
        const int32_t side = s->mesh.vertices[i].part - PART_SLEEVE;
        if (side >= 0 && side < SIDE_COUNT && count[side] < POINTS_MAX) {
            s->at[side][count[side]++] = s->mesh.vertices[i].pos;
        }
    }
    s->count = count[0];
}

static bool act_begins(Studio *s, int32_t act, bool in_a_gale) {
    Settings settings;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find(act == ACT_SEATED                           ? "duel"
                                            : act == ACT_POSTS || act == ACT_POSTS_BACK ? "slash"
                                                                                        : "hero"),
                                 { .seed = settings.seed },
                                 VIEW_SIDE,
                                 16 };
    if (!scene_init(&s->scene, &config)) {
        return false;
    }
    if (in_a_gale) {
        wind_set_mean(&s->scene.sim.wind, (Vec2){ 0.6f * GALE_MPS, 0.8f * GALE_MPS });
    }
    s->memory = (SleeveMemory){ 0 };
    put_her_on(s);
    return true;
}

static void act_step(Studio *s, int32_t act, int32_t step) {
    const Input in = act == ACT_SHOW         ? show(step)
                     : act == ACT_TURNS      ? turns(step)
                     : act == ACT_POSTS      ? posts(step, 1)
                     : act == ACT_POSTS_BACK ? posts(step, -1)
                                             : input_neutral();
    if (act == ACT_SEATED && step == 60) {
        sim_throw_katana(&s->scene.sim, -1.0f, 22, 0.6f);
    }
    scene_step(&s->scene, &in);
    put_her_on(s);
}

/* where a point goes that is fast to a bone, which turns no more than it has to */
static Vec3 goes_with(Vec3 at, Vec3 from_was, Vec3 to_was, Vec3 from, Vec3 to) {
    const Vec3 was = vec3_norm(vec3_sub(to_was, from_was)), is = vec3_norm(vec3_sub(to, from));
    const Vec3 v = vec3_sub(at, from_was), axis = vec3_cross(was, is);
    const Vec3 once = vec3_cross(axis, v), twice = vec3_cross(axis, once);
    const float share = 1 / (1 + vec3_dot(was, is));
    return vec3_add(from, vec3_add(vec3_add(v, once), vec3_scale(twice, share)));
}

/* How far a point has moved against her arm. In its joints cloth goes with the one bone, with the
 * other or with anything between them: so from the line between the two places. */
static float moved_m(const Studio *s, int32_t side, int32_t i) {
    const Vec3 *was = s->pose_was.joint, *is = s->pose.joint;
    const int32_t over[] = { JOINT_WAIST, JOINT_SHOULDER + side, JOINT_ELBOW + side };
    const int32_t down[] = { JOINT_SHOULDER + side, JOINT_ELBOW + side, JOINT_WRIST + side };
    const int32_t *joint = i < SEAM_ROW * (s->count / ROWS) ? over : down;
    Vec3 went[2];
    for (int32_t bone = 0; bone < 2; bone++) {
        const int32_t from = joint[bone], to = joint[bone + 1];
        went[bone] = goes_with(s->was[side][i], was[from], was[to], is[from], is[to]);
    }
    const Vec3 line = vec3_sub(went[1], went[0]), off = vec3_sub(s->at[side][i], went[0]);
    const float share = vec3_dot(off, line) / fmaxf(vec3_dot(line, line), 1e-9f);
    return vec3_len(vec3_sub(off, vec3_scale(line, clampf(share, 0, 1))));
}

/* Before they remembered how they lay, a sleeve stood on the other side of her arm in the next
 * step, 0.3 m away: in every second stride, and in a gale. */
TEST_F(Studio, her_sleeves_do_not_jump_against_her_arms) {
    int32_t points = 0, moments = 0;
    float furthest_m = 0;
    for (int32_t nth = 0; nth < 2 * ACTS; nth++) {
        const int32_t act = nth / 2;
        REQUIRE(act_begins(fixture, act, nth % 2));
        for (int32_t step = 0; step < test_part(ACT_STEPS); step++) {
            act_step(fixture, act, step);
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                int32_t jumped = 0;
                float most_m = 0;
                for (int32_t i = 0; i < fixture->count; i++) {
                    const float way_m = moved_m(fixture, side, i);
                    jumped += way_m > JUMP_M;
                    most_m = fmaxf(most_m, way_m);
                }
                if (jumped > 0) {
                    printf("    act %d%s, step %d, side %d: %d points jump, %.0f mm\n", act,
                           nth % 2 ? " in a gale" : "", step, side, jumped, (double)most_m * 1e3);
                }
                points += jumped;
                moments += jumped > 0;
                furthest_m = fmaxf(furthest_m, most_m);
            }
        }
        scene_shutdown(&fixture->scene);
    }
    printf("    %d points in %d moments over %.0f mm, at most %.0f mm\n", points, moments,
           (double)JUMP_M * 1e3, (double)furthest_m * 1e3);
    CHECK_INT(points, 0);
}

/* The lower edge over the middle of her forearm: how far it is above the arm as it is drawn, and as
 * the cloth is that it follows. */
static void edge_over_arm(const Studio *s, int32_t side, float *out_drawn_m, float *out_cloth_m) {
    const Sim *sim = &s->scene.sim;
    const ClothPiece *piece = &sim->outfit.cloth.pieces[OUTFIT_SLEEVE_LEFT + side];
    const int32_t round = s->count / ROWS, node = piece->first + (piece->rows - 1) * piece->cols;
    const Vec3 *ring = &s->at[side][(SEAM_ROW + EDGE_RING) * round];
    const Vec3 arm = vec3_lerp(s->pose.joint[JOINT_ELBOW + side], s->pose.joint[JOINT_WRIST + side],
                               EDGE_ON_FOREARM);
    *out_drawn_m = ring[(round - 1) / 2].z - arm.z;
    *out_cloth_m = -1;
    for (int32_t col = 1; col < piece->cols; col++) { /* the highest place of its edge */
        *out_cloth_m = fmaxf(*out_cloth_m, hero_cloth_at(&sim->outfit, node + col, 1).z - arm.z);
    }
}

/* When she ran into a post the sleeve came home from behind her over the top of her arm and stood
 * there like a board, while the cloth hung long since. */
TEST_F(Studio, her_sleeves_hang_when_their_cloth_hangs) {
    int32_t longest = 0;
    for (int32_t nth = 0; nth < 2 * ACTS; nth++) {
        const int32_t act = nth / 2;
        int32_t up[SIDE_COUNT] = { 0 };
        REQUIRE(act_begins(fixture, act, nth % 2));
        for (int32_t step = 0; step < test_part(ACT_STEPS); step++) {
            act_step(fixture, act, step);
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                float drawn_m, cloth_m;
                edge_over_arm(fixture, side, &drawn_m, &cloth_m);
                up[side] = drawn_m > UP_M && cloth_m < -DOWN_M ? up[side] + 1 : 0;
                if (up[side] == UP_STEPS + 1) {
                    printf("    act %d%s, step %d, side %d: stands up\n", act,
                           nth % 2 ? " in a gale" : "", step, side);
                }
                longest = up[side] > longest ? up[side] : longest;
            }
        }
        scene_shutdown(&fixture->scene);
    }
    printf("    stands up for %d steps at most while its cloth hangs\n", longest);
    CHECK(longest <= UP_STEPS);
}

/* the first index of a part and how many it has */
static int32_t part_indices(const SolidMesh *mesh, int32_t part, int32_t *out_count) {
    int32_t first = 0;
    while (mesh->vertices[mesh->indices[first]].part != part) {
        first++;
    }
    int32_t end = first;
    while (end < mesh->index_count && mesh->vertices[mesh->indices[end]].part == part) {
        end++;
    }
    *out_count = end - first;
    return first;
}

/* How many of the points of her bare forearm that belong into the sleeve are not in it: the ring
 * where it ends, and one a little nearer to the hand, still behind the cuff. */
static int32_t skin_outside(const Studio *s, int32_t side) {
    const SolidMesh *mesh = &s->mesh;
    int32_t count, hand_count, outside = 0;
    const int32_t sleeve = part_indices(mesh, PART_SLEEVE + side, &count);
    const int32_t hand = part_indices(mesh, PART_HAND + side * PARTS_OF_A_HAND, &hand_count);
    const uint32_t *index = &mesh->indices[hand];
    const uint32_t cols = index[1] - index[0];
    for (uint32_t col = 0; col < cols; col += 2) {
        const Vec3 end = mesh->vertices[index[0] + col].pos;
        const Vec3 next = mesh->vertices[index[0] + col + cols].pos;
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 at = vec3_lerp(end, next, i * NEARER_THE_HAND);
            outside += !(mesh_times_round(mesh, sleeve, count, at) > 0.5f);
        }
    }
    return outside;
}

/* A hole that is open for one picture is a flash. Skin came through the sleeve near the cuff in
 * hard turns, where the cloth hung aslant to its ring. */
TEST_F(Studio, her_forearms_stay_in_her_sleeves) {
    int32_t moments = 0, points = 0;
    for (int32_t nth = 0; nth < 2 * ACTS; nth++) {
        const int32_t act = nth / 2;
        REQUIRE(act_begins(fixture, act, nth % 2));
        for (int32_t step = 0; step < test_part(ACT_STEPS); step++) {
            act_step(fixture, act, step);
            for (int32_t side = 0; side < SIDE_COUNT && step % 2 == 0; side++) {
                const int32_t outside = skin_outside(fixture, side);
                if (outside > 0) {
                    printf("    act %d%s, step %d, side %d: %d points bare\n", act,
                           nth % 2 ? " in a gale" : "", step, side, outside);
                }
                moments += outside > 0;
                points += outside;
            }
        }
        scene_shutdown(&fixture->scene);
    }
    printf("    %d points of skin outside in %d moments\n", points, moments);
    CHECK_INT(points, 0);
}

/* In a gale the ends of the sash went through the sleeve like a blade: in 6 looks of 100 a part of
 * one was in it. Squeezed between arm and hip it still is now and then. */
TEST_F(Studio, her_sash_does_not_go_through_her_sleeves) {
    const SolidMesh *mesh = &fixture->mesh;
    int32_t moments = 0, points = 0, looks = 0;
    for (int32_t nth = 0; nth < 2 * ACTS; nth++) {
        const int32_t act = nth / 2;
        REQUIRE(act_begins(fixture, act, nth % 2));
        for (int32_t step = 0; step < test_part(ACT_STEPS); step++) {
            act_step(fixture, act, step);
            for (int32_t i = 0; i < 2 * SIDE_COUNT && step % 3 == 0; i++) {
                int32_t count, sash_count, inside = 0;
                const int32_t sleeve = part_indices(mesh, PART_SLEEVE + i % 2, &count);
                const int32_t sash = part_indices(mesh, PART_SASH + i / 2, &sash_count);
                REQUIRE(mesh->vertices[mesh->indices[sash]].stuff == STUFF_SASH);
                const uint32_t *index = &mesh->indices[sash];
                const uint32_t cols = index[1] - index[0];
                for (uint32_t row = 2; row < SASH_ROWS; row++) {
                    const Vec3 at = mesh->vertices[index[0] + row * cols].pos;
                    inside += mesh_times_round(mesh, sleeve, count, at) > 0.5f;
                }
                moments += inside > 0;
                points += inside;
                looks++;
            }
        }
        printf("    act %d%s: %d points of the sash in a sleeve, %d moments up to here\n", act,
               nth % 2 ? " in a gale" : "", points, moments);
        scene_shutdown(&fixture->scene);
    }
    CHECK(moments * 100 < looks);
}
