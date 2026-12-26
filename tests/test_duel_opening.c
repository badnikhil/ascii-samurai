/* How her fight begins: the thrown sword stops before her face, and on her way from the ground to
 * where the fight has her she stays one whole. */
#include <stdio.h>

#include "check.h"
#include "clock.h"
#include "hero_hat.h"
#include "hero_mesh.h"
#include "scene.h"

#define LONGEST_S 12
#define BEFORE_HER_FACE_M 0.15f
#define STRETCHES 0.03f   /* a bone, of its length */
#define FASTEST_MPS 11.0f /* her finger tips, as they go for the blade */
#define DEEPEST_M 0.03f
#define OUT_OF_SIGHT_M 2.5f /* while the camera is near her; it sees half of that */

#define JUMPS_M 0.025f          /* against how it went on in the step before */
#define JUMPS_CATCHING_M 0.065f /* her arm, while she reaches for the blade and stops it */
#define OFF_HILT_M 0.02f
#define HOLDS_FROM_S 4.8f
#define GRIP_M 0.055f /* behind the guard */
#define IN_SHEATH_M 0.02f
#define DRAWS_AT_S 5.65f

enum { HAT = JOINT_COUNT, HILT, PLACES };

#define VERTICES 46000
#define GETS_UP_S 4.0f /* before that a blow of air goes through her clothes, and may */
/* cloth: a fold that slips off another. The blade is left out: drawn or in its sheath it goes with
 * the hilt. */
#define DRAWN_JUMPS_M 0.09f /* the hem of her wide left sleeve as she draws: 0.081, seen as one sweep */

#define STORY_S 43
#define TIP_M 0.02f     /* so little of it is still inside: it is out */
#define BESIDE_M 0.012f /* the sheath is that much wider than the blade */

static Scene scene;

typedef struct {
    bool catches, over;
    float man_m, nearest_m, stretched, fastest_mps, deepest_m;
    Joint which;
} Seen;

static float bone_off(const Skeleton *body, Joint from, Joint to, float long_m) {
    return fabsf(vec3_len(vec3_sub(body->joint[from], body->joint[to])) / long_m - 1);
}

static float stretched(const Skeleton *body) {
    float most = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint shoulder = joint_of(JOINT_SHOULDER, side), elbow = joint_of(JOINT_ELBOW, side),
                    wrist = joint_of(JOINT_WRIST, side), hip = joint_of(JOINT_HIP, side),
                    knee = joint_of(JOINT_KNEE, side), ankle = joint_of(JOINT_ANKLE, side);
        most = fmaxf(most, bone_off(body, shoulder, elbow, UPPER_ARM_M));
        most = fmaxf(most, bone_off(body, elbow, wrist, FOREARM_M));
        most = fmaxf(most, bone_off(body, hip, knee, THIGH_M));
        most = fmaxf(most, bone_off(body, knee, ankle, SHANK_M));
    }
    return most;
}

static void look(Seen *seen, const Sim *sim) {
    const Skeleton *body = &sim->gait.body;
    const float ground_m = sim->sit.at.z;
    seen->stretched = fmaxf(seen->stretched, stretched(body));
    for (int32_t j = 0; j < JOINT_COUNT; j++) {
        const float mps = vec3_len(vec3_sub(body->joint[j], body->prev[j])) * SIM_HZ;
        if (mps > seen->fastest_mps) {
            seen->fastest_mps = mps;
            seen->which = (Joint)j;
        }
        seen->deepest_m = fmaxf(seen->deepest_m, ground_m - body->joint[j].z);
    }
    if (sim->thrown.state != KATANA_NOWHERE && sim->sit.sits) {
        const Vec3 to = vec3_sub(katana_tip(&sim->thrown.pose), body->joint[JOINT_HEAD]);
        seen->nearest_m = fminf(seen->nearest_m, vec3_len(to));
    }
    seen->catches |= sim->sit.held_s >= 0;
    const bool is_near = duel_opening_is_near(&sim->duel.opening);
    for (int32_t i = 0; i < sim->bandits.count && is_near; i++) {
        const Vec3 man = sim->bandits.all[i].body.joint[JOINT_PELVIS];
        seen->man_m = fminf(seen->man_m, vec3_len(vec3_sub(man, body->joint[JOINT_PELVIS])));
    }
}

static HeroFigure figure(const Sim *sim) {
    return (HeroFigure){ &sim->gait, &sim->outfit, &sim->sword,
                         &sim->sit,  &sim->thrown, sim->hero_has_hat };
}

/* What is not to be seen lies in one point (form_put_nothing): her feet while she sits. */
static bool is_hidden(const Vec3 *points, int32_t i) {
    return vec3_len(vec3_sub(points[i], points[i > 0 ? i - 1 : 1])) == 0 ||
           vec3_len(vec3_sub(points[i], points[i + 1])) == 0;
}

/* what is drawn of her: her joints, the top of her hat, the hilt of her own sword; true while that
 * is in its sheath */
static bool places_of(const Sim *sim, Vec3 out[PLACES]) {
    const HeroFigure her = figure(sim);
    const BodyPose pose = hero_mesh_pose(&her, 1);
    memcpy(out, pose.joint, sizeof pose.joint);
    const FormFrame skull = { pose.joint[JOINT_HEAD], pose.axes[TURNS_WITH_HEAD], { 0, 0, 0 } };
    const FormFrame hat = hero_hat_frame(&skull, &sim->sit, 0);
    out[HAT] = form_frame_point(&hat, (Vec3){ 0, 0, HAT_APEX_M });
    const KatanaPlace katana =
        sim->sit.sits ? hero_katana_laid(&sim->sit.laid) : hero_katana_at(&sim->sword, &pose, 1);
    out[HILT] = vec3_sub(katana.held.at, vec3_scale(katana.held.axes.fwd, GRIP_M));
    return vec3_len(vec3_sub(katana.held.at, katana.worn.at)) < IN_SHEATH_M;
}

TEST(nothing_of_her_jumps_and_her_hand_stays_on_the_hilt) {
    const SceneConfig config = { scene_find("fight"), { .seed = 7 }, VIEW_WORLD, 16 };
    REQUIRE(scene_init(&scene, &config));
    static Vec3 at[3][PLACES];
    const Input none = input_neutral();
    float most_m = 0, off_m = 0, most_s = 0, off_s = 0;
    int32_t which = 0, bare_too_soon = 0;
    for (int32_t step = 0; step < 9 * SIM_HZ; step++) {
        scene_step(&scene, &none);
        const float time_s = (float)step / SIM_HZ;
        const Vec3 *b = at[(step + 2) % 3], *a = at[(step + 1) % 3];
        Vec3 *now = at[step % 3];
        bare_too_soon += !places_of(&scene.sim, now) && time_s < DRAWS_AT_S;
        for (int32_t i = 0; i < PLACES && step > 1; i++) {
            const Vec3 goes = vec3_sub(now[i], b[i]), went = vec3_sub(b[i], a[i]);
            const bool catches = scene.sim.sit.sits && scene.sim.sit.reach_s >= 0;
            const float jump_m =
                vec3_len(vec3_sub(goes, went)) * (catches ? JUMPS_M / JUMPS_CATCHING_M : 1);
            if (jump_m > most_m) {
                most_m = jump_m;
                most_s = time_s;
                which = i;
            }
        }
        const Vec3 palm =
            vec3_lerp(now[JOINT_WRIST + SIDE_RIGHT], now[JOINT_HAND + SIDE_RIGHT], 0.5f);
        const float beside_m = vec3_len(vec3_sub(palm, now[HILT]));
        if (time_s > HOLDS_FROM_S && beside_m > off_m) {
            off_m = beside_m;
            off_s = time_s;
        }
    }
    printf("place %d jumps %.3f m at %.2f s; her palm %.3f m off the hilt at %.2f s\n", which,
           (double)most_m, (double)most_s, (double)off_m, (double)off_s);
    CHECK(most_m < JUMPS_M);
    CHECK(off_m < OFF_HILT_M);
    CHECK(bare_too_soon == 0);
    scene_shutdown(&scene);
}

TEST(she_stops_the_sword_and_rises_into_the_fight) {
    const SceneConfig config = { scene_find("fight"), { .seed = 7 }, VIEW_WORLD, 16 };
    REQUIRE(scene_init(&scene, &config));
    Seen seen = { .nearest_m = 100, .man_m = 100 };
    const Input none = input_neutral();
    for (int32_t step = 0; step < LONGEST_S * SIM_HZ && !seen.over; step++) {
        scene_step(&scene, &none);
        look(&seen, &scene.sim);
        seen.over = !scene.sim.duel.opening.runs;
    }
    scene_step(&scene, &none); /* the first step that is the fight's alone */
    look(&seen, &scene.sim);
    printf("a man %.2f m, nearest %.2f m, stretched %.3f, fastest %.1f m/s (joint %d), deepest "
           "%.3f m\n",
           (double)seen.man_m, (double)seen.nearest_m, (double)seen.stretched,
           (double)seen.fastest_mps, seen.which, (double)seen.deepest_m);
    CHECK(seen.catches && seen.over);
    CHECK(seen.man_m > OUT_OF_SIGHT_M);
    CHECK(seen.nearest_m > BEFORE_HER_FACE_M);
    CHECK(seen.stretched < STRETCHES);
    CHECK(seen.fastest_mps < FASTEST_MPS);
    CHECK(seen.deepest_m < DEEPEST_M);
    scene_shutdown(&scene);
}

/* All that is drawn of her, point by point, as whoever watches picture by picture sees it. */
TEST(nothing_that_is_drawn_of_her_jumps) {
    const SceneConfig config = { scene_find("fight"), { .seed = 7 }, VIEW_WORLD, 16 };
    static SolidMesh mesh;
    static Vec3 at[3][VERTICES];
    static SleeveMemory sleeves;
    REQUIRE(scene_init(&scene, &config) && mesh_init(&mesh, VERTICES, 260000, 1));
    const Input none = input_neutral();
    const Vec3 origin = scene.sim.sit.at;
    float most_m = 0, most_s = 0;
    int32_t which = 0;
    for (int32_t step = 0; step < 8 * SIM_HZ; step++) {
        scene_step(&scene, &none);
        const Sim *sim = &scene.sim;
        const HeroFigure her = figure(sim);
        mesh_clear(&mesh);
        sleeves.now_s = sim_time_s(sim);
        hero_mesh_add(&mesh, &her, origin, 1, NULL, &sleeves);
        for (int32_t i = 0; i < mesh.vertex_count; i++) {
            at[step % 3][i] = mesh.vertices[i].pos;
        }
        const float time_s = (float)step / SIM_HZ;
        for (int32_t i = 0; i < mesh.vertex_count - 1 && time_s > GETS_UP_S; i++) {
            const Vec3 was = at[(step + 2) % 3][i], before = at[(step + 1) % 3][i];
            const Vec3 goes = vec3_sub(at[step % 3][i], was), went = vec3_sub(was, before);
            const float jump_m = vec3_len(vec3_sub(goes, went));
            const bool is_seen =
                !is_hidden(at[0], i) && !is_hidden(at[1], i) && !is_hidden(at[2], i);
            if (jump_m > most_m && is_seen && mesh.vertices[i].stuff != STUFF_BLADE) {
                most_m = jump_m;
                most_s = time_s;
                which = i;
            }
        }
    }
    printf("drawn point %d (form %d, stuff %d) jumps %.3f m at %.2f s\n", which,
           mesh.vertices[which].part, mesh.vertices[which].stuff, (double)most_m, (double)most_s);
    CHECK(most_m < DRAWN_JUMPS_M);
    mesh_shutdown(&mesh);
    scene_shutdown(&scene);
}

typedef struct {    /* of her own sword as it is drawn */
    float out_m;    /* from the mouth of the sheath to the guard */
    float beside_m; /* so far the part inside is off the line of the sheath, at most */
} InSheath;

static InSheath in_sheath(const Sim *sim, float alpha) {
    const HeroFigure her = figure(sim);
    const BodyPose pose = hero_mesh_pose(&her, alpha);
    const KatanaPlace katana = sim->sit.sits ? hero_katana_laid(&sim->sit.laid)
                                             : hero_katana_at(&sim->sword, &pose, alpha);
    const Vec3 mouth = katana.worn.at, way = katana.worn.axes.fwd, guard = katana.held.at;
    InSheath in = { vec3_len(vec3_sub(guard, mouth)), 0 };
    for (int32_t i = 0; i <= 10; i++) {
        const Vec3 at = vec3_add(guard, vec3_scale(katana.held.axes.fwd, BLADE_M * (float)i / 10));
        const Vec3 off = vec3_sub(at, mouth);
        const float along_m = vec3_dot(off, way);
        if (along_m > 0) {
            in.beside_m = fmaxf(in.beside_m, vec3_len(vec3_sub(off, vec3_scale(way, along_m))));
        }
    }
    return in;
}

/* From the start on until it is drawn, and back from the end until it was put to the mouth: what is
 * inside lies in the line of the sheath, in every step and between two. */
TEST(her_blade_is_inside_the_sheath_or_out_of_it) {
    const SceneConfig config = { scene_find("fight"), { .seed = 7 }, VIEW_WORLD, 16 };
    static InSheath seen[STORY_S * SIM_HZ * 2];
    REQUIRE(scene_init(&scene, &config));
    const Input none = input_neutral();
    const int32_t count = STORY_S * SIM_HZ * 2;
    for (int32_t i = 0; i < count; i += 2) {
        scene_step(&scene, &none);
        seen[i] = in_sheath(&scene.sim, 0.5f);
        seen[i + 1] = in_sheath(&scene.sim, 1);
    }
    int32_t drawn = 0, put_in = count - 1, worst = 0;
    while (drawn < count && seen[drawn].out_m < BLADE_M - TIP_M) {
        worst = seen[drawn].beside_m > seen[worst].beside_m ? drawn : worst;
        drawn++;
    }
    int32_t worst_end = put_in;
    while (put_in > drawn && seen[put_in].out_m < BLADE_M - TIP_M) {
        worst_end = seen[put_in].beside_m > seen[worst_end].beside_m ? put_in : worst_end;
        put_in--;
    }
    const float per_s = 2 * SIM_HZ;
    printf(
        "drawn at %.2f s, at most %.3f m beside at %.2f s; put in from %.2f s, %.3f m at %.2f s\n",
        (double)((float)drawn / per_s), (double)seen[worst].beside_m,
        (double)((float)worst / per_s), (double)((float)put_in / per_s),
        (double)seen[worst_end].beside_m, (double)((float)worst_end / per_s));
    CHECK(drawn < count && put_in < count - SIM_HZ);
    CHECK(seen[worst].beside_m < BESIDE_M);
    CHECK(seen[worst_end].beside_m < BESIDE_M);
    scene_shutdown(&scene);
}
