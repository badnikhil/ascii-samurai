/* fight_depth: whether a step ended with a blade in something, or on the other side of it. */
#include "fight_steel.h"

#define JUMP_NEAR_M 0.12f

static float gap_of_blades(const BladeShape *a, const BladeShape *b);
static float gap_to_part(const BladeShape *blade, const Rounded *part);

float fight_steel_depth(const SteelFighter all[], int32_t count, int32_t *who, int32_t *whom) {
    BladeShape blade[STEEL_BLADES_MAX];
    for (int32_t i = 0; i < count; i++) {
        blade[i] = blade_shape(&all[i].pose, all[i].long_m);
    }
    float least_m = 0;
    *who = *whom = 0;
    for (int32_t i = 0; i < count; i++) {
        for (int32_t k = 0; !all[i].is_loose && k < count; k++) {
            float gap_m = 0;
            if (k > i && !all[k].is_loose) {
                gap_m = fminf(gap_m, gap_of_blades(&blade[i], &blade[k]));
            }
            /* hers against herself is up to whoever poses her */
            const bool is_near = !blade_misses_body(&blade[i], &all[k].body, 0);
            for (int32_t part = 0; is_near && part < SOLID_COUNT; part++) {
                if (i != k || (is_own_solid(part) && !all[i].is_hers)) {
                    gap_m = fminf(gap_m, gap_to_part(&blade[i], &all[k].body.part[part]));
                }
            }
            if (is_near && !blade_misses_hat(&blade[i], &all[k].body, 0)) {
                gap_m = fminf(gap_m, blade_to_hat(&blade[i], &all[k].body).gap_m);
            }
            if (gap_m < least_m) {
                least_m = gap_m;
                *who = i;
                *whom = k;
            }
        }
    }
    return -least_m;
}

/* below 0 so deep in each other; no other number means anything */
static float gap_of_blades(const BladeShape *a, const BladeShape *b) {
    float gap_m = 0;
    const bool is_near = !blade_misses_blade(a, b, 0);
    for (int32_t p = 0; is_near && p < BLADE_PIECES * BLADE_PIECES; p++) {
        gap_m = fminf(gap_m, blade_to_blade(a, p / BLADE_PIECES, b, p % BLADE_PIECES).gap_m);
    }
    return gap_m;
}

static float gap_to_part(const BladeShape *blade, const Rounded *part) {
    float gap_m = 0;
    const bool is_near = !blade_misses(blade, part->a, part->b, part->radius_m, 0);
    for (int32_t p = 0; is_near && p < BLADE_PIECES; p++) {
        gap_m = fminf(gap_m, blade_to_part(blade, p, part).gap_m);
    }
    return gap_m;
}

bool fight_steel_jumped(const SteelFighter was[], const SteelFighter now[], int32_t a, int32_t b) {
    const BladeShape a1 = blade_shape(&now[a].pose, now[a].long_m),
                     b1 = blade_shape(&now[b].pose, now[b].long_m);
    if (now[a].is_loose || now[b].is_loose || blade_misses_blade(&a1, &b1, JUMP_NEAR_M)) {
        return false;
    }
    const BladeShape a0 = blade_shape(&was[a].pose, was[a].long_m),
                     b0 = blade_shape(&was[b].pose, was[b].long_m);
    for (int32_t p = 0; p < BLADE_PIECES * BLADE_PIECES; p++) {
        const BladeGap before = blade_to_blade(&a0, p / BLADE_PIECES, &b0, p % BLADE_PIECES),
                       after = blade_to_blade(&a1, p / BLADE_PIECES, &b1, p % BLADE_PIECES);
        if (before.is_inside && after.is_inside && before.apart_m < JUMP_NEAR_M &&
            after.apart_m < JUMP_NEAR_M && vec3_dot(before.normal, after.normal) < 0) {
            return true;
        }
    }
    return false;
}
