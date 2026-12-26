#include "look_deer.h"

#include "deer_mesh.h"
#include "look_scene.h"
#include "look_things.h"
#include "sim.h"

#define SEEN_M 120.0f

bool look_deer_init(LookDeer *deer) {
    return mesh_init(&deer->mesh, DEER_MESH_VERTICES, DEER_MESH_INDICES, 1);
}

void look_deer_shutdown(LookDeer *deer) {
    mesh_shutdown(&deer->mesh);
}

void look_deer_collect(LookScene *look, const LookFrom *from) {
    const DeerHerd *herd = &from->sim->deer;
    LookDeer *out = &look->deer;
    mesh_clear(&out->mesh);
    out->summer = deer_summer_coat(sim_clock(from->sim));
    for (int32_t i = 0; i < herd->count && !(look->tricks_off & LOOK_DEER); i++) {
        const Deer *deer = &herd->deer[i];
        const Vec3 at = entity_at(&deer->body, from->alpha);
        if (vec3_len(vec3_sub(at, look->her)) < SEEN_M) {
            deer_mesh_add(&out->mesh, deer, look->origin, from->alpha);
            const float h = deer->body.height_m;
            const Vec3 middle = { at.x, at.y, at.z + (0.62f - 0.40f * deer->gait.lies) * h };
            look_add_sphere(look, middle, 0.40f * h);
        }
    }
}
