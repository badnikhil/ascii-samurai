#include "look_deer.h"

#include "look_scene.h"
#include "look_things.h"
#include "sim.h"

#define SEEN_M 120.0f

bool look_deer_init(LookDeer *deer) {
    return deer_forms_init(&deer->forms);
}

void look_deer_shutdown(LookDeer *deer) {
    deer_forms_shutdown(&deer->forms);
}

void look_deer_collect(LookScene *look, const LookFrom *from) {
    const DeerHerd *herd = &from->sim->deer;
    LookDeer *out = &look->deer;
    out->summer = deer_summer_coat(sim_clock(from->sim));
    int32_t shown = 0;
    for (int32_t kind = 0; kind < DEER_KINDS; kind++) {
        const int32_t before = shown;
        for (int32_t i = 0; i < herd->count && !(look->tricks_off & LOOK_DEER); i++) {
            const Deer *deer = &herd->deer[i];
            const Vec3 at = entity_at(&deer->body, from->alpha);
            if ((int32_t)deer->kind != kind || vec3_len(vec3_sub(at, look->her)) > SEEN_M) {
                continue;
            }
            deer_pipes(deer, i, look->origin, from->alpha, out->pipes[shown++]);
            const float h = deer->body.height_m;
            const Vec3 middle = { at.x, at.y, at.z + (0.62f - 0.40f * deer->gait.lies) * h };
            look_add_sphere(look, middle, 0.40f * h);
        }
        out->count[kind] = shown - before;
    }
}
