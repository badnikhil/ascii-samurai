#include "look_trees_sight.h"

#include <math.h>

#define SHADOW_LONGEST_M 60.0f /* and no farther from the tree that throws it */
/* A crown does not close round the lens: what comes nearer than this shrinks away. */
#define LENS_CLEAR_M 1.2f
#define LENS_FREE_M 3.5f

TreeEdges tree_edges_of(const TreesSeen *seen) {
    const float over = seen->camera->half_view, across = over * seen->aspect;
    return (TreeEdges){ seen->camera->eye,
                        seen->camera->fwd,
                        seen->camera->right,
                        seen->camera->up,
                        across,
                        over,
                        sqrtf(1 + across * across),
                        sqrtf(1 + over * over) };
}

bool tree_is_in_sight(const TreeEdges *edges, Vec3 middle, float radius_m) {
    const Vec3 way = vec3_sub(middle, edges->eye);
    const float ahead_m = vec3_dot(way, edges->fwd);
    return ahead_m > -radius_m &&
           fabsf(vec3_dot(way, edges->right)) <
               edges->across * ahead_m + radius_m * edges->slack_across &&
           fabsf(vec3_dot(way, edges->up)) < edges->over * ahead_m + radius_m * edges->slack_over;
}

/* The same for what a canal shows of it, which hangs under the water as high as it stands over it.
 * PERF: only what the eye sees through the canal: of all trees round it that is a small part. */
bool tree_is_in_water(const TreesSeen *seen, const TreeEdges *edges, Vec3 middle, float radius_m) {
    const Canal *canal = &seen->canal;
    middle.z = 2 * canal->water_m - middle.z;
    const float eye_m = edges->eye.z - canal->water_m;
    if (!canal->is_there || eye_m <= 0 || !tree_is_in_sight(edges, middle, radius_m)) {
        return false;
    }
    const float to = eye_m / fmaxf(edges->eye.z - middle.z, eye_m); /* where the look goes in */
    const Vec3 in = vec3_lerp(edges->eye, middle, to);
    return fabsf(in.x - canal->middle_m.x) < canal->half_m.x + radius_m &&
           fabsf(in.y - canal->middle_m.y) < canal->half_m.y + radius_m;
}

/* whether its shadow, a line on level ground, comes near what the camera looks at */
bool tree_throws_shadow(const TreesSeen *seen, const Tree *tree, float reach_m) {
    const Vec3 light = seen->to_light;
    const Vec2 from = { seen->about.x - tree->foot.x, seen->about.y - tree->foot.y };
    const Vec2 level = { -light.x, -light.y };
    const float slant = vec2_len(level);
    const float long_m = fminf(tree->height_m * slant / fmaxf(light.z, 0.05f), SHADOW_LONGEST_M);
    const float along_m = slant > 1e-4f ? clampf(vec2_dot(from, level) / slant, 0, long_m) : 0;
    const Vec2 nearest = vec2_scale(level, along_m / fmaxf(slant, 1e-4f));
    return vec2_len(vec2_sub(from, nearest)) < reach_m + tree->crown_m;
}

float tree_free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    return smoothf(LENS_CLEAR_M, LENS_FREE_M, vec3_len(way) - radius_m);
}

/* so far from the eye it would be through the usual lens, to look as small */
float tree_looks_far_m(const TreesSeen *seen, Vec3 at) {
    const Vec3 way = vec3_sub(vec3_add(at, seen->origin), seen->camera->eye);
    return vec3_len(way) * seen->camera->half_view / ORBIT_HALF_VIEW;
}
