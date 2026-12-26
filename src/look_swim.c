#include "look_swim.h"

#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

#define RING_FROM_M 0.12f
#define RING_MPS 0.55f /* of waves a hand long: sqrt(g L / 2 pi) */
#define RING_FADES_S 1.0f
#define DROPS_MOST 46
#define DROP_MPS 3.1f /* the fastest go up half a metre */
#define DROP_SALT 0x5b1au
#define RUNS_OFF 56 /* drops at once, when she has just come out */
#define RUNS_OFF_FADES_S 1.9f
#define RUNS_OFF_EVERY_S 0.62f

/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char DROP_SIGNS[] = "o'*.";

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick);
static void add_splash(LookScene *look, const SwimMark *mark, uint32_t seed);
static void add_running_off(LookScene *look, const Sim *sim);

void look_swim_rings(LookScene *look, const Sim *sim) {
    const HeroSwim *swim = &sim->swim;
    look->swims = look->has_her ? swim->share : 0;
    for (int32_t i = 0; i < SWIM_MARKS; i++) {
        const SwimMark *mark = &swim->marks[i];
        const float age_s = fmaxf(mark->age_s - look->back_s, 0);
        const float left = 1 - age_s / SWIM_MARK_LASTS_S;
        look->rings[i] = (Vec4){ 0, 0, 0, 0 };
        if (look->has_her && i < swim->marked && left > 0) {
            look->rings[i] =
                (Vec4){ mark->at.x + mark->flow_mps.x * age_s - look->origin.x,
                        mark->at.y + mark->flow_mps.y * age_s - look->origin.y,
                        RING_FROM_M + RING_MPS * age_s,
                        fminf(1.6f * mark->hard, 1) * expf(-age_s / RING_FADES_S) * left };
        }
    }
}

void look_swim_drops(LookScene *look, const Sim *sim) {
    if (!look->has_her) {
        return;
    }
    const HeroSwim *swim = &sim->swim;
    const int32_t first = swim->marked > SWIM_MARKS ? swim->marked - SWIM_MARKS : 0;
    for (int32_t nth = first; nth < swim->marked; nth++) {
        add_splash(look, &swim->marks[nth % SWIM_MARKS], hash2_u32(nth, 0, DROP_SALT));
    }
    add_running_off(look, sim);
}

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick) {
    const Vec3 along = vec3_norm(vel), to_eye = vec3_sub(look->camera.eye, pos);
    /* so far away that it would be less than a sign it is drawn larger */
    const float half_m = fmaxf(size_m, 0.16f * letter_height(look));
    add_letter(look, (BlowLetter){ .pos = pos,
                                   .along = vec3_scale(along, 1.2f * half_m),
                                   .over = vec3_scale(vec3_norm(vec3_cross(to_eye, along)), half_m),
                                   .light = 1,
                                   .white = BLOW_DROP,
                                   .glyph = sign_of(DROP_SIGNS, pick) });
}

/* a kick throws them back and up, a pull hardly any; whoever plunges in stands in a crown */
static void add_splash(LookScene *look, const SwimMark *mark, uint32_t seed) {
    const float t = mark->age_s - look->back_s;
    const float much = mark->kind == SWIM_PULL ? 0.35f : mark->kind == SWIM_PLUNGE ? 1.4f : 1;
    if (t < 0 || t > 2 * DROP_MPS / GRAVITY_MPS2) {
        return;
    }
    const float round_m = mark->kind == SWIM_STEP ? 0.07f : mark->kind == SWIM_PLUNGE ? 0.30f : 0.20f;
    for (int32_t i = 0; i < (int32_t)(DROPS_MOST * mark->hard * much); i++) {
        const float turn = TAU_F * hash_unit(i, 1, seed), any = hash_unit(i, 2, seed);
        const float up_mps = DROP_MPS * sqrtf(mark->hard) * lerpf(0.35f, 1, any);
        const float out_mps = lerpf(0.2f, 0.9f, hash_unit(i, 3, seed)) * sqrtf(mark->hard);
        const Vec2 out = { cosf(turn), sinf(turn) };
        const Vec3 vel = { out_mps * out.x + mark->flow_mps.x, out_mps * out.y + mark->flow_mps.y,
                           up_mps - GRAVITY_MPS2 * t };
        const Vec3 pos = { mark->at.x + round_m * out.x + vel.x * t,
                           mark->at.y + round_m * out.y + vel.y * t,
                           mark->at.z + up_mps * t - 0.5f * GRAVITY_MPS2 * t * t };
        if (pos.z >= mark->at.z) {
            add_drop(look, pos, vel, lerpf(0.006f, 0.015f, hash_unit(i, 4, seed)), (uint32_t)i);
        }
    }
}

/* From the lower ends of her sleeves, hair and hakama, and less and less. Each place lets one go
 * after the other. */
static void add_running_off(LookScene *look, const Sim *sim) {
    const HeroSwim *swim = &sim->swim;
    const Cloth *cloth = &sim->outfit.cloth;
    if (swim->wet_m <= 0 || swim->share >= 1) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    const float now_s = (float)fmod(sim_time_s(sim) - (double)look->back_s, 600);
    const float left = expf(-fmaxf(swim->dry_s - look->back_s, 0) / RUNS_OFF_FADES_S);
    const float floor_m = fmaxf(swim->water.level_m, look->her.z);
    for (int32_t i = 0; i < (int32_t)(RUNS_OFF * left); i++) {
        const float turn = now_s / RUNS_OFF_EVERY_S + hash_unit(i, 1, DROP_SALT);
        const int32_t round = (int32_t)floorf(turn);
        const float t = (turn - (float)round) * RUNS_OFF_EVERY_S;
        const int32_t node =
            (int32_t)(hash_unit(i, 2 + round, DROP_SALT) * (float)(cloth->node_count - 1));
        Vec3 at = hero_cloth_at(&sim->outfit, node, alpha);
        const float over_m = at.z - look->her.z;
        const Vec3 vel = { 0.02f, 0, -GRAVITY_MPS2 * t };
        at.z -= 0.5f * GRAVITY_MPS2 * t * t;
        if (over_m < swim->wet_m && at.z > floor_m) {
            add_drop(look, at, vel, 0.007f, (uint32_t)i);
        }
    }
}
