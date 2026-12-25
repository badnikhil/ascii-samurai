/* How her fight ends, on the ground of the scene: one cut goes through all three, they fall
 * together when her sword is home, and of what is drawn of her nothing jumps. */
#include <stdio.h>

#include "check.h"
#include "clock.h"
#include "hearing.h"
#include "hero_drape.h"
#include "hero_mesh.h"
#include "scene.h"

#define LONGEST_S 60
#define FALLS_FOR_S 2.0f
#define CUTS_WITHIN_M 0.22f /* of the middle of his trunk */
#define JUMPS_M 0.034f      /* against how it went on in the step before */
#define JUMPS_FLYING_M 0.085f
#define OFF_HILT_M 0.045f
#define OFF_BLADE_M 0.020f /* her left palm, as she wipes and as she holds the sheath */
#define GRIP_M 0.055f      /* behind the guard */
#define LIES_BELOW_M 0.35f
#define SKIRT_COLS 12
#define SKIRT_ROWS 5
#define HEM_UNDER_HIPS_M 0.55f
#define FEET_OFF_GROUND_M 0.6f
#define TRUNK_LOW 0.6f /* its rise, of its length */
#define FROZEN_M 1e-6f
#define SILENT_STEPS 30    /* between the slide of her blade and its last push */
#define TAIL_UNDER_M 0.15f /* over the middle of her head */
#define ALMOST_SILENT 0.75f
#define PRESSES_BELOW_HZ 60.0f /* so deep and so long is only her power: it is over */
#define PRESSES_FROM_S 0.35f

static Scene scene;
static Hearing hearing;

typedef struct {
    float cut_m[BANDIT_KINDS], jumps_m, flying_m, off_hilt_m, off_blade_m, waist_m, hem_m, flies_m,
        moves_m, tail_m;
    int32_t struck_at, silent_steps;
    int32_t fell_at[BANDIT_KINDS], home_at, struck_at_home;
    bool loud, presses, holds, over;
} Seen;

static const Fighter *man(int32_t kind) {
    return &scene.sim.duel.fight.all[scene.sim.duel.tale.of[kind]];
}

static Vec3 palm(const Vec3 joint[], int32_t side) {
    return vec3_lerp(joint[JOINT_WRIST + side], joint[JOINT_HAND + side], 0.5f);
}

static float blade_to_trunk_m(const Fighter *she, const Fighter *him) {
    const Vec3 *j = him->body.joint, hilt = she->sword.pose.guard;
    const Vec3 tip = vec3_add(hilt, vec3_scale(she->sword.pose.axes.fwd, she->make.blade_m));
    float s, t;
    nearest_shares(hilt, tip, j[JOINT_PELVIS], j[JOINT_NECK], &s, &t);
    return vec3_len(
        vec3_sub(vec3_lerp(hilt, tip, s), vec3_lerp(j[JOINT_PELVIS], j[JOINT_NECK], t)));
}

static void look_at_her(Seen *seen, const Vec3 *before, const Vec3 *was, const Vec3 *now) {
    const FightTale *tale = &scene.sim.duel.tale;
    const Fighter *she = man(BANDIT_KINDS);
    float *jumps_m = tale->beat == BEAT_LEAP ? &seen->flying_m : &seen->jumps_m;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const Vec3 goes = vec3_sub(now[i], was[i]), went = vec3_sub(was[i], before[i]);
        *jumps_m = fmaxf(*jumps_m, vec3_len(vec3_sub(goes, went)));
    }
    const Vec3 hilt = vec3_sub(she->sword.pose.guard, vec3_scale(she->sword.pose.axes.fwd, GRIP_M));
    seen->off_hilt_m = fmaxf(seen->off_hilt_m, vec3_len(vec3_sub(palm(now, SIDE_RIGHT), hilt)));
    if (she->wish.left_goes >= 1) {
        const float off_m = vec3_len(vec3_sub(palm(now, SIDE_LEFT), she->wish.left_at));
        seen->off_blade_m = fmaxf(seen->off_blade_m, off_m);
    }
}

/* the highest place of her hem, over her hips */
static float hem_m(void) {
    const Sim *sim = &scene.sim;
    const Cloth *cloth = &sim->outfit.cloth;
    const Vec3 *hem =
        &cloth->pos[cloth->pieces[OUTFIT_HAKAMA].first + SKIRT_COLS * (SKIRT_ROWS - 1)];
    float high_m = -INFINITY;
    for (int32_t i = 0; i < SKIRT_COLS; i++) {
        high_m = fmaxf(high_m, hem[i].z + sim->outfit.origin.z);
    }
    return high_m - sim->gait.body.joint[JOINT_PELVIS].z;
}

/* both feet, while her trunk lies forward */
static float flies_m(void) {
    const Skeleton *body = &scene.sim.gait.body;
    const Vec3 *j = body->joint, trunk = vec3_sub(j[JOINT_NECK], j[JOINT_PELVIS]);
    const float ground_m = terrain_height(&scene.sim.terrain, j[JOINT_PELVIS].x, j[JOINT_PELVIS].y);
    const float low_m = fminf(j[JOINT_BALL].z, j[JOINT_BALL + 1].z) - ground_m;
    return trunk.z < TRUNK_LOW * vec3_len(trunk) ? low_m : 0;
}

/* of all that is drawn of the three, against the step before */
static float moves_m(void) {
    float most_m = 0;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *him = man(kind);
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            const Vec3 went = vec3_sub(him->body.joint[i], him->body.prev[i]);
            most_m = fmaxf(most_m, vec3_len(went));
        }
        const Vec3 went = vec3_sub(katana_tip(&him->sword.pose), katana_tip(&him->sword.prev));
        most_m = fmaxf(most_m, vec3_len(went));
    }
    return most_m;
}

/* over the middle of her head */
static float tail_m(void) {
    const Sim *sim = &scene.sim;
    const Skeleton *body = &sim->gait.body;
    const ClothPiece *tail = &sim->outfit.cloth.pieces[OUTFIT_TAIL];
    float high_m = -INFINITY;
    for (int32_t i = 0; i < tail->rows; i++) {
        const Vec3 at = vec3_add(sim->outfit.cloth.pos[tail->first + i], sim->outfit.origin);
        high_m = fmaxf(high_m, vec3_dot(vec3_sub(at, body->joint[JOINT_HEAD]), body->head.up));
    }
    return high_m;
}

static void look_at_them(Seen *seen, int32_t step) {
    const FightTale *tale = &scene.sim.duel.tale;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *him = man(kind);
        if (tale->beat == BEAT_LEAP) {
            seen->cut_m[kind] = fminf(seen->cut_m[kind], blade_to_trunk_m(man(BANDIT_KINDS), him));
        }
        if (tale->beat > BEAT_LEAP && him->phase == PHASE_FALLS && !seen->fell_at[kind]) {
            seen->fell_at[kind] = step;
        }
        if (seen->over) {
            const Vec3 at = him->body.joint[JOINT_WAIST];
            seen->waist_m =
                fmaxf(seen->waist_m, at.z - terrain_height(&scene.sim.terrain, at.x, at.y));
        }
    }
}

static void listen(Seen *seen, int32_t step) {
    const FightTale *tale = &scene.sim.duel.tale;
    const HearingFrom from = { .sim = &scene.sim };
    static SoundStep heard;
    hearing_step(&hearing, &from, &heard);
    if (tale->beat >= BEAT_LANDED && tale->beat <= BEAT_SHEATHES) {
        seen->loud |= heard.hushed < ALMOST_SILENT;
    }
    if (tale->beat == BEAT_SHEATHES && heard.strike_count > 0) {
        seen->silent_steps = seen->struck_at && step - seen->struck_at > seen->silent_steps
                                 ? step - seen->struck_at
                                 : seen->silent_steps;
        seen->struck_at = step;
    }
    if (tale->beat == BEAT_ALL_FALL && !seen->home_at) {
        seen->home_at = step;
    }
    for (int32_t i = 0; i < heard.strike_count && seen->home_at; i++) {
        const SoundStrike *strike = &heard.strikes[i];
        seen->presses |= strike->tone_fade_s > PRESSES_FROM_S && strike->tone_hz < PRESSES_BELOW_HZ;
    }
    /* the guard meets the sheath in the last step before or in that one */
    seen->struck_at_home = seen->home_at ? seen->struck_at_home : heard.strike_count;
}

TEST(one_cut_and_at_the_click_all_three_fall) {
    const SceneConfig config = { scene_find("fight"), { .seed = 7 }, VIEW_WORLD, 16 };
    REQUIRE(scene_init(&scene, &config));
    hearing_init(&hearing, &scene.sim);
    Seen seen = { .cut_m = { 9, 9, 9 }, .hem_m = -1, .holds = true };
    static BodyPose drawn[3];
    const Input none = input_neutral();
    for (int32_t step = 0; step < LONGEST_S * SIM_HZ && !seen.over; step++) {
        scene_step(&scene, &none);
        const Sim *sim = &scene.sim;
        const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword,
                                 &sim->sit,  &sim->thrown, sim->hero_has_hat };
        drawn[step % 3] = hero_mesh_pose(&her, 1);
        listen(&seen, step);
        const FightTale *tale = &sim->duel.tale;
        seen.over = tale->beat == BEAT_ALL_FALL && tale->beat_s > FALLS_FOR_S;
        if (tale->beat >= BEAT_THEY_RISE) {
            look_at_her(&seen, drawn[(step + 1) % 3].joint, drawn[(step + 2) % 3].joint,
                        drawn[step % 3].joint);
            look_at_them(&seen, step);
            if (tale->beat > BEAT_LEAP && tale->beat < BEAT_ALL_FALL) {
                seen.moves_m = fmaxf(seen.moves_m, moves_m());
            }
            seen.tail_m = fmaxf(seen.tail_m, tail_m());
            seen.flies_m = fmaxf(seen.flies_m, tale->beat == BEAT_LEAP ? flies_m() : 0);
            seen.hem_m = fmaxf(seen.hem_m, tale->beat >= BEAT_SHEATHES ? hem_m() : -1);
            seen.holds &= sim->sword.channel[SWORD_RIGHT] == 1;
        }
    }
    printf("blade %.2f %.2f %.2f m from their trunks; she jumps %.3f m, flying %.3f; hand %.3f m "
           "off the hilt, the left %.3f off; they fall at %d %d %d, home at %d; lie %.2f m high\n",
           (double)seen.cut_m[0], (double)seen.cut_m[1], (double)seen.cut_m[2],
           (double)seen.jumps_m, (double)seen.flying_m, (double)seen.off_hilt_m,
           (double)seen.off_blade_m, seen.fell_at[0], seen.fell_at[1], seen.fell_at[2],
           seen.home_at, (double)seen.waist_m);
    CHECK(seen.over && !seen.loud && !seen.presses && seen.struck_at_home > 0);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        CHECK(seen.cut_m[kind] < CUTS_WITHIN_M);
        CHECK(seen.fell_at[kind] >= seen.home_at && seen.fell_at[kind] <= seen.home_at + 1);
    }
    CHECK(seen.jumps_m < JUMPS_M && seen.flying_m < JUMPS_FLYING_M);
    CHECK(seen.off_hilt_m < OFF_HILT_M && seen.off_blade_m < OFF_BLADE_M);
    CHECK(seen.waist_m < LIES_BELOW_M);
    printf("she flies %.2f m high; her hem hangs %.2f m under her hips\n", (double)seen.flies_m,
           -(double)seen.hem_m);
    printf("they move %.4f m, her tail stands %.2f m high; %d steps of silence\n",
           (double)seen.moves_m, (double)seen.tail_m, seen.silent_steps);
    CHECK(seen.moves_m < FROZEN_M && seen.tail_m < TAIL_UNDER_M &&
          seen.silent_steps > SILENT_STEPS);
    CHECK(seen.flies_m > FEET_OFF_GROUND_M && seen.hem_m < -HEM_UNDER_HIPS_M && seen.holds);
    scene_shutdown(&scene);
}
