/* nothing of her but the blade jumps from one picture to the next */
#include "check.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "hero_mesh.h"
#include "hero_shown.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define PICTURES 4 /* in a step of 1/60 s: 240 Hz */
#define MOST_M 0.0601f
#define VERTICES 46000
#define PLAY_STEPS 230 /* then she does it all again, going another way */
/* MeshVertex.part of palm and fingers */
#define FIRST_OF_HANDS 27
#define LAST_OF_HANDS 38

typedef struct {
    Scene scene;
    SolidMesh mesh;
    HeroShown shown;
    Vec3 made[VERTICES], drawn[VERTICES];
} Screen;

static bool screen_open(Screen *s) {
    Settings settings;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, VIEW_SIDE, 16 };
    return scene_init(&s->scene, &config) && mesh_init(&s->mesh, VERTICES, 260000, 1) &&
           hero_shown_init(&s->shown, VERTICES);
}

static void screen_close(Screen *s) {
    hero_shown_shutdown(&s->shown);
    mesh_shutdown(&s->mesh);
    scene_shutdown(&s->scene);
}

FIXTURE(Screen, screen_open, screen_close)

static Vec3 against_hips(const FormFrame *hips, Vec3 at) {
    const Vec3 off = vec3_sub(at, hips->at);
    return (Vec3){ vec3_dot(off, hips->axes.fwd), vec3_dot(off, hips->axes.left),
                   vec3_dot(off, hips->axes.up) };
}

/* draws, cuts, puts it away; stands, walks and runs, and turns about */
static Input play(int32_t step) {
    Input in = input_neutral();
    const int32_t turn = step / 45;
    const float way_rad = 2.3f * (float)turn;
    in.move = turn % 3 == 0 ? (Vec2){ 0, 0 } : (Vec2){ cosf(way_rad), sinf(way_rad) };
    in.aim = (Vec2){ cosf(way_rad), sinf(way_rad) };
    in.held[ACT_RUN] = turn % 3 == 2;
    in.pressed[ACT_ATTACK] =
        step % PLAY_STEPS == 20 || step % PLAY_STEPS == 62 || step % PLAY_STEPS == 100;
    in.pressed[ACT_SHEATHE] = step % PLAY_STEPS == 150;
    return in;
}

/* the longest way of a point since the picture before; `was` becomes where they are now */
static float longest_way_m(const Screen *s, const FormFrame *hips, bool hands_only, Vec3 *was) {
    float longest_m = 0;
    for (int32_t i = 0; i < s->mesh.vertex_count; i++) {
        const MeshVertex *vertex = &s->mesh.vertices[i];
        const Vec3 at = against_hips(hips, vertex->pos);
        const bool is_hand = vertex->part >= FIRST_OF_HANDS && vertex->part <= LAST_OF_HANDS;
        if (hands_only ? is_hand : vertex->stuff != STUFF_BLADE) {
            longest_m = fmaxf(longest_m, vec3_len(vec3_sub(at, was[i])));
        }
        was[i] = at;
    }
    return longest_m;
}

/* Her hands turn over slowly enough by themselves, and what else would jump glides. */
TEST_F(Screen, nothing_but_the_blade_jumps_between_two_pictures) {
    const Sim *sim = &fixture->scene.sim;
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword, NULL, NULL, false };
    float hands_m = 0, shown_m = 0;
    for (int32_t i = 0; i < 2 * PLAY_STEPS * PICTURES; i++) {
        if (i % PICTURES == 0) {
            const Input in = play(i / PICTURES);
            scene_step(&fixture->scene, &in);
        }
        const float alpha = (float)(i % PICTURES + 1) / PICTURES;
        const BodyPose pose = body_pose_at(&her.gait->body, alpha);
        const FormFrame hips = { { 0, 0, 0 }, pose.axes[TURNS_WITH_PELVIS], { 0, 0, 0 } };
        mesh_clear(&fixture->mesh);
        hero_mesh_add(&fixture->mesh, &her, pose.joint[JOINT_PELVIS], alpha, NULL, NULL);
        const float by_itself_m = longest_way_m(fixture, &hips, true, fixture->made);
        hero_shown_glide(&fixture->shown, &fixture->mesh,
                         (VertexRange){ 0, fixture->mesh.vertex_count }, &hips,
                         (double)i / (60 * PICTURES));
        const float glided_m = longest_way_m(fixture, &hips, false, fixture->drawn);
        hands_m = i > 0 ? fmaxf(hands_m, by_itself_m) : 0;
        shown_m = i > 0 ? fmaxf(shown_m, glided_m) : 0;
    }
    CHECK(hands_m < MOST_M);
    CHECK(shown_m < MOST_M);
}

TEST_F(Screen, what_jumps_glides_there_but_for_the_blade_and_after_a_pause) {
    SolidMesh *mesh = &fixture->mesh;
    const FormFrame hips = { { 0, 0, 0 }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { 0, 0, 0 } };
    mesh->vertex_count = 2;
    mesh->vertices[0] = (MeshVertex){ .stuff = STUFF_SKIN };
    mesh->vertices[1] = (MeshVertex){ .stuff = STUFF_BLADE };
    hero_shown_glide(&fixture->shown, mesh, (VertexRange){ 0, 2 }, &hips, 1);
    const double times_s[] = { 1 + 1.0 / 240, 1 + 2.0 / 240, 2 };
    const float seen_m[] = { 0.06f, 0.12f, 1 };
    for (int32_t i = 0; i < 3; i++) {
        mesh->vertices[0].pos = mesh->vertices[1].pos = (Vec3){ 1, 0, 0 };
        hero_shown_glide(&fixture->shown, mesh, (VertexRange){ 0, 2 }, &hips, times_s[i]);
        CHECK_NEAR(mesh->vertices[0].pos.x, seen_m[i], 1e-4);
        CHECK_NEAR(mesh->vertices[1].pos.x, 1, 1e-6);
    }
}
