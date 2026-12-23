#include "shadow.h"

#include <math.h>

static void add(Shadows *shadows, ShadowCaster caster);

void shadow_add_rod(Shadows *shadows, Vec3 a, float radius_a_m, Vec3 b, float radius_b_m) {
    add(shadows, (ShadowCaster){ { a.x, a.y, a.z, radius_a_m }, { b.x, b.y, b.z, radius_b_m } });
}

void shadow_add_shape(Shadows *shadows, const Shape *s) {
    if (s->round_ends) {
        shadow_add_rod(shadows, (Vec3){ s->at.x, s->at.y, s->z0 }, s->radius_m,
                       (Vec3){ s->at.x, s->at.y, s->z1 }, s->radius_m);
        return;
    }
    add(shadows, (ShadowCaster){ { s->at.x, s->at.y, s->z0, s->z1 },
                                 { s->half_m.x, s->half_m.y, s->radius_m, SHADOW_IS_SHAPE } });
}

void shadow_end_hero(Shadows *shadows) {
    shadows->hero_count = shadows->count;
    Vec3 low = { INFINITY, INFINITY, INFINITY }, high = { -INFINITY, -INFINITY, -INFINITY };
    for (int32_t i = 0; i < shadows->count; i++) {
        const float *ends[] = { shadows->casters[i].a, shadows->casters[i].b };
        for (int32_t k = 0; k < 2; k++) {
            const float *end = ends[k], r = end[3];
            low = (Vec3){ fminf(low.x, end[0] - r), fminf(low.y, end[1] - r),
                          fminf(low.z, end[2] - r) };
            high = (Vec3){ fmaxf(high.x, end[0] + r), fmaxf(high.y, end[1] + r),
                           fmaxf(high.z, end[2] + r) };
        }
    }
    if (shadows->count > 0) {
        shadows->hero_middle = vec3_scale(vec3_add(low, high), 0.5f);
        shadows->hero_radius_m = vec3_len(vec3_sub(high, low)) / 2;
    }
}

static void add(Shadows *shadows, ShadowCaster caster) {
    if (shadows->count < SHADOW_CASTERS_MAX) {
        shadows->casters[shadows->count++] = caster;
    }
}
