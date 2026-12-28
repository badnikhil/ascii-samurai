#include "look_swim.h"

#include "hero_hat.h"
#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

#define WADES_M 0.48f /* in the pond of a garden, under its rim */
#define FIELD_REACHES_M 5.0f /* from its middle */
#define WAKE_PUSH 0.15f /* in one step, for each m/s she goes through the water */
#define DROPS_MOST 120
#define DROP_MPS 3.1f /* the fastest go up half a metre */
#define SHEET_PER_M 1.2f /* a longer thing throws up so much more */
#define SHEET_FASTER 1.7f
#define DROP_SALT 0x5b1au
#define RUNS_OFF 170 /* drops at once, when she has just come out */
#define BEFORE_CLOTH_M 0.05f
#define RUNS_OFF_FADES_S 1.9f
#define RUNS_OFF_EVERY_S 0.62f
#define HAT_DRIPS 34     /* places on the rim, in a downpour */
#define DRIP_HANGS 0.45f /* of its time, before a drop falls */
#define SCABBARD_M 0.73f /* as SHEATH_M in hero_katana.c */

static const Vec2 DRIP_EVERY_S = { 0.55f, 1.3f }; /* from the quickest place to the slowest */

static const float MARK_PUSH[] = {
    [SWIM_STEP] = 0, [SWIM_PLUNGE] = 2.0f, [SWIM_PULL] = 1.3f, [SWIM_KICK] = 3.2f,
    [SWIM_OUT] = 1.0f, [SWIM_THING] = 9.0f, [SWIM_HISS] = 0
};
#define THING_SPLITS_M 0.4f /* rings along the line on which it falls in */
/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char DROP_SIGNS[] = "o'*.";

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick);
static void add_splash(LookScene *look, const SwimMark *mark, uint32_t seed);
static void add_running_off(LookScene *look, const Sim *sim);
static void add_drips(LookScene *look, const Sim *sim);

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
    look_rings_wake(rings, vec2_add((Vec2){ neck.x, neck.y }, vec2_scale(ahead, 0.05f)), ahead, 0.20f,
                    push);
    for (int32_t i = 0; i < SWIM_MARKS && i < swim->marked; i++) {
        const SwimMark *mark = &swim->marks[i];
        if (mark->age_s <= 1.5f * SIM_DT_S) {
            look_rings_drop(rings, (Vec2){ mark->at.x, mark->at.y }, 0.16f,
                            MARK_PUSH[mark->kind] * mark->hard * there);
        }
    }
}

/* what falls in, wherever she is: the field of rings goes there until they have run out */
void look_swim_rings_of_things(LookRings *rings, const Sim *sim) {
    const HeroSwim *swim = &sim->swim;
    for (int32_t i = 0; i < SWIM_MARKS && i < swim->marked; i++) {
        const SwimMark *mark = &swim->marks[i];
        if (mark->kind != SWIM_THING || mark->age_s >= SWIM_MARK_LASTS_S) {
            continue;
        }
        const Vec2 at = { mark->at.x, mark->at.y };
        if (vec2_len(vec2_sub(at, rings->centre)) > FIELD_REACHES_M) {
            rings->centre = at;
        }
        const int32_t parts = 1 + (int32_t)(2 * vec2_len(mark->half_m) / THING_SPLITS_M);
        for (int32_t k = 0; k < parts && mark->age_s <= 1.5f * SIM_DT_S; k++) {
            const float share = (2 * (float)k + 1) / (float)parts - 1;
            look_rings_drop(rings, vec2_add(at, vec2_scale(mark->half_m, share)),
                            0.12f + 0.06f * mark->hard, MARK_PUSH[SWIM_THING] * mark->hard);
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
    add_drips(look, sim);
}

static void add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick) {
    const Vec3 along = vec3_norm(vel), to_eye = vec3_sub(look->camera.eye, pos);
    /* so far away that it would be less than a sign it is drawn larger */
    const float half_m = fmaxf(size_m, 0.26f * letter_height(look));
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
    const float much = mark->kind == SWIM_PULL     ? 0.35f
                       : mark->kind == SWIM_PLUNGE ? 1.4f
                       : mark->kind == SWIM_THING  ? 3.5f
                                                   : 1;
    const float highest = sqrtf(fmaxf(mark->hard, 1));
    if (t < 0 || t > 2 * DROP_MPS * highest / GRAVITY_MPS2 || mark->kind == SWIM_HISS) {
        return;
    }
    const float half_m = vec2_len(mark->half_m);
    const int32_t count = (int32_t)(DROPS_MOST * mark->hard * much * fewer(look) *
                                    (1 + SHEET_PER_M * 2 * half_m));
    const float round_m = mark->kind == SWIM_STEP     ? 0.07f
                          : mark->kind == SWIM_PLUNGE ? 0.30f
                                                      : 0.20f;
    for (int32_t i = 0; i < count; i++) {
        const float turn = TAU_F * hash_unit(i, 1, seed), any = hash_unit(i, 2, seed);
        const float up_mps = DROP_MPS * sqrtf(mark->hard) * lerpf(0.35f, 1, any);
        const float out_mps = lerpf(0.2f, 0.9f, hash_unit(i, 3, seed)) * sqrtf(mark->hard);
        Vec2 out = { cosf(turn), sinf(turn) }, from = { mark->at.x, mark->at.y };
        if (half_m > 0) { /* off to both sides of a trunk, in a sheet */
            const float share = 2 * hash_unit(i, 5, seed) - 1;
            const Vec2 aside = { -mark->half_m.y / half_m, mark->half_m.x / half_m };
            from = vec2_add(from, vec2_scale(mark->half_m, share));
            out = vec2_scale(vec2_add(vec2_scale(out, 0.35f),
                                      vec2_scale(aside, i % 2 ? 1.0f : -1.0f)), SHEET_FASTER);
        }
        const Vec3 vel = { out_mps * out.x + mark->flow_mps.x, out_mps * out.y + mark->flow_mps.y,
                           up_mps - GRAVITY_MPS2 * t };
        const Vec3 pos = { from.x + round_m * out.x + vel.x * t,
                           from.y + round_m * out.y + vel.y * t,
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
        if (over_m < swim->wet_m && at.z > floor_m) {
            add_drop(look, at, vel, 0.007f, (uint32_t)i);
        }
    }
}

/* One drop after the other gathers at a place, hangs there and falls. nth: a number of the place */
static void drip(LookScene *look, const Sim *sim, Vec3 at, int32_t nth) {
    const float every_s = lerpf(DRIP_EVERY_S.x, DRIP_EVERY_S.y, hash_unit(nth, 7, DROP_SALT));
    const float now_s = (float)fmod(sim_time_s(sim) - (double)look->back_s, 600);
    const float turn = now_s / every_s + hash_unit(nth, 6, DROP_SALT), part = turn - floorf(turn);
    const float t = fmaxf(part - DRIP_HANGS, 0) * every_s, grown = fminf(part / DRIP_HANGS, 1);
    at.z -= 0.5f * GRAVITY_MPS2 * t * t;
    if (at.z > look->her.z) {
        const Vec3 vel = { 0.02f, 0, -0.1f - GRAVITY_MPS2 * t };
        add_drop(look, at, vel, lerpf(0.003f, 0.009f, grown), (uint32_t)nth);
    }
}

/* The heavier the rain, the more places on her let drops go; when it is over fewer and fewer do. */
static void add_drips(LookScene *look, const Sim *sim) {
    const Wetness *wet = &look->wetness;
    const float rains = fminf(rain_rate_at(&sim->rain, (Vec2){ look->her.x, look->her.y }) / 12, 1);
    const float from_hat = wet->hers.hard * lerpf(0.3f, 1, rains);
    const float from_cloth = wet->hers.soft * wet->hers.soft * lerpf(0.3f, 1, rains);
    if (!look->has_her || (look->tricks_off & LOOK_WET)) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    int32_t nth = 0;
    if (look->hat.w > 0) {
        const Vec3 up = look->hat_up, apex = { look->hat.x, look->hat.y, look->hat.z };
        const Vec3 rim = vec3_add(look->origin, vec3_sub(apex, vec3_scale(up, HAT_DEEP_M)));
        const Vec3 aside = vec3_norm(vec3_cross(up, (Vec3){ 0, 1, 0 }));
        const Vec3 ahead = vec3_cross(up, aside);
        for (; nth < (int32_t)(HAT_DRIPS * from_hat); nth++) {
            const float turn = TAU_F * hash_unit(nth, 5, DROP_SALT);
            drip(look, sim, vec3_add(rim, vec3_add(vec3_scale(aside, HAT_RADIUS_M * cosf(turn)),
                                                   vec3_scale(ahead, HAT_RADIUS_M * sinf(turn)))),
                 nth);
        }
    }
    /* the lowest row of each cloth: corners of the sleeves, the hem, the ends of sash and scarf */
    const Cloth *cloth = &sim->outfit.cloth;
    for (int32_t i = OUTFIT_TAIL; i < OUTFIT_COUNT; i++) {
        const ClothPiece *piece = &cloth->pieces[i];
        for (int32_t col = 0; col < piece->cols; col++) {
            const int32_t node = piece->first + (piece->rows - 1) * piece->cols + col;
            if (hash_unit(node, 8, DROP_SALT) < from_cloth) {
                drip(look, sim, hero_cloth_at(&sim->outfit, node, alpha), HAT_DRIPS + node);
            }
        }
    }
    const Sheath sheath = hero_sheath_at(&sim->sword, alpha);
    if (from_hat > 0.2f) {
        drip(look, sim, vec3_add(sheath.mouth, vec3_scale(sheath.to_tip, SCABBARD_M)), 5);
    }
}

float look_swim_in_pond_m(const Sim *sim, Vec3 her) {
    const KoiPond *pond = &sim->koi.pond;
    if (sim->koi.count == 0) {
        return 0;
    }
    const float on_bridge = smoothf(0.1f, 0.3f, her.z - pond->surface_m);
    return WADES_M * (1 - on_bridge) *
           (1 - smoothf(0.62f, 1, koi_shore(pond, (Vec2){ her.x, her.y })));
}
