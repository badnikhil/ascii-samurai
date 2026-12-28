#include <math.h>
#include <string.h>

#include "leaves_parts.h"

/* What moves the air besides the wind. How strong: by eye, so that leaves part before her and
 * close behind her in rolls, as they do behind whoever runs. */
#define STIRS_FROM_MPS 0.6f
#define DRAGS 0.50f        /* the air at her legs goes with this share of her speed */
#define PARTS 0.35f        /* and to the sides with this */
#define ROLL_EVERY_M 0.42f /* behind her: one to the left, one to the right */
#define ROLL_FROM_MPS 1.8f /* a walk leaves none that would lift a leaf */
#define BLADE_FROM_MPS 5.0f
#define BLADE_DRAGS 0.30f
#define BLADE_MOST_MPS 6.0f
/* The air a hard cut has set going runs on when the blade is by, down to the ground: taste. Real
 * steel is too narrow to stir what lies a metre under it. */
#define CUT_FROM_MPS 13.0f
#define CUT_RUNS_MPS 5.0f
#define FLASH_WHIRLS 8
#define FLASH_DRAGS_MPS 3.5f
/* a whirl of the gusts: it begins where leaves lie */
#define WHIRL_FROM_MPS 5.0f
#define WHIRL_PER_S 0.3f /* at WHIRL_FROM_MPS, more by the cube, but no more than ... */
#define WHIRLS_MOST_PER_S 0.9f
#define GUST_OVER_MEAN 1.1f /* a steady wind makes none */
#define GUST_WHIRLS_MAX 5
#define SHOCK_LIFTS 0.35f
#define UP_AND_DOWN 0.45f /* gusts upwards against those along: some half, near the ground */
#define UP_FULL_M 3.0f
#define TWIN_X_M 31.0f    /* from there the up and down is read */
#define TWIN_Y_M (-23.0f)

static void begin_whirls(Leaves *leaves, const Sim *sim);
static void follow_her_flash(Leaves *leaves, const FlashStep *flash);

void leaf_whirl_add(Leaves *leaves, const LeafWhirl *whirl) {
    if (leaves->whirl_count < LEAF_WHIRLS_MAX) {
        leaves->whirls[leaves->whirl_count++] = *whirl;
    }
}

void leaf_whirls_step(Leaves *leaves, const Sim *sim) {
    for (int32_t i = leaves->whirl_count - 1; i >= 0; i--) {
        LeafWhirl *whirl = &leaves->whirls[i];
        whirl->age_s += SIM_DT_S;
        whirl->at.x += whirl->goes_mps.x * SIM_DT_S;
        whirl->at.y += whirl->goes_mps.y * SIM_DT_S;
        if (whirl->age_s >= whirl->lasts_s) {
            *whirl = leaves->whirls[--leaves->whirl_count];
        }
    }
    begin_whirls(leaves, sim);
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    if (flash_is_now(&sim->flash)) {
        follow_her_flash(leaves, &sim->flash);
    }
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const float mps = vec2_len((Vec2){ her->vel.x, her->vel.y });
    if (mps > STIRS_FROM_MPS) { /* these last for one step: she brings the next */
        leaf_whirl_add(leaves, &(LeafWhirl){ .at = her->pos,
                                             .goes_mps = vec3_scale(her->vel, DRAGS),
                                             .wide_m = 0.28f,
                                             .high_m = 1.7f,
                                             .lifts_mps = 0.30f * mps,
                                             .spreads_mps = PARTS * mps,
                                             .lasts_s = 0.9f * SIM_DT_S,
                                             .is_hers = true });
    }
    leaves->ran_m += mps > ROLL_FROM_MPS && her->grounded ? mps * SIM_DT_S : 0;
    if (leaves->ran_m > ROLL_EVERY_M) {
        leaves->ran_m = 0;
        const float side = leaf_chance(leaves) < 0.5f ? -1.0f : 1.0f;
        const Vec2 way = vec2_norm((Vec2){ her->vel.x, her->vel.y });
        const float turns = lerpf(0.45f, 0.75f, leaf_chance(leaves)) * mps;
        leaf_whirl_add(leaves,
                       &(LeafWhirl){ .at = { her->pos.x - 0.35f * way.x - side * 0.2f * way.y,
                                             her->pos.y - 0.35f * way.y + side * 0.2f * way.x,
                                             her->pos.z },
                                     .goes_mps = vec3_scale(her->vel, 0.28f),
                                     .wide_m = lerpf(0.45f, 0.75f, leaf_chance(leaves)),
                                     /* one height for all, and they hang there as a flat sheet */
                                     .high_m = lerpf(0.9f, 3.2f, leaf_chance(leaves)),
                                     .turns_mps = side * turns,
                                     .lifts_mps = 0.85f * mps,
                                     .lasts_s = lerpf(1.1f, 1.8f, leaf_chance(leaves)),
                                     .is_hers = true });
    }
    const SwordSweep *sweep = &sim->sword.sweep;
    if (sweep->tip_mps > BLADE_FROM_MPS) {
        const Vec3 mps3 = vec3_scale(vec3_sub(sweep->tip, sweep->prev_tip),
                                     BLADE_DRAGS / SIM_DT_S);
        const float fast = vec3_len(mps3);
        const Vec3 at = vec3_lerp(sweep->base, sweep->tip, 0.75f);
        leaf_whirl_add(leaves,
                       &(LeafWhirl){ .at = { at.x, at.y, at.z - 0.6f },
                                     .goes_mps = vec3_scale(mps3, fminf(BLADE_MOST_MPS / fast, 1)),
                                     .wide_m = 0.45f,
                                     .high_m = 1.4f,
                                     .lifts_mps = 0.25f * fminf(fast, BLADE_MOST_MPS),
                                     .lasts_s = 0.9f * SIM_DT_S,
                                     .is_hers = true });
    }
    if (sweep->tip_mps > CUT_FROM_MPS && leaves->step % 2 == 0) {
        const Vec3 at = vec3_lerp(sweep->base, sweep->tip, 0.8f);
        const Vec3 goes = vec3_sub(sweep->tip, sweep->prev_tip);
        const Vec2 way = vec2_norm((Vec2){ goes.x, goes.y });
        leaf_whirl_add(leaves, &(LeafWhirl){ .at = { at.x, at.y, her->pos.z },
                                             .goes_mps = { CUT_RUNS_MPS * way.x,
                                                           CUT_RUNS_MPS * way.y, 0 },
                                             .wide_m = 0.50f,
                                             .high_m = 1.8f,
                                             .lifts_mps = 3.4f,
                                             .lasts_s = 0.55f,
                                             .is_hers = true });
    }
}

/* the air falls in behind her: whirls all along her way that rise and run after her */
static void follow_her_flash(Leaves *leaves, const FlashStep *flash) {
    const Vec3 way = vec3_sub(flash->to, flash->from);
    const float per_m = 1 / fmaxf(vec3_len(way), 0.1f);
    for (int32_t i = 0; i < FLASH_WHIRLS; i++) {
        const float share = ((float)i + 0.5f) / FLASH_WHIRLS;
        leaf_whirl_add(leaves, &(LeafWhirl){ .at = vec3_lerp(flash->from, flash->to, share),
                                             .goes_mps = vec3_scale(way, FLASH_DRAGS_MPS * per_m),
                                             .wide_m = 0.9f,
                                             .high_m = 2.2f,
                                             .turns_mps = i % 2 == 0 ? 4 : -4,
                                             .lifts_mps = 5.5f,
                                             .spreads_mps = 1.5f,
                                             .lasts_s = 0.7f,
                                             .is_hers = true });
    }
}

/* A gust breaks into whirls where something stands or lies in its way; here where leaves lie, for
 * elsewhere nobody would see one. */
static void begin_whirls(Leaves *leaves, const Sim *sim) {
    if (leaves->lying_count == 0) {
        return;
    }
    const int32_t nth = (int32_t)(leaf_chance(leaves) * (float)leaves->lying_count);
    const Vec3 at = leaves->lying[nth < leaves->lying_count ? nth : 0].at;
    const Vec2 wind = wind_at_ref(&sim->wind, at.x, at.y);
    const float mps = vec2_len(wind), hard = mps / WHIRL_FROM_MPS;
    const float per_s = fminf(WHIRL_PER_S * hard * hard * hard, WHIRLS_MOST_PER_S);
    if (hard < 1 || mps < GUST_OVER_MEAN * vec2_len(sim->wind.mean_mps) ||
        leaves->whirl_count > GUST_WHIRLS_MAX || leaf_chance(leaves) > per_s * SIM_DT_S) {
        return;
    }
    const float strong = fminf(hard, 1.7f);
    const LeafWhirl whirl = {
        .at = at,
        .goes_mps = { 0.28f * wind.x, 0.28f * wind.y, 0 },
        .wide_m = lerpf(0.4f, 0.9f, leaf_chance(leaves)),
        .high_m = lerpf(1.6f, 3.0f, leaf_chance(leaves)),
        .turns_mps = (leaf_chance(leaves) < 0.5f ? -1.9f : 1.9f) * strong,
        .lifts_mps = 1.5f * strong,
        .spreads_mps = -0.15f * strong,
        .lasts_s = lerpf(1.8f, 3.6f, leaf_chance(leaves)),
    };
    leaf_whirl_add(leaves, &whirl);
}

/* Round a core that turns as a whole the air goes slower with the distance (Rankine). */
Vec3 leaf_whirl_mps(const LeafWhirl *whirl, Vec3 at) {
    const Vec2 off = { at.x - whirl->at.x, at.y - whirl->at.y };
    const float r2 = vec2_dot(off, off) / (whirl->wide_m * whirl->wide_m);
    const float up = (at.z - whirl->at.z) / whirl->high_m;
    if (r2 > 4 || up < -0.2f || up > 1) {
        return (Vec3){ 0, 0, 0 };
    }
    const float r = sqrtf(r2), life = whirl->age_s / whirl->lasts_s;
    const float there = (1 - 0.25f * r2) * (1 - fmaxf(up, 0) * up) *
                        (whirl->lasts_s < 2 * SIM_DT_S
                             ? 1
                             : smoothf(0, 0.12f, life) * (1 - smoothf(0.55f, 1, life)));
    const float round_ = whirl->turns_mps * (r < 1 ? r : 1 / r);
    const Vec2 out = vec2_scale(off, 1 / fmaxf(r * whirl->wide_m, 1e-3f));
    const float away = whirl->spreads_mps * fminf(r, 1);
    return (Vec3){ there * (whirl->goes_mps.x - out.y * round_ + out.x * away),
                   there * (whirl->goes_mps.y + out.x * round_ + out.y * away),
                   there * (whirl->goes_mps.z + whirl->lifts_mps) };
}

Vec3 leaf_wind_mps(const Sim *sim, Vec3 at, float ground_m) {
    const float up_m = fmaxf(at.z - ground_m, 0);
    const Vec2 wind = vec2_scale(wind_at_ref(&sim->wind, at.x, at.y),
                                 wind_height_factor(up_m, WIND_ROUGHNESS_SHORT_GRASS_M));
    /* The field of the wind is level. Its gusts at another place, against its mean, are as good a
     * picture of those that go up and down here. */
    const Vec2 twin = vec2_sub(wind_at_ref(&sim->wind, at.x + TWIN_X_M, at.y + TWIN_Y_M),
                               sim->wind.mean_mps);
    return (Vec3){ wind.x, wind.y,
                   UP_AND_DOWN * fminf(up_m / UP_FULL_M, 1) * (twin.x + twin.y) };
}

Vec3 leaf_stirred_mps(const Leaves *leaves, const Sim *sim, Vec3 at) {
    Vec3 air = { 0, 0, 0 };
    for (int32_t i = 0; i < leaves->whirl_count; i++) {
        air = vec3_add(air, leaf_whirl_mps(&leaves->whirls[i], at));
    }
    if (sim->shock.is_on) {
        const Vec2 ring = shock_wind(&sim->shock, (Vec2){ at.x, at.y });
        air = vec3_add(air, (Vec3){ ring.x, ring.y, SHOCK_LIFTS * vec2_len(ring) });
    }
    return air;
}
