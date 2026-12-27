#include "hero_shown.h"

#include <stdlib.h>
#include <string.h>

#include "hero_body.h"

#define BLOCK 128     /* PERF: points at a time: what they need stays in the nearest cache */
#define FORGETS_S 0.1 /* the picture before is too long ago to go on from */

bool hero_shown_init(HeroShown *shown, int32_t vertices_max) {
    *shown = (HeroShown){ .at = malloc((size_t)vertices_max * sizeof(Vec3)), .max = vertices_max };
    return shown->at != NULL;
}

void hero_shown_shutdown(HeroShown *shown) {
    free(shown->at);
    *shown = (HeroShown){ 0 };
}

void hero_shown_glide(HeroShown *shown, SolidMesh *mesh, VertexRange moving, const FormFrame *hips,
                      double time_s) {
    const double since_s = time_s - shown->time_s;
    const int32_t count = moving.end < shown->max ? moving.end : shown->max;
    const bool goes_on = count == shown->count && since_s > 0 && since_s < FORGETS_S;
    const float most_m = SHOWN_MOST_MPS * (float)since_s;
    const BodyAxes *axes = &hips->axes;
    for (int32_t from = moving.first; from < count; from += BLOCK) {
        const int32_t n = count - from < BLOCK ? count - from : BLOCK;
        MeshVertex *vertex = &mesh->vertices[from];
        Vec3 *was = &shown->at[from];
        Vec3 at[BLOCK];
        float way_m2[BLOCK];
        for (int32_t i = 0; i < n; i++) {
            const Vec3 off = vec3_sub(vertex[i].pos, hips->at);
            at[i] = (Vec3){ vec3_dot(off, axes->fwd), vec3_dot(off, axes->left),
                            vec3_dot(off, axes->up) };
        }
        for (int32_t i = 0; i < n; i++) {
            const float x = at[i].x - was[i].x, y = at[i].y - was[i].y, z = at[i].z - was[i].z;
            way_m2[i] = x * x + y * y + z * z;
        }
        for (int32_t i = 0; i < n && goes_on; i++) {
            if (way_m2[i] > most_m * most_m && vertex[i].stuff != STUFF_BLADE) {
                const Vec3 way = vec3_sub(at[i], was[i]);
                at[i] = vec3_add(was[i], vec3_scale(way, most_m / sqrtf(way_m2[i])));
                vertex[i].pos = vec3_add(hips->at, body_axes_vector(axes, at[i]));
            }
        }
        memcpy(was, at, (size_t)n * sizeof *was);
    }
    shown->count = count;
    shown->time_s = time_s;
}
