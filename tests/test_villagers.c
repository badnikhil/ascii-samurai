/* The villagers as one can watch them: their joints, their way over the ground, and what they make
 * of her. Each test runs the whole step of the sim, on level ground. */
#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "sim.h"
#include "villager_mesh.h"

#define HER_AT { 64, 64 }
#define FAR_AT { 220, 64 }

static const Vec2 ROUND[] = { { 58, 61.5f }, { 64, 60.8f }, { 70, 61.5f },
                              { 73, 58 },    { 70, 54.5f }, { 64, 54 },
                              { 58, 54.5f }, { 55, 58 },    { 58, 61.5f } };
#define ROUND_POINTS ((int32_t)(sizeof ROUND / sizeof ROUND[0]))

typedef struct {
    Sim sim;
    Input in;
} Hamlet;

static bool hamlet_setup(Hamlet *fixture);
static void hamlet_teardown(Hamlet *fixture);
static void add(Hamlet *h, VillagerKind kind, Vec2 at_m);
static void add_all_kinds(Hamlet *h);
static void run(Hamlet *h, float seconds);
static void press(Hamlet *h, Action action);
static void all_do(Hamlet *h, VillagerDoes what);
static float apart_m(Vec3 a, Vec3 b);
static float bone_m(const Villager *v, Joint a, Joint b, int32_t side);

FIXTURE(Hamlet, hamlet_setup, hamlet_teardown)

TEST_F(Hamlet, bones_keep_their_lengths_whatever_they_carry_and_do) {
    add_all_kinds(fixture);
    for (int32_t step = 0; step < 60 * SIM_HZ; step++) {
        if (step % (15 * SIM_HZ) == 0) {
            press(fixture, ACT_BOW);
        }
        sim_step(&fixture->sim, &fixture->in);
        for (int32_t i = 0; i < 3 * SIDE_COUNT; i++) {
            const Villager *v = &fixture->sim.villagers.all[i / SIDE_COUNT];
            const int32_t side = i % SIDE_COUNT;
            CHECK_NEAR(bone_m(v, JOINT_HIP, JOINT_KNEE, side), v->build.thigh_m, 2e-3f);
            CHECK_NEAR(bone_m(v, JOINT_KNEE, JOINT_ANKLE, side), v->build.shank_m, 2e-3f);
            CHECK_NEAR(bone_m(v, JOINT_SHOULDER, JOINT_ELBOW, side), v->build.upper_arm_m, 2e-3f);
            CHECK_NEAR(bone_m(v, JOINT_ELBOW, JOINT_WRIST, side), v->build.forearm_m, 2e-3f);
        }
    }
}

TEST_F(Hamlet, a_foot_that_is_down_does_not_slide) {
    add_all_kinds(fixture);
    all_do(fixture, VILLAGER_WALKS);
    run(fixture, 3);
    int32_t seen = 0;
    for (int32_t step = 0; step < 20 * SIM_HZ; step++) {
        const Villagers before = fixture->sim.villagers;
        sim_step(&fixture->sim, &fixture->in);
        for (int32_t i = 0; i < 3 * SIDE_COUNT; i++) {
            const Foot *was = &before.all[i / 2].gait.foot[i % 2];
            const Foot *is = &fixture->sim.villagers.all[i / 2].gait.foot[i % 2];
            if (was->planted && is->planted) {
                CHECK_NEAR(apart_m(was->sole, is->sole), 0, 1e-4f);
                seen++;
            }
        }
    }
    CHECK(seen > 20 * SIM_HZ * 3);
}

/* paces and steps: the old man is the slowest and takes the shortest steps for his legs */
TEST_F(Hamlet, age_and_load_shorten_the_step) {
    add_all_kinds(fixture);
    all_do(fixture, VILLAGER_WALKS);
    run(fixture, 4);
    float way_m[VILLAGER_KINDS] = { 0 }, step_m[VILLAGER_KINDS];
    int32_t strikes[VILLAGER_KINDS] = { 0 };
    for (int32_t step = 0; step < 15 * SIM_HZ; step++) {
        const Villagers before = fixture->sim.villagers;
        sim_step(&fixture->sim, &fixture->in);
        for (int32_t i = 0; i < VILLAGER_KINDS; i++) {
            const Villager *is = &fixture->sim.villagers.all[i], *was = &before.all[i];
            way_m[i] += apart_m(is->body.pos, was->body.pos);
            strikes[i] += is->gait.foot[0].planted && !was->gait.foot[0].planted;
        }
    }
    for (int32_t i = 0; i < VILLAGER_KINDS; i++) {
        REQUIRE(strikes[i] > 4);
        step_m[i] = way_m[i] / (2 * (float)strikes[i]);
    }
    CHECK_NEAR(way_m[VILLAGER_ELDER] / 15, 0.72f, 0.1f);
    CHECK_NEAR(way_m[VILLAGER_WOMAN] / 15, 1.12f, 0.12f);
    CHECK(step_m[VILLAGER_ELDER] < 0.75f * step_m[VILLAGER_WOMAN]);
    CHECK(step_m[VILLAGER_GRANDMOTHER] < step_m[VILLAGER_ELDER]);
    CHECK(step_m[VILLAGER_BROAD] > step_m[VILLAGER_FARMER]);
    CHECK(step_m[VILLAGER_CHILD] < step_m[VILLAGER_WOMAN]); /* and so quicker ones */
}

TEST_F(Hamlet, they_turn_to_her_and_bow_when_she_bows) {
    add_all_kinds(fixture);
    all_do(fixture, VILLAGER_STANDS);
    run(fixture, 1);
    float deepest_rad[3] = { 0 };
    press(fixture, ACT_BOW);
    for (int32_t step = 0; step < 7 * SIM_HZ; step++) {
        sim_step(&fixture->sim, &fixture->in);
        for (int32_t i = 0; i < 3; i++) {
            const Villager *v = &fixture->sim.villagers.all[i];
            deepest_rad[i] = fmaxf(deepest_rad[i], v->gait.stance.bow_rad);
            if (v->bow.depth > 0.5f) {
                const Vec3 to = vec3_sub(fixture->sim.world.ents[0].pos, v->body.pos);
                const float off = remainderf(atan2f(to.y, to.x) - v->heading_rad, TAU_F);
                CHECK(fabsf(off) < 0.5f);
            }
        }
    }
    for (int32_t i = 0; i < 3; i++) {
        CHECK(deepest_rad[i] > 0.4f);
        CHECK_NEAR(fixture->sim.villagers.all[i].bow.depth, 0, 1e-6f);
    }
}

TEST_F(Hamlet, she_bows_only_standing_and_with_the_sword_away) {
    press(fixture, ACT_BOW);
    run(fixture, 1);
    CHECK(fixture->sim.gait.stance.bow_rad > 0.5f);
    fixture->in.move = (Vec2){ 1, 0 };
    run(fixture, 1.2f);
    CHECK_NEAR(fixture->sim.gait.stance.bow_rad, 0, 1e-6f);
    press(fixture, ACT_BOW);
    run(fixture, 1);
    CHECK_NEAR(fixture->sim.gait.stance.bow_rad, 0, 1e-6f);
}

TEST_F(Hamlet, they_step_back_from_the_drawn_sword_with_their_eyes_on_her) {
    add_all_kinds(fixture);
    all_do(fixture, VILLAGER_STANDS);
    run(fixture, 0.5f);
    press(fixture, ACT_ATTACK);
    run(fixture, 6);
    for (int32_t i = 0; i < 3; i++) {
        const Villager *v = &fixture->sim.villagers.all[i];
        const Vec3 to = vec3_sub(fixture->sim.world.ents[0].pos, v->body.pos);
        CHECK(vec2_len((Vec2){ to.x, to.y }) > 4.5f);
        CHECK(fabsf(remainderf(atan2f(to.y, to.x) - v->heading_rad, TAU_F)) < 0.3f);
    }
}

/* What she loses he gets, but for what their feet push in that one step. */
TEST_F(Hamlet, who_is_run_into_stumbles_by_her_momentum_and_catches_himself) {
    add(fixture, VILLAGER_WOMAN, (Vec2){ 72, 64 });
    all_do(fixture, VILLAGER_STANDS);
    fixture->in.move = (Vec2){ 1, 0 };
    fixture->in.held[ACT_RUN] = true;
    const Villager *v = &fixture->sim.villagers.all[0];
    const Entity *her = &fixture->sim.world.ents[0];
    const float kg = villager_mass_kg(VILLAGER_WOMAN);
    bool met = false;
    float nearest_m = 100;
    for (int32_t step = 0; step < 6 * SIM_HZ; step++) {
        const float hers = her->vel.x, his = v->body.vel.x;
        sim_step(&fixture->sim, &fixture->in);
        nearest_m = fminf(nearest_m, apart_m(her->pos, v->body.pos));
        if (!met && v->body.vel.x > his + 1) {
            met = true;
            fixture->in = input_neutral();
            CHECK(hers > 3.5f);
            CHECK_INT(v->does, VILLAGER_STUMBLES);
            const float before = HERO_MASS_KG * hers + kg * his;
            CHECK_NEAR(HERO_MASS_KG * her->vel.x + kg * v->body.vel.x, before, 0.05f * before);
        }
    }
    CHECK(met);
    CHECK(nearest_m > 0.41f);
    CHECK(v->does != VILLAGER_STUMBLES);
    CHECK(v->body.pos.x > 72.3f && v->body.pos.x < 76);
}

TEST_F(Hamlet, they_make_room_for_each_other_and_for_her) {
    for (int32_t i = 0; i < 6; i++) {
        add(fixture, (VillagerKind)(i % 3), ROUND[i]);
        fixture->sim.villagers.all[i].along = i % 2 ? 1 : -1;
        fixture->sim.villagers.all[i].next = i;
    }
    sim_place_hero(&fixture->sim, (Vec2){ 64, 60.8f });
    all_do(fixture, VILLAGER_WALKS);
    const Villager *all = fixture->sim.villagers.all;
    int32_t jolts = 0;
    for (int32_t step = 0; step < 90 * SIM_HZ; step++) {
        sim_step(&fixture->sim, &fixture->in);
        for (int32_t i = 0; i < 6; i++) {
            jolts += all[i].does == VILLAGER_STUMBLES;
        }
    }
    CHECK_INT(jolts, 0);
}

TEST_F(Hamlet, far_ones_sleep_and_have_gone_on_when_she_comes_back) {
    add_all_kinds(fixture);
    all_do(fixture, VILLAGER_WALKS);
    sim_place_hero(&fixture->sim, (Vec2)FAR_AT);
    run(fixture, 1);
    const Vec3 from = fixture->sim.villagers.all[0].body.pos;
    run(fixture, 30);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(fixture->sim.villagers.all[i].sleeps);
    }
    CHECK_NEAR(apart_m(from, fixture->sim.villagers.all[0].body.pos), 0, 1e-6f);
    sim_place_hero(&fixture->sim, (Vec2)HER_AT);
    run(fixture, 0.1f);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(!fixture->sim.villagers.all[i].sleeps);
    }
    CHECK(apart_m(from, fixture->sim.villagers.all[0].body.pos) > 2);
}

TEST_F(Hamlet, no_more_than_twelve) {
    for (int32_t i = 0; i < VILLAGERS_MAX; i++) {
        add(fixture, VILLAGER_ELDER, (Vec2){ 50 + 2 * (float)i, 50 });
    }
    CHECK(!sim_add_villager(&fixture->sim, &(VillagerSpawn){ .at_m = { 60, 60 } }));
    CHECK_INT(fixture->sim.villagers.count, VILLAGERS_MAX);
}

TEST_F(Hamlet, two_runs_are_the_same) {
    add_all_kinds(fixture);
    press(fixture, ACT_BOW);
    run(fixture, 60);
    CHECK_GOLDEN("villagers_after_60_s", villagers_hash(&fixture->sim.villagers));
}

/* The letters lie by `weave`: it must not change with the pose, or they crawl. */
TEST_F(Hamlet, signs_keep_their_place_in_the_clothes_and_twelve_fit) {
    for (int32_t i = 0; i < VILLAGERS_MAX; i++) {
        add(fixture, (VillagerKind)(i % 3), (Vec2){ 52 + 2 * (float)i, 58 });
    }
    SolidMesh first, later;
    REQUIRE(mesh_init(&first, VILLAGER_VERTICES, VILLAGER_INDICES, 1));
    REQUIRE(mesh_init(&later, VILLAGER_VERTICES, VILLAGER_INDICES, 1));
    all_do(fixture, VILLAGER_WALKS);
    for (int32_t i = 0; i < VILLAGERS_MAX; i++) {
        villager_mesh_add(&first, &fixture->sim.villagers.all[i], (Vec3){ 0, 0, 0 }, 1);
    }
    run(fixture, 2.3f);
    for (int32_t i = 0; i < VILLAGERS_MAX; i++) {
        villager_mesh_add(&later, &fixture->sim.villagers.all[i], (Vec3){ 0, 0, 0 }, 0.4f);
    }
    CHECK_INT(first.left_out, 0);
    CHECK_INT(later.vertex_count, first.vertex_count);
    int32_t moved = 0, bad = 0;
    for (int32_t i = 0; i < first.vertex_count; i++) {
        const MeshVertex *a = &first.vertices[i], *b = &later.vertices[i];
        moved += memcmp(&a->weave, &b->weave, sizeof a->weave) != 0 || a->part != b->part;
        bad += !isfinite(b->pos.x + b->pos.y + b->pos.z + b->normal.x + b->normal.z);
        bad += a->stuff < FOLK_SKIN || a->stuff >= FOLK_END || a->part < 100;
    }
    CHECK_INT(moved, 0);
    CHECK_INT(bad, 0);
    mesh_shutdown(&first);
    mesh_shutdown(&later);
}

static bool hamlet_setup(Hamlet *fixture) {
    const SimConfig config = { .seed = 7 };
    if (!sim_init_with_terrain(&fixture->sim, &config, 256, 128)) {
        return false;
    }
    const Vec2 at = HER_AT;
    const int32_t her = world_add_entity(&fixture->sim.world, (Vec3){ at.x, at.y, 0 },
                                         HERO_RADIUS_M, HERO_HEIGHT_M);
    sim_set_hero(&fixture->sim, her);
    sim_place_hero(&fixture->sim, at);
    fixture->in = input_neutral();
    return true;
}

static void hamlet_teardown(Hamlet *fixture) {
    sim_shutdown(&fixture->sim);
}

static void add(Hamlet *h, VillagerKind kind, Vec2 at_m) {
    const VillagerSpawn one = { kind, at_m, 0, { ROUND, ROUND_POINTS }, 0 };
    CHECK(sim_add_villager(&h->sim, &one));
}

static void add_all_kinds(Hamlet *h) {
    add(h, VILLAGER_ELDER, (Vec2){ 62.6f, 64 });
    add(h, VILLAGER_WOMAN, (Vec2){ 65.4f, 64 });
    add(h, VILLAGER_FARMER, (Vec2){ 66.8f, 64 });
    add(h, VILLAGER_GRANDMOTHER, (Vec2){ 68.2f, 64 });
    add(h, VILLAGER_BROAD, (Vec2){ 69.6f, 64 });
    add(h, VILLAGER_CHILD, (Vec2){ 61.2f, 64 });
}

static void run(Hamlet *h, float seconds) {
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ + 0.5f); i++) {
        sim_step(&h->sim, &h->in);
    }
}

static void press(Hamlet *h, Action action) {
    h->in.pressed[action] = true;
    sim_step(&h->sim, &h->in);
    h->in.pressed[action] = false;
}

static void all_do(Hamlet *h, VillagerDoes what) {
    for (int32_t i = 0; i < h->sim.villagers.count; i++) {
        h->sim.villagers.all[i].does = what;
        h->sim.villagers.all[i].left_s = 1000;
    }
}

static float apart_m(Vec3 a, Vec3 b) {
    return vec2_len((Vec2){ a.x - b.x, a.y - b.y });
}

static float bone_m(const Villager *v, Joint a, Joint b, int32_t side) {
    const Vec3 *joint = v->gait.body.joint;
    return vec3_len(vec3_sub(joint[joint_of(a, side)], joint[joint_of(b, side)]));
}
