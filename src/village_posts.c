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
