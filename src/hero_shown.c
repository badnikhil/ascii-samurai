#include "hero_shown.h"

#include <stdlib.h>

#include "hero_body.h"

#define FORGETS_S 0.1 /* the picture before is too long ago to go on from */

bool hero_shown_init(HeroShown *shown, int32_t vertices_max) {
    *shown = (HeroShown){ .at = malloc((size_t)vertices_max * sizeof(Vec3)), .max = vertices_max };
    return shown->at != NULL;
}

void hero_shown_shutdown(HeroShown *shown) {
    free(shown->at);
    *shown = (HeroShown){ 0 };
}

void hero_shown_glide(HeroShown *shown, SolidMesh *mesh, const FormFrame *hips, double time_s,
                      int32_t free_from) {
    const double since_s = time_s - shown->time_s;
    const int32_t count = mesh->vertex_count < shown->max ? mesh->vertex_count : shown->max;
    const bool goes_on = count == shown->count && since_s > 0 && since_s < FORGETS_S;
    const float most_m = SHOWN_MOST_MPS * (float)since_s;
    const BodyAxes *axes = &hips->axes;
    for (int32_t i = 0; i < count; i++) {
        MeshVertex *vertex = &mesh->vertices[i];
        const Vec3 off = vec3_sub(vertex->pos, hips->at);
        const Vec3 at = { vec3_dot(off, axes->fwd), vec3_dot(off, axes->left),
                          vec3_dot(off, axes->up) };
        const Vec3 way = vec3_sub(at, shown->at[i]);
        const float way_m2 = vec3_dot(way, way);
        if (!goes_on || way_m2 <= most_m * most_m || vertex->stuff == STUFF_BLADE ||
            i >= free_from) {
            shown->at[i] = at;
            continue;
        }
        shown->at[i] = vec3_add(shown->at[i], vec3_scale(way, most_m / sqrtf(way_m2)));
        vertex->pos = vec3_add(hips->at, body_axes_vector(axes, shown->at[i]));
    }
    shown->count = count;
    shown->time_s = time_s;
}
