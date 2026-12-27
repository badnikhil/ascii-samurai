#include "flames.h"

#include <math.h>

#define TOUCHES_M 0.4f       /* from the middle of a flame */
#define LOOKS_ROUND_CELLS 4  /* a flame leans no farther than these are wide */
#define LEANS_MOST_MPS 2.0f  /* as leans() in fire_step.glsl draws them, */
#define RISES_MPS 2.3f       /* times the root of their length */
#define RISES_LEAST_MPS 0.6f

static bool reaches(Vec3 foot, float long_m, Vec2 wind_mps, Vec3 at);

bool flames_any(const Flames *flames) {
    return flames->grass->burning > 0;
}

bool flames_touch(const Flames *flames, const Terrain *terrain, Vec3 at) {
    const GroundCell here = grass_fire_cell_of((Vec2){ at.x, at.y });
    const int32_t side = 2 * LOOKS_ROUND_CELLS + 1;
    bool does = false;
    for (int32_t i = 0; i < side * side && !does; i++) {
        const GroundCell cell = { here.ix + i % side - LOOKS_ROUND_CELLS,
                                  here.iy + i / side - LOOKS_ROUND_CELLS };
        const GrassFireCell *burns = grass_fire_at(flames->grass, cell);
        if (burns && burns->flames > 0) {
            const Vec2 on = grass_fire_centre(cell);
            const Vec3 foot = { on.x, on.y, terrain_height(terrain, on.x, on.y) };
            does = reaches(foot, grass_fire_flame_m(burns, flames->wind_mps), flames->wind_mps, at);
        }
    }
    return does;
}

/* the wind lays it over */
static bool reaches(Vec3 foot, float long_m, Vec2 wind_mps, Vec3 at) {
    const float up_m = at.z - foot.z;
    const float leans = fminf(vec2_len(wind_mps), LEANS_MOST_MPS) /
                        (RISES_MPS * sqrtf(long_m) + RISES_LEAST_MPS);
    const Vec2 axis = vec2_add((Vec2){ foot.x, foot.y },
                               vec2_scale(vec2_norm(wind_mps), leans * fmaxf(up_m, 0)));
    return up_m < long_m && vec2_len(vec2_sub((Vec2){ at.x, at.y }, axis)) < TOUCHES_M;
}
