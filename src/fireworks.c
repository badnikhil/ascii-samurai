#include "fireworks.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

#define APEX_STEP_S 0.02f
#define FLASH 1.7f /* the bursting charge, over the light of the stars */
#define FLASH_S 0.09f
#define FADES_FROM 0.70f /* of burns_s: the first stars go out, */
#define SALT 0x68616e61u

/* What colours a star burns in is its salt: strontium red (its chloride shines at 636 to 675 nm),
 * barium green (505 to 535), copper blue (420 to 460), sodium yellow (589); the gold is charcoal,
 * which only glows. Linear light, of the screen's three colours. */
#define STRONTIUM { 1.00f, 0.07f, 0.05f }
#define BARIUM { 0.13f, 1.00f, 0.22f }
#define COPPER { 0.12f, 0.30f, 1.00f }
#define SODIUM { 1.00f, 0.74f, 0.12f }
#define CHARCOAL { 1.00f, 0.46f, 0.10f }

const FireworkKind FIREWORK_KINDS[FIREWORK_FORMS] = {
    [FIREWORK_CHRYSANTHEMUM] = { .name = "chrysanthemum", .stars = 260, .trail = 13,
                                 .mps = 66, .falls_mps = 10.5f, .burns_s = 2.4f, .trail_s = 1.0f,
                                 .star = SODIUM, .later = STRONTIUM, .ember = CHARCOAL,
                                 .heart = SODIUM, .changes_at = 0.62f, .crackles = true },
    [FIREWORK_PEONY] = { .name = "peony", .stars = 340, .trail = 1,
                         .mps = 66, .falls_mps = 10, .burns_s = 2.2f, .trail_s = 0.10f,
                         .star = STRONTIUM, .later = STRONTIUM, .ember = STRONTIUM,
                         .heart = COPPER, .changes_at = 1, .heart_share = 0.24f },
    [FIREWORK_WILLOW] = { .name = "willow", .stars = 130, .trail = 32,
                          .mps = 40, .falls_mps = 9, .burns_s = 4.6f, .trail_s = 2.6f,
                          .star = CHARCOAL, .later = CHARCOAL, .ember = CHARCOAL,
                          .heart = CHARCOAL, .changes_at = 1, .crackles = true },
    [FIREWORK_RING] = { .name = "ring", .stars = 110, .trail = 4,
                        .mps = 64, .falls_mps = 10, .burns_s = 2.3f, .trail_s = 0.30f,
                        .star = BARIUM, .later = BARIUM, .ember = BARIUM,
                        .heart = COPPER, .changes_at = 1, .heart_share = 0.35f, .is_flat = true },
    [FIREWORK_CHANGE] = { .name = "change", .stars = 340, .trail = 2,
                          .mps = 66, .falls_mps = 10, .burns_s = 2.6f, .trail_s = 0.16f,
                          .star = BARIUM, .later = STRONTIUM, .ember = SODIUM,
                          .heart = SODIUM, .changes_at = 0.48f },
};

/* In each step it falls for half of the time, then the air brakes it by the exact law for a drag
 * that goes with the square of the speed, then it falls for the other half. The steps are short
 * where it is fast. */
Vec3 firework_flown(Vec3 mps, float falls_mps, float s, Vec2 wind_mps) {
    const float brakes_m = falls_mps * falls_mps / GRAVITY_MPS2;
    const Vec3 wind = { wind_mps.x, wind_mps.y, 0 };
    Vec3 way = vec3_scale(wind, s), goes = vec3_sub(mps, wind);
    for (int32_t i = 0; i < FIREWORK_FLOWN_STEPS; i++) {
        const float dt_s = s * (float)(2 * i + 1) / (FIREWORK_FLOWN_STEPS * FIREWORK_FLOWN_STEPS);
        goes.z -= 0.5f * GRAVITY_MPS2 * dt_s;
        const float speed = fmaxf(vec3_len(goes), 1e-3f), slows = 1 + speed * dt_s / brakes_m;
        way = vec3_add(way, vec3_scale(goes, brakes_m * logf(slows) / speed));
        goes = vec3_scale(goes, 1 / slows);
        goes.z -= 0.5f * GRAVITY_MPS2 * dt_s;
    }
    return way;
}

Vec3 firework_tube(const Fireworks *all, int32_t tube) {
    const float off_m = FIREWORK_TUBES_APART_M * (float)(tube - FIREWORK_TUBES / 2);
    return (Vec3){ all->battery.x + off_m * all->along.x, all->battery.y + off_m * all->along.y,
                   all->battery.z + FIREWORK_TUBE_M };
}

/* The lifting charge is weighed out for the height: upright, against that drag, v^2 = vt^2 (e^(2
 * g h / vt^2) - 1). The fuse in the shell is cut for the moment when it rises no more. */
void fireworks_shoot(Fireworks *all, FireworkForm form, float up_m, float aside_deg,
                     Vec2 wind_mps) {
    const float most = FIREWORK_SHELL_FALLS_MPS;
    const float mps = most * sqrtf(expf(2 * GRAVITY_MPS2 * up_m / (most * most)) - 1);
    const Vec2 off = vec2_add(all->leans, vec2_scale(all->along, tanf(aside_deg * PI_F / 180)));
    Firework *one = &all->all[all->count % FIREWORKS_KEPT];
    *one = (Firework){ .form = form,
                       .seed = hash2_u32((int32_t)all->count, (int32_t)form, SALT),
                       .from = firework_tube(all, (int32_t)(all->count % FIREWORK_TUBES)),
                       .mps = vec3_scale((Vec3){ off.x, off.y, 1 }, mps),
                       .flies_s = INFINITY,
                       .wind_mps = wind_mps };
    float at_s = 0;
    while (firework_shell_at(one, at_s + APEX_STEP_S).z > firework_shell_at(one, at_s).z) {
        at_s += APEX_STEP_S;
    }
    one->flies_s = at_s;
    one->burst_at = firework_shell_at(one, at_s);
    all->count++;
}

void fireworks_step(Fireworks *all, float dt_s) {
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < all->count; i++) {
        all->all[i].age_s += dt_s;
    }
}

const Firework *fireworks_last(const Fireworks *all) {
    return all->count > 0 ? &all->all[(all->count - 1) % FIREWORKS_KEPT] : NULL;
}

Vec3 firework_shell_at(const Firework *one, float age_s) {
    const float s = clampf(age_s, 0, one->flies_s);
    return vec3_add(one->from,
                    firework_flown(one->mps, FIREWORK_SHELL_FALLS_MPS, s, one->wind_mps));
}

Vec3 firework_middle(const Firework *one, float burst_s) {
    const FireworkKind *kind = &FIREWORK_KINDS[one->form];
    const float s = clampf(burst_s, 0, kind->burns_s);
    return vec3_add(one->burst_at,
                    firework_flown((Vec3){ 0, 0, 0 }, kind->falls_mps, s, one->wind_mps));
}

float firework_shines(const Firework *one, float burst_s) {
    const float burns_s = FIREWORK_KINDS[one->form].burns_s;
    if (burst_s < 0 || burst_s > FIREWORK_LAST_STAR * burns_s) {
        return 0;
    }
    return 1 - smoothf(FADES_FROM * burns_s, FIREWORK_LAST_STAR * burns_s, burst_s) +
           FLASH * expf(-burst_s / FLASH_S);
}

Rgbf firework_colour(const Firework *one, float burst_s) {
    const FireworkKind *kind = &FIREWORK_KINDS[one->form];
    const float at_s = kind->changes_at * kind->burns_s;
    return rgbf_mixed(kind->star, kind->later, smoothf(at_s - 0.1f, at_s + 0.2f, burst_s));
}

bool firework_is_heard(const Firework *one, float event_s, float far_m, float dt_s) {
    const float since_s = one->age_s - event_s - far_m / SOUND_SPEED_MPS;
    return since_s >= 0 && since_s < dt_s;
}

uint32_t fireworks_hash(uint32_t hash, const Fireworks *all) {
    if (all->count == 0 && all->fuse_s <= 0) {
        return hash;
    }
    const float times[] = { all->hand, all->fuse_s, all->show_s, all->watched_s };
    hash = fnv1a_bytes(hash, times, sizeof times);
    hash = fnv1a_bytes(hash, &all->count, sizeof all->count);
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < all->count; i++) {
        hash = fnv1a_bytes(hash, &all->all[i].burst_at, sizeof all->all[i].burst_at);
        hash = fnv1a_bytes(hash, &all->all[i].age_s, sizeof all->all[i].age_s);
    }
    return hash;
}
