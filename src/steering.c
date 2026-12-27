#include "steering.h"

#include "world.h"

#define LOOK_STEP_M 1.5f /* the ground ahead is asked about in steps of this */
#define TURN_ASIDE_RAD 0.35f
#define TURNS_ASIDE 7 /* to each side: up to 140 degrees */
#define EYE_BESIDE_M 0.6f
#define ON_THE_SPOT_MPS 0.02f

static float at_most(float gap_rad, float most_rad);

void walker_steer(Stepper *walker, Vec2 wanted_mps, const WalkerLimits *limits, float dt_s) {
    const float wants_mps = vec2_len(wanted_mps);
    float goes_mps = 0, turned_rad = 0;
    if (wants_mps > ON_THE_SPOT_MPS) {
        const float gap_rad =
            remainderf(atan2f(wanted_mps.y, wanted_mps.x) - walker->heading_rad, TAU_F);
        const float holds_radps = limits->across_mps2 / fmaxf(walker->speed_mps, 0.1f);
        turned_rad = at_most(gap_rad, fminf(holds_radps, limits->turn_radps) * dt_s);
        goes_mps = wants_mps * fmaxf(cosf(gap_rad), 0);
    }
    const float missing_mps = goes_mps - walker->speed_mps;
    const float most_mps2 = missing_mps > 0 ? limits->speeds_up_mps2 : limits->brakes_mps2;
    walker->heading_rad = remainderf(walker->heading_rad + turned_rad, TAU_F);
    walker->turn_radps = turned_rad / dt_s;
    walker->speed_mps += at_most(missing_mps, most_mps2 * dt_s);
    walker->at_m = vec2_add(walker->at_m, vec2_scale(walker_vel(walker), dt_s));
}

static float at_most(float gap, float most) {
    return clampf(gap, -most, most);
}

Vec2 steer_to(Vec2 at_m, Vec2 to_m, float speed_mps, float slow_m) {
    const Vec2 way = vec2_sub(to_m, at_m);
    const float far_m = vec2_len(way);
    return vec2_scale(vec2_norm(way), speed_mps * fminf(far_m / slow_m, 1));
}

Vec2 steer_from(Vec2 at_m, Vec2 from_m, float speed_mps) {
    return vec2_scale(vec2_norm(vec2_sub(at_m, from_m)), speed_mps);
}

Vec2 steer_apart(Vec2 at_m, Vec2 other_m, float gap_m, float push_mps, float fall_off_m) {
    const Vec2 away = vec2_sub(at_m, other_m);
    const Vec2 side = vec2_dot(away, away) > 0 ? vec2_norm(away) : (Vec2){ 1, 0 };
    return vec2_scale(side, push_mps * expf(-fmaxf(gap_m, 0) / fall_off_m));
}

Vec2 steer_clear(const WayAhead *way, Vec2 at_m, Vec2 wanted_mps, float ahead_m) {
    const Vec2 along = vec2_norm(wanted_mps);
    if (vec2_dot(along, along) == 0 || way_is_free(way, at_m, along, ahead_m)) {
        return wanted_mps;
    }
    for (int32_t i = 1; i <= TURNS_ASIDE; i++) {
        const float aside_rad = (float)i * TURN_ASIDE_RAD;
        for (int32_t side = -1; side <= 1; side += 2) {
            const float turn_rad = (float)side * aside_rad;
            if (way_is_free(way, at_m, vec2_rot(along, turn_rad), ahead_m)) {
                return vec2_rot(wanted_mps, turn_rad);
            }
        }
    }
    return wanted_mps;
}

/* of the land, or of a bridge that lies over it */
static float height_on_way(const WayAhead *way, Vec2 at_m, float from_m) {
    const float land_m = terrain_height(way->terrain, at_m.x, at_m.y);
    if (!way->goes_on_tops) {
        return land_m;
    }
    const TopQuery query = { at_m, way->radius_m, 0, from_m, from_m + way->steps_over_m };
    return fmaxf(land_m, top_under_m(way->colliders, &query));
}

bool way_is_free(const WayAhead *way, Vec2 at_m, Vec2 along, float ahead_m) {
    const Terrain *land = way->terrain;
    const TerrainSample here = terrain_sample(land, at_m.x, at_m.y);
    const float here_m = way->goes_on_tops ? way->stands_m : (float)here.height_m;
    float before_m = here_m;
    const int32_t steps = 1 + (int32_t)(ahead_m / LOOK_STEP_M);
    for (int32_t i = 1; i <= steps; i++) {
        const float far_m = ahead_m * (float)i / (float)steps;
        const Vec2 there = vec2_add(at_m, vec2_scale(along, far_m));
        if (there.x < way->radius_m || there.y < way->radius_m ||
            there.x > land->last_x_m - way->radius_m || there.y > land->last_y_m - way->radius_m) {
            return false;
        }
        const float height_m = height_on_way(way, there, before_m);
        const float climbs = fabsf(height_m - before_m) / (ahead_m / (float)steps);
        if (climbs > way->steepest || height_m < land->sea_level_m - way->wades_m) {
            return false;
        }
        before_m = height_m;
    }
    ColliderHit hit;
    const Vec3 from = { at_m.x, at_m.y, here_m + way->steps_over_m + way->radius_m };
    const Vec2 by = vec2_scale(along, ahead_m);
    const ShapePath path = { from, { by.x, by.y, before_m - here_m }, way->radius_m };
    return !way->colliders || !colliders_sweep(way->colliders, &path, EYE_BESIDE_M, &hit);
}
