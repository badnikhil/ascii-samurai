/* mesh_inside: is a point inside a closed form of a mesh? */
#ifndef MESH_INSIDE_H
#define MESH_INSIDE_H
#include "solid_mesh.h"
#include "vec.h"

/* How often the triangles from first_index on go round the point: 1 inside, 0 outside, between them
 * near an opening (van Oosterom and Strackee 1983, the solid angle of a triangle). */
static inline float mesh_times_round(const SolidMesh *mesh, int32_t first_index, int32_t indices,
                                     Vec3 at) {
    float sum = 0;
    for (int32_t i = first_index; i < first_index + indices; i += 3) {
        const uint32_t *index = &mesh->indices[i];
        const Vec3 a = vec3_sub(mesh->vertices[index[0]].pos, at);
        const Vec3 b = vec3_sub(mesh->vertices[index[1]].pos, at);
        const Vec3 c = vec3_sub(mesh->vertices[index[2]].pos, at);
        const float la = vec3_len(a), lb = vec3_len(b), lc = vec3_len(c);
        const float base =
            la * lb * lc + vec3_dot(a, b) * lc + vec3_dot(b, c) * la + vec3_dot(c, a) * lb;
        sum += 2 * atan2f(vec3_dot(a, vec3_cross(b, c)), base);
    }
    return sum / (2 * TAU_F);
}
#endif
