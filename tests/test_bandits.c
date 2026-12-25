/* The three men: whole in every pose, their signs fixed in the cloth, apart from her and from each
 * other for the shaders, and what hangs on them swings and comes to rest. */
#include "bandit_mesh.h"

#include <string.h>

#include "bandit_parts.h"
#include "check.h"
#include "scene.h"

#define KEYS 4 /* the last one lets them fall */

typedef struct {
    Scene scene;
    SolidMesh mesh, other;
} Men;
static bool men_setup(Men *fixture);
static void men_teardown(Men *fixture);
FIXTURE(Men, men_setup, men_teardown);

static void draw(const Men *men, SolidMesh *mesh);
static void go_on(Men *men, int32_t steps);

TEST_F(Men, no_letter_moves_in_the_cloth_whatever_they_do) {
    draw(fixture, &fixture->mesh);
    for (int32_t key = 0; key < KEYS; key++) {
        fixture->scene.def->on_key(&fixture->scene.sim, key);
        go_on(fixture, 25);
        /* the sword that the thrower has in guard is more, so only as far as he has none */
        if (key == 0) {
            continue;
        }
        draw(fixture, &fixture->other);
        CHECK_INT(fixture->other.left_out, 0);
        REQUIRE(fixture->other.vertex_count == fixture->mesh.vertex_count);
        int32_t moved = 0, bad = 0;
        for (int32_t i = 0; i < fixture->mesh.vertex_count; i++) {
            const MeshVertex *a = &fixture->mesh.vertices[i], *b = &fixture->other.vertices[i];
            moved += memcmp(&a->weave, &b->weave, sizeof a->weave) != 0 || a->part != b->part;
            bad += !isfinite(b->pos.x + b->pos.y + b->pos.z + b->normal.x + b->normal.z);
            bad += vec3_len(vec3_sub(b->pos, a->pos)) > 2.6f; /* torn off */
        }
        CHECK_INT(moved, 0);
        CHECK_INT(bad, 0);
    }
}

TEST_F(Men, each_has_parts_of_his_own_after_all_of_hers) {
    for (int32_t i = 0; i < BANDIT_KINDS; i++) {
        mesh_clear(&fixture->mesh);
        bandit_mesh_add(&fixture->mesh, &fixture->scene.sim.bandits.all[i], (Vec3){ 64, 64, 0 }, 1);
        const int32_t first = BANDIT_FIRST_PART + i * BANDIT_PARTS_EACH;
        int32_t others = 0, strange = 0;
        for (int32_t k = 0; k < fixture->mesh.vertex_count; k++) {
            const MeshVertex *vertex = &fixture->mesh.vertices[k];
            others += vertex->part < first || vertex->part >= first + BANDIT_PARTS_EACH;
            strange += vertex->stuff < BANDIT_SKIN || vertex->stuff >= BANDIT_STUFFS_END;
        }
        CHECK_INT(others, 0);
        CHECK_INT(strange, 0);
    }
}

TEST_F(Men, a_blade_in_the_sheath_stays_inside_it) {
    const Bandit *man = &fixture->scene.sim.bandits.all[BANDIT_THROWER];
    const KatanaPose blade = bandit_sheathed(man);
    CHECK_NEAR(vec3_len(vec3_sub(blade.guard, man->sheath.mouth)), 0, 1e-5f);
    CHECK_NEAR(vec3_dot(blade.axes.fwd, man->sheath.to_tip), 1, 1e-4f);
    CHECK_NEAR(bandit_blade_m(BANDIT_THROWER), BLADE_M, 1e-6f);
    CHECK_NEAR(bandit_curve_m(BANDIT_THROWER, 0.3f), katana_curve_m(0.3f), 1e-6f);
}

TEST_F(Men, hair_and_coat_lag_behind_and_come_to_rest) {
    Bandits *bandits = &fixture->scene.sim.bandits;
    go_on(fixture, 240);
    const Bandit *man = &bandits->all[BANDIT_THROWER];
    const Vec3 still = man->swing[SWING_COAT];
    CHECK(vec3_len(vec3_sub(still, man->swing_prev[SWING_COAT])) < 1e-4f);
    /* he goes ahead (south) at 3 m/s for half a second */
    float behind_m = 0;
    for (int32_t step = 0; step < 30; step++) {
        Skeleton *body = &bandits->all[BANDIT_THROWER].body;
        skeleton_begin_step(body);
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            body->joint[i].y -= 3.0f / 60;
        }
        go_on(fixture, 1);
        behind_m = fmaxf(behind_m, man->swing[SWING_COAT + SWING_WAYS / 2].y - still.y);
    }
    CHECK(behind_m > 0.08f);
    CHECK(behind_m < 0.60f);
    go_on(fixture, 300);
    CHECK(vec3_len(vec3_sub(man->swing[SWING_COAT], still)) < 0.02f);
}

static bool men_setup(Men *fixture) {
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    return scene_init(&fixture->scene, &config) &&
           mesh_init(&fixture->mesh, BANDIT_VERTICES, BANDIT_INDICES, 1) &&
           mesh_init(&fixture->other, BANDIT_VERTICES, BANDIT_INDICES, 1);
}

static void men_teardown(Men *fixture) {
    mesh_shutdown(&fixture->mesh);
    mesh_shutdown(&fixture->other);
    scene_shutdown(&fixture->scene);
}

static void draw(const Men *men, SolidMesh *mesh) {
    mesh_clear(mesh);
    for (int32_t i = 0; i < BANDIT_KINDS; i++) {
        bandit_mesh_add(mesh, &men->scene.sim.bandits.all[i], (Vec3){ 64, 64, 0 }, 0.5f);
    }
}

static void go_on(Men *men, int32_t steps) {
    const Input none = input_neutral();
    for (int32_t i = 0; i < steps; i++) {
        scene_step(&men->scene, &none);
    }
}
