#include "flames.h"

#include <math.h>

#include "banner_fire.h"
#include "roof_fire.h"
#include "wood_burn.h"

#define TOUCHES_M 0.4f       /* from the middle of a flame, */
#define TOUCHES_WOOD_M 0.7f  /* or of one on wood: it burns all along, not at WOOD_FLAMES places */
#define WOOD_FLAME_WIDE_M 0.3f
#define WOOD_FELT_M 4.0f
#define BLOWN_M_PER_MPS 0.12f /* so far the middle of a flame on wood is laid over */
#define BLOWN_MOST_M 0.4f
#define LOOKS_ROUND_CELLS 4  /* a flame leans no farther than these are wide */
#define LEANS_MOST_MPS 2.0f  /* as leans() in fire_step.glsl draws them, */
#define RISES_MPS 2.3f       /* times the root of their length */
#define RISES_LEAST_MPS 0.6f

static float beside_m(Vec3 foot, float long_m, Vec2 wind_mps, Vec3 at);

bool flames_any(const Flames *flames) {
    return flames->grass->burning > 0 || flames->wood->burning > 0 ||
           flames->banners->burning > 0 || flames->roofs->burning > 0;
}

/* on wood: where the middle of a flame is over the ground */
static Vec2 blown_over(Vec3 foot, Vec2 wind_mps) {
    const float far_m = fminf(BLOWN_M_PER_MPS * vec2_len(wind_mps), BLOWN_MOST_M);
    return vec2_add((Vec2){ foot.x, foot.y }, vec2_scale(vec2_norm(wind_mps), far_m));
}

Vec2 flames_way_off(const Flames *flames, Vec2 at_m, float reach_m) {
    Vec2 off = grass_fire_way_off(flames->grass, at_m, reach_m);
    float nearest_m = vec2_len(off) > 0 ? vec2_len(off) : reach_m;
    const Wood *wood = flames->wood;
    for (int32_t i = 0; i < wood_count(wood) && wood->burning > 0; i++) {
        Vec3 feet[WOOD_FLAMES];
        const int32_t count = wood_flames(wood, &wood->pieces[i], feet);
        for (int32_t k = 0; k < count; k++) {
            const Vec2 way = { at_m.x - feet[k].x, at_m.y - feet[k].y };
            if (vec2_len(way) < nearest_m) {
                nearest_m = vec2_len(way);
                off = way;
            }
        }
    }
    for (int32_t i = 0; i < flames->banners->burning; i++) {
        const Vec2 way = vec2_sub(at_m, flames->banners->at_m[i]);
        if (vec2_len(way) < nearest_m) {
            nearest_m = vec2_len(way);
            off = way;
        }
    }
    const Vec2 house = roof_fires_way_off(flames->roofs, at_m, nearest_m);
    return vec2_len(house) > 0 ? house : off;
}

GrassFireHeat flames_heat_at(const Flames *flames, Vec2 at_m) {
    const GrassFireHeat grass = grass_fire_heat_at(flames->grass, at_m, flames->wind_mps);
    const GrassFireHeat house = roof_fires_heat_at(flames->roofs, at_m);
    Vec2 sum = vec2_add(vec2_scale(grass.way, grass.strong), vec2_scale(house.way, house.strong));
    float strong = grass.strong + house.strong;
    const Wood *wood = flames->wood;
    for (int32_t i = 0; i < wood_count(wood) && wood->burning > 0; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec2 off = { at_m.x - wood->origin.x - piece->at.x,
                           at_m.y - wood->origin.y - piece->at.y };
        if (vec2_len(off) > WOOD_FELT_M + piece->reach_m) {
            continue;
        }
        Vec3 feet[WOOD_FLAMES];
        const int32_t count = wood_flames(wood, piece, feet);
        const float seen_m2 = WOOD_FLAME_WIDE_M * wood_flame_m(piece);
        for (int32_t k = 0; k < count; k++) {
            const Vec2 way = vec2_sub(at_m, blown_over(feet[k], flames->wind_mps));
            const float heat = grass_fire_felt(seen_m2, vec2_len(way));
            strong += heat;
            sum = vec2_add(sum, vec2_scale(vec2_norm(way), heat));
        }
    }
    return (GrassFireHeat){ strong, vec2_norm(sum) };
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
            does = beside_m(foot, grass_fire_flame_m(burns, flames->wind_mps), flames->wind_mps,
                            at) < TOUCHES_M;
        }
    }
    const Wood *wood = flames->wood;
    for (int32_t i = 0; i < wood_count(wood) && wood->burning > 0 && !does; i++) {
        Vec3 feet[WOOD_FLAMES];
        const int32_t count = wood_flames(wood, &wood->pieces[i], feet);
        for (int32_t k = 0; k < count && !does; k++) {
            does = beside_m(feet[k], wood_flame_m(&wood->pieces[i]), flames->wind_mps, at) <
                   TOUCHES_WOOD_M;
        }
    }
    return does;
}

/* How far a place is beside a flame that the wind lays over; INFINITY: it is over its tip. */
static float beside_m(Vec3 foot, float long_m, Vec2 wind_mps, Vec3 at) {
    const float up_m = at.z - foot.z;
    const float leans = fminf(vec2_len(wind_mps), LEANS_MOST_MPS) /
                        (RISES_MPS * sqrtf(long_m) + RISES_LEAST_MPS);
    const Vec2 axis = vec2_add((Vec2){ foot.x, foot.y },
                               vec2_scale(vec2_norm(wind_mps), leans * fmaxf(up_m, 0)));
    return up_m < long_m ? vec2_len(vec2_sub((Vec2){ at.x, at.y }, axis)) : INFINITY;
}
