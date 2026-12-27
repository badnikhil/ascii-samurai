#include "look_swim.h"

#include "hero_hat.h"
#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

#define WAKE_PUSH 0.15f /* in one step, for each m/s she goes through the water */
#define DROPS_MOST 120
#define DROP_MPS 3.1f /* the fastest go up half a metre */
#define DROP_SALT 0x5b1au
#define RUNS_OFF 170 /* drops at once, when she has just come out */
#define BEFORE_CLOTH_M 0.05f
#define RUNS_OFF_FADES_S 1.9f
#define RUNS_OFF_EVERY_S 0.62f
#define RAIN_RUNS_OFF 0.30f /* of RUNS_OFF, when the rain has soaked her */
#define HAT_DROPS 26        /* places on the rim where water gathers */
#define HAT_DROP_EVERY_S 0.9f
#define HAT_DROP_HANGS 0.35f /* of that time, before it falls */

static const float MARK_PUSH[] = {
    [SWIM_STEP] = 0, [SWIM_PLUNGE] = 2.0f, [SWIM_PULL] = 1.3f, [SWIM_KICK] = 3.2f,
    [SWIM_OUT] = 1.0f
};
/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char DROP_SIGNS[] = "o'*.";

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick);
static void add_splash(LookScene *look, const SwimMark *mark, uint32_t seed);
static void add_running_off(LookScene *look, const Sim *sim);
static void add_off_hat(LookScene *look, const Sim *sim);

/* The shader puts none where the ground is trodden, and under deep water nobody sees that it is. */
void look_swim_clear_pool(LookLand *land, const RiverPool *pool, const Terrain *t) {
    for (int32_t post = 0; post < land->cols * land->rows && land->water; post++) {
        const Vec2 at = { (float)(post % land->cols), (float)(post / land->cols) };
        if (river_pool_deeper_m(pool, t, at) > 0) {
            land->water[post].way = -INT16_MAX / 2;
        }
    }
}

static float fewer(const LookScene *look) {
    return lerpf(0.3f, 1, look->quality.of[QUALITY_SMALL]);
}

/* Her shoulders push the water up before them and leave a hollow behind: that is her wake. A stroke
 * is one push more. */
void look_swim_rings(LookRings *rings, const Sim *sim) {
    const HeroSwim *swim = &sim->swim;
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    const Vec2 through = vec2_sub((Vec2){ hero->vel.x, hero->vel.y }, swim->water.flow_mps);
    const Vec2 ahead = { cosf(sim->hero.heading_rad), sinf(sim->hero.heading_rad) };
    const Vec3 neck = sim->gait.body.joint[JOINT_NECK];
    const float there = 1 - sim->hero_gone, push = WAKE_PUSH * vec2_len(through) * there;
    look_rings_drop(rings, vec2_add((Vec2){ neck.x, neck.y }, vec2_scale(ahead, 0.25f)), 0.20f,
                    push);
    look_rings_drop(rings, (Vec2){ hero->pos.x, hero->pos.y }, 0.20f, -push);
    for (int32_t i = 0; i < SWIM_MARKS && i < swim->marked; i++) {
        const SwimMark *mark = &swim->marks[i];
        if (mark->age_s <= 1.5f * SIM_DT_S) {
            look_rings_drop(rings, (Vec2){ mark->at.x, mark->at.y }, 0.16f,
                            MARK_PUSH[mark->kind] * mark->hard * there);
        }
    }
}

void look_swim_drops(LookScene *look, const Sim *sim) {
    if (!look->has_her || sim->hero_gone > 0) {
        return;
    }
    const HeroSwim *swim = &sim->swim;
    const int32_t first = swim->marked > SWIM_MARKS ? swim->marked - SWIM_MARKS : 0;
    for (int32_t nth = first; nth < swim->marked; nth++) {
        add_splash(look, &swim->marks[nth % SWIM_MARKS], hash2_u32(nth, 0, DROP_SALT));
    }
    add_running_off(look, sim);
    add_off_hat(look, sim);
}

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick) {
    const Vec3 along = vec3_norm(vel), to_eye = vec3_sub(look->camera.eye, pos);
    /* so far away that it would be less than a sign it is drawn larger */
    const float half_m = fmaxf(size_m, 0.34f * letter_height(look));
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
    const float round_m = mark->kind == SWIM_STEP     ? 0.07f
                          : mark->kind == SWIM_PLUNGE ? 0.30f
                                                      : 0.20f;
    for (int32_t i = 0; i < (int32_t)(DROPS_MOST * mark->hard * much * fewer(look)); i++) {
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

/* From the lower ends of her sleeves, hair and hakama: after a swim less and less, in rain as long
 * as she is soaked. Each place lets one go after the other. */
static void add_running_off(LookScene *look, const Sim *sim) {
    const HeroSwim *swim = &sim->swim;
    const Cloth *cloth = &sim->outfit.cloth;
    const bool drips = !(look->tricks_off & LOOK_WET);
    const float rained = drips ? RAIN_RUNS_OFF * powf(look->wetness.hers.soft, 4) : 0;
    if (swim->share >= 1) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    const float now_s = (float)fmod(sim_time_s(sim) - (double)look->back_s, 600);
    const float waded = expf(-fmaxf(swim->dry_s - look->back_s, 0) / RUNS_OFF_FADES_S);
    const float left = fmaxf(swim->wet_m > 0 ? waded : 0, rained);
    const float floor_m = fmaxf(swim->water.level_m, look->her.z);
    for (int32_t i = 0; i < (int32_t)(RUNS_OFF * left * fewer(look)); i++) {
        const float turn = now_s / RUNS_OFF_EVERY_S + hash_unit(i, 1, DROP_SALT);
        const int32_t round = (int32_t)floorf(turn);
        const float t = (turn - (float)round) * RUNS_OFF_EVERY_S;
        const int32_t node =
            (int32_t)(hash_unit(i, 2 + round, DROP_SALT) * (float)(cloth->node_count - 1));
        Vec3 at = hero_cloth_at(&sim->outfit, node, alpha);
        const float over_m = at.z - look->her.z;
        const Vec3 vel = { 0.02f, 0, -GRAVITY_MPS2 * t };
        /* on the side one sees: the nodes lie within the cloth */
        at = vec3_sub(at, vec3_scale(look->camera.fwd, BEFORE_CLOTH_M));
        at.z -= 0.5f * GRAVITY_MPS2 * t * t;
        if ((over_m < swim->wet_m || rained > 0) && at.z > floor_m) {
            add_drop(look, at, vel, 0.007f, (uint32_t)i);
        }
    }
}

/* Water runs down her hat and hangs from its rim in drops until they fall. */
static void add_off_hat(LookScene *look, const Sim *sim) {
    if (look->hat.w <= 0 || (look->tricks_off & LOOK_WET)) {
        return;
    }
    const float now_s = (float)fmod(sim_time_s(sim) - (double)look->back_s, 600);
    const Vec3 up = look->hat_up, apex = { look->hat.x, look->hat.y, look->hat.z };
    const Vec3 middle = vec3_add(look->origin, vec3_sub(apex, vec3_scale(up, HAT_DEEP_M)));
    const Vec3 aside = vec3_norm(vec3_cross(up, (Vec3){ 0, 1, 0 })), ahead = vec3_cross(up, aside);
    for (int32_t i = 0; i < (int32_t)(HAT_DROPS * look->wetness.hers.hard); i++) {
        const float turn = TAU_F * ((float)i + hash_unit(i, 5, DROP_SALT)) / HAT_DROPS;
        const float round = now_s / HAT_DROP_EVERY_S + hash_unit(i, 6, DROP_SALT);
        const float t = fmaxf(round - floorf(round) - HAT_DROP_HANGS, 0) * HAT_DROP_EVERY_S;
        Vec3 at = vec3_add(middle, vec3_add(vec3_scale(aside, HAT_RADIUS_M * cosf(turn)),
                                            vec3_scale(ahead, HAT_RADIUS_M * sinf(turn))));
        at.z -= 0.5f * GRAVITY_MPS2 * t * t;
        if (at.z > look->her.z) {
            add_drop(look, at, (Vec3){ 0.02f, 0, -0.1f - GRAVITY_MPS2 * t }, 0.008f, (uint32_t)i);
        }
    }
}
