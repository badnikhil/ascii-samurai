/* grass_contact: which way out a blade has beside something solid. A blade is a straight rod from
 * its foot, of its own length and lean; the solid thing is a ball, or a post with a round lower
 * end that is taller than any grass (a leg, a body). Where the rod would pass through it, the lean
 * is moved to the nearest one that does not: away from the thing, until the rod touches it only
 * from outside, or down under it. The tufts of the simulation and the single blades of the picture
 * go through the same function, so a drawn blade keeps clear of what bent its tuft. */
#ifndef GRASS_CONTACT_H
#define GRASS_CONTACT_H
#include <math.h>
#include <stdbool.h>

#include "grass.h"
#include "grass_blade.h"
#include "vec.h"

#define GRASS_NO_WAY_RAD 1e-3f /* a lean less than this has no direction */
#define GRASS_NO_WAY_M 1e-4f   /* nor has a foot this near to the axis */

/* The leans that clear a thing: at least away_rad (below 0: towards it) in the direction straight
 * away from it, or at least under_rad in any direction. Everything between hits it. */
typedef struct {
    float away_rad, under_rad;
} GrassRoom;

typedef struct { /* a solid thing as seen from the foot of a blade */
    Vec2 to_axis_m;
    float centre_up_m; /* of its round lower end */
    float radius_m;
    bool is_post;
} GrassBeside;

/* where it was before_s seconds ago */
static inline GrassObstacle grass_obstacle_before(GrassObstacle o, float before_s) {
    o.at_m.x -= o.vel_mps.x * before_s;
    o.at_m.y -= o.vel_mps.y * before_s;
    o.centre_up_m -= o.vel_mps.z * before_s;
    return o;
}

static inline bool grass_rod_is_clear(GrassTip way, float length_m, const GrassBeside *it) {
    const Vec2 to = it->to_axis_m;
    const float radius_sq = it->radius_m * it->radius_m;
    const float beside = way.east * to.x + way.north * to.y;
    const float along = clampf(beside + way.up * it->centre_up_m, 0, length_m);
    const Vec3 off = { way.east * along - to.x, way.north * along - to.y,
                       way.up * along - it->centre_up_m };
    if (vec3_dot(off, off) < radius_sq) {
        return false;
    }
    if (!it->is_post || way.up * length_m <= it->centre_up_m) {
        return true;
    }
    /* the part of the rod that is higher than the round end stands beside the upright */
    const float from = fmaxf(it->centre_up_m, 0) / way.up;
    const float across_sq = way.east * way.east + way.north * way.north;
    const float nearest = clampf(beside / (across_sq + 1e-9f), from, length_m);
    const Vec2 gap = { way.east * nearest - to.x, way.north * nearest - to.y };
    return vec2_dot(gap, gap) >= radius_sq;
}

/* In the upright plane through foot and centre the ball covers the angles up to `covered` on both
 * sides of the line to its centre: up to its tangent, or as far as the tip of a shorter rod
 * reaches it. A rod that leans over sideways as well only gets further away. */
static inline GrassRoom grass_room_beside(const GrassBeside *it, float length_m) {
    const float r = it->radius_m, up = it->centre_up_m, d = vec2_len(it->to_axis_m);
    const float centre_sq = d * d + up * up, tangent_sq = centre_sq - r * r;
    if (tangent_sq <= 0) { /* it stands on the foot itself */
        return (GrassRoom){ GRASS_MAX_LEAN_RAD, GRASS_MAX_LEAN_RAD };
    }
    const float centre_m = sqrtf(centre_sq), centre_rad = atan2f(up, d);
    const float covered =
        length_m * length_m >= tangent_sq
            ? asinf(r / centre_m)
            : acosf(fminf((length_m * length_m + tangent_sq) / (2 * length_m * centre_m), 1));
    float away = centre_rad + covered - PI_F / 2;
    if (it->is_post && d > r) {
        const float upright = -asinf(fminf((d - r) / length_m, 1));
        away = cosf(upright) * length_m > up ? fmaxf(away, upright) : away;
    }
    return (GrassRoom){ fminf(away, GRASS_MAX_LEAN_RAD),
                        fminf(PI_F / 2 - centre_rad + covered, GRASS_MAX_LEAN_RAD) };
}

/* the lean with at least away_rad of it in the direction `away`, no further over than the ground */
static inline Vec2 grass_lean_away(Vec2 lean, Vec2 away, float away_rad) {
    const Vec2 across = { -away.y, away.x };
    const float most = sqrtf(GRASS_MAX_LEAN_RAD * GRASS_MAX_LEAN_RAD - away_rad * away_rad);
    const float aside = clampf(vec2_dot(lean, across), -most, most);
    return vec2_add(vec2_scale(away, away_rad), vec2_scale(across, aside));
}

typedef struct { /* a rod that wants to lean like this, and how it leant before */
    Vec2 foot_m;
    float length_m;
    Vec2 lean_rad, from_rad;
} GrassRod;

/* The nearest of the leans that clear `o`: straight away from it, down under it, or back where the
 * rod came from, which is where it is stopped when it swings round the thing from the side. Its own
 * lean when it passes `o` by. */
static inline Vec2 grass_lean_beside(const GrassRod *rod, const GrassObstacle *o) {
    const Vec2 lean = rod->lean_rad, to = vec2_sub(o->at_m, rod->foot_m);
    const float reach_m = o->radius_m + rod->length_m, distance_sq = vec2_dot(to, to);
    if (distance_sq >= reach_m * reach_m) {
        return lean;
    }
    const GrassBeside it = { to, o->centre_up_m + vec2_dot(o->slope, to), o->radius_m, o->is_post };
    if (grass_rod_is_clear(grass_tip(1, lean), rod->length_m, &it)) {
        return lean;
    }
    const GrassRoom room = grass_room_beside(&it, rod->length_m);
    const float over = vec2_len(lean), distance_m = sqrtf(distance_sq);
    const Vec2 away = distance_m > GRASS_NO_WAY_M ? vec2_scale(to, -1 / distance_m)
                      : over > GRASS_NO_WAY_RAD   ? vec2_scale(lean, 1 / over)
                                                  : (Vec2){ 1, 0 };
    const float push = room.away_rad - vec2_dot(lean, away);
    const float press = over > GRASS_NO_WAY_RAD ? room.under_rad - over : GRASS_MAX_LEAN_RAD;
    if (push <= 0 || press <= 0) {
        return lean; /* it touches */
    }
    const float back = vec2_len(vec2_sub(lean, rod->from_rad));
    if (back < push && back < press &&
        grass_rod_is_clear(grass_tip(1, rod->from_rad), rod->length_m, &it)) {
        return rod->from_rad;
    }
    return push <= press ? grass_lean_away(lean, away, room.away_rad)
                         : vec2_scale(lean, room.under_rad / over);
}

/* the obstacles that can reach a blade of a row of cells, a bit each */
static inline uint64_t grass_obstacles_beside_row(const Grass *grass, int32_t iy) {
    const float y = ground_cell_centre((GroundCell){ 0, iy }).y;
    uint64_t beside = 0;
    for (int32_t i = 0; i < grass->obstacle_count; i++) {
        const GrassObstacle *o = &grass->obstacles[i];
        const float reach_m = o->radius_m + GRASS_TALLEST_M + GROUND_CELL_M;
        beside |= (uint64_t)(fabsf(o->at_m.y - y) < reach_m) << i;
    }
    return beside;
}

/* and those among them that can reach a blade of this cell */
static inline uint64_t grass_obstacles_beside(const Grass *grass, GroundCell cell,
                                              uint64_t of_row) {
    const float x = ground_cell_centre(cell).x;
    uint64_t beside = 0;
    for (uint64_t left = of_row; left != 0; left &= left - 1) {
        const int32_t i = __builtin_ctzll(left);
        const GrassObstacle *o = &grass->obstacles[i];
        const float reach_m = o->radius_m + GRASS_TALLEST_M + GROUND_CELL_M;
        beside |= (uint64_t)(fabsf(o->at_m.x - x) < reach_m) << i;
    }
    return beside;
}
#endif
