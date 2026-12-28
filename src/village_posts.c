#include "village_posts.h"

#include <math.h>

#define POSTS 7           /* fewer than there is room for: a scene may set up its own */
#define FROM_MIDDLE_M 6.5f
#define TO_MIDDLE_M 27.0f
#define FROM_GATE_M 2.4f /* one stands on the way in, inside the gate */
#define APART_M 8.5f
#define FROM_WAY_M 1.35f  /* from the middle of the path to the foot; the lantern hangs nearer */
#define KEEPS_OFF_M 1.15f /* from the middle of any path */
#define FREE_M 0.55f
#define RANGE_M 32.0f
#define RANGE_HALF_M 2.6f
#define TARGETS_APART_M 1.7f
#define RANGE_RISES_M 0.7f /* no more to either side of the line of sight */
#define TARGETS_NEAREST_M 12.0f
#define TARGETS_FARTHEST_M 44.0f

typedef struct { /* what a shot at a target goes over */
    Vec2 target_m, way; /* way: unit, back to who shoots */
} Range;
static void stand_target(Village *village, Vec2 at, float faces_rad, const Terrain *terrain,
                         Colliders *colliders);
static bool is_open(const Village *village, MappedLand land, const Colliders *colliders,
                    const Range *range);
static bool may_stand(const Village *village, MappedLand land, const Colliders *colliders, Vec2 at);
static float way_gap_m(const Biomes *map, Vec2 at);

void village_posts_place(Village *village, MappedLand land, Colliders *colliders) {
    const Biomes *map = land.biomes;
    while (village->is_there && village->post_count < POSTS) {
        LanternPost best = { 0 };
        const bool by_gate = village->has_torii && village->post_count == 0;
        const Vec2 about = by_gate ? village->torii.at_m : village->middle_m;
        const float least_m = by_gate ? FROM_GATE_M : FROM_MIDDLE_M;
        const float gate_m = vec2_len(vec2_sub(village->torii.at_m, village->middle_m));
        float best_m = TO_MIDDLE_M;
        for (int32_t p = 0; p < PLACE_COUNT; p++) {
            const PathSpan span = map->paths[p];
            for (int32_t i = 2 * span.first; i < 2 * (span.first + span.count - 1); i++) {
                const Vec2 a = map->path_points[i / 2], b = map->path_points[i / 2 + 1];
                const Vec2 way = vec2_norm(vec2_sub(b, a));
                const float side = i & 1 ? 1 : -1;
                const Vec2 out = { -way.y * side, way.x * side };
                const Vec2 at = vec2_add(vec2_lerp(a, b, 0.5f), vec2_scale(out, FROM_WAY_M));
                const float far_m = vec2_len(vec2_sub(at, about));
                const bool is_inside = vec2_len(vec2_sub(at, village->middle_m)) < gate_m;
                if (far_m > least_m && far_m < best_m && (is_inside || !by_gate) &&
                    may_stand(village, land, colliders, at)) {
                    best_m = far_m;
                    best = (LanternPost){ .foot_m = at, .arm_rad = atan2f(-out.y, -out.x) };
                }
            }
        }
        if (best_m >= TO_MIDDLE_M) {
            return;
        }
        village_post_stand(village, best, land.terrain, colliders);
    }
}

void village_post_stand(Village *village, LanternPost post, const Terrain *terrain,
                        Colliders *colliders) {
    const VillageProp *what = &VILLAGE_LANTERN_POST;
    const Vec2 foot = post.foot_m;
    const Plot plot = { foot, what->half_m, post.arm_rad };
    const bool has_room = village->post_count < VILLAGE_POSTS_MAX;
    PlacedProp *prop = has_room ? village_add_prop(village, what, &plot) : NULL;
    if (!prop) {
        return;
    }
    const Shape pole = shape_post((Vec3){ foot.x, foot.y, terrain_height(terrain, foot.x, foot.y) },
                                  VILLAGE_POST_HALF_M, VILLAGE_POST_UP_M);
    const SurfaceProps wood = surface_of_timber(&what->timber);
    prop->first_collider = colliders_add(colliders, &pole, &wood);
    prop->end_collider = prop->first_collider + 1;
    post.prop = (int32_t)(prop - village->props);
    village->posts[village->post_count++] = post;
}

static bool may_stand(const Village *village, MappedLand land, const Colliders *colliders, Vec2 at) {
    ColliderId near;
    if (colliders_query_circle(colliders, at, FREE_M, &near, 1) > 0 ||
        !can_be_built_on(biomes_at(land.biomes, at.x, at.y)) ||
        way_gap_m(land.biomes, at) < KEEPS_OFF_M) {
        return false;
    }
    for (int32_t i = 0; i < village->post_count; i++) {
        if (vec2_len(vec2_sub(village->posts[i].foot_m, at)) < APART_M) {
            return false;
        }
    }
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        if (plot_gap(&house->walls, at) < house->eave_out_m + FREE_M) {
            return false;
        }
    }
    return true;
}

static float way_gap_m(const Biomes *map, Vec2 at) {
    float least_m = INFINITY;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        const PathSpan span = map->paths[p];
        for (int32_t i = span.first; i + 1 < span.first + span.count; i++) {
            const Vec2 a = map->path_points[i], way = vec2_sub(map->path_points[i + 1], a);
            const Vec2 off = vec2_sub(at, a);
            const float t = clampf(vec2_dot(off, way) / fmaxf(vec2_dot(way, way), 1e-6f), 0, 1);
            least_m = fminf(least_m, vec2_len(vec2_sub(off, vec2_scale(way, t))));
        }
    }
    return least_m;
}

Vec2 village_post_lamp_m(const LanternPost *post) {
    const Plot arm = { post->foot_m, { 0, 0 }, post->arm_rad };
    return plot_to_world(&arm, (Vec2){ VILLAGE_POST_ARM_M, 0 });
}

Vec3 village_post_hook(const LanternPost *post, const Terrain *terrain) {
    const Vec2 at = village_post_lamp_m(post);
    const float ground_m = terrain_height(terrain, post->foot_m.x, post->foot_m.y);
    return (Vec3){ at.x, at.y, ground_m + VILLAGE_POST_HOOK_M };
}

Vec3 village_post_flame(const LanternPost *post, const Terrain *terrain) {
    Vec3 at = village_post_hook(post, terrain);
    at.z -= VILLAGE_LANTERN_CORD_M + 0.5f * VILLAGE_LANTERN_TALL_M;
    return at;
}

void village_targets_stand(Village *village, MappedLand land, Colliders *colliders) {
    enum { TURNS = 24, WAYS = 16 };
    for (float far_m = TARGETS_NEAREST_M; far_m < TARGETS_FARTHEST_M; far_m += 2) {
        for (int32_t i = 0; i < TURNS * WAYS && village->is_there; i++) {
            const Vec2 off = vec2_rot((Vec2){ far_m, 0 }, TAU_F * (float)(i / WAYS) / TURNS);
            const Vec2 way = vec2_rot((Vec2){ 1, 0 }, TAU_F * (float)(i % WAYS) / WAYS);
            const Range range = { vec2_add(village->middle_m, off), way };
            if (!is_open(village, land, colliders, &range)) {
                continue;
            }
            const Vec2 aside = { -way.y, way.x };
            for (int32_t n = 0; n < VILLAGE_TARGETS; n++) {
                const float at_m = TARGETS_APART_M * ((float)n - 0.5f * (VILLAGE_TARGETS - 1));
                stand_target(village, vec2_add(range.target_m, vec2_scale(aside, at_m)),
                             atan2f(way.y, way.x), land.terrain, colliders);
            }
            return;
        }
    }
}

/* nothing solid, no water and no hill in between; open country all the way */
static bool is_open(const Village *village, MappedLand land, const Colliders *colliders,
                    const Range *range) {
    const Vec2 aside = { -range->way.y, range->way.x };
    const float from_m =
        terrain_height(land.terrain, range->target_m.x, range->target_m.y);
    const Vec2 stands = vec2_add(range->target_m, vec2_scale(range->way, RANGE_M));
    const float to_m = terrain_height(land.terrain, stands.x, stands.y);
    for (float along_m = -1; along_m < RANGE_M; along_m += 1) {
        for (int32_t side = -1; side <= 1; side++) {
            const Vec2 at = vec2_add(vec2_add(range->target_m, vec2_scale(range->way, along_m)),
                                     vec2_scale(aside, RANGE_HALF_M * (float)side));
            const float line_m = lerpf(from_m, to_m, along_m / RANGE_M);
            const Biome here = biomes_at(land.biomes, at.x, at.y);
            ColliderId near;
            if ((here != BIOME_MEADOW && here != BIOME_VILLAGE) ||
                village_covers(village, at, 0.6f) ||
                colliders_query_circle(colliders, at, 0.8f, &near, 1) > 0 ||
                fabsf(terrain_height(land.terrain, at.x, at.y) - line_m) > RANGE_RISES_M) {
                return false;
            }
        }
    }
    return way_gap_m(land.biomes, range->target_m) > KEEPS_OFF_M + 2 * TARGETS_APART_M;
}

/* the front of a prop is at -y */
static void stand_target(Village *village, Vec2 at, float faces_rad, const Terrain *terrain,
                         Colliders *colliders) {
    const VillageProp *what = &VILLAGE_STRAW_TARGET;
    const Plot plot = { at, what->half_m, faces_rad + PI_F / 2 };
    PlacedProp *prop = village_add_prop(village, what, &plot);
    if (!prop) {
        return;
    }
    const SurfaceProps wood = surface_of_timber(&what->timber);
    const Vec2 along = vec2_rot((Vec2){ what->half_m.x - what->half_m.y, 0 }, plot.turn_rad);
    enum { POSTS_OF_ONE = 5 };
    prop->first_collider = colliders->id_end;
    for (int32_t i = 0; i < POSTS_OF_ONE; i++) {
        const Vec2 foot = vec2_add(at, vec2_scale(along, 2 * (float)i / (POSTS_OF_ONE - 1) - 1));
        const Vec3 ground = { foot.x, foot.y, terrain_height(terrain, foot.x, foot.y) };
        const Shape post = shape_post(ground, what->half_m.y, what->tall_m);
        colliders_add(colliders, &post, &wood);
    }
    prop->end_collider = colliders->id_end;
}
