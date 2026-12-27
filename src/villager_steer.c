#include "villager_steer.h"

#include <math.h>

#define ROOM_M 1.6f     /* from here on they give way to each other */
#define KEEP_OFF_M 0.8f /* and nobody comes nearer than this by himself */
#define ASIDE 0.9f      /* of the pace, to the left: as those pass who wear a sword on that side */
#define NEAR_POINT_M 1.0f
#define BRAKES_MPS2 1.2f   /* what is left of the push of his feet while he also turns aside */
#define BEFORE_HER_M 0.6f  /* from her middle to his: he stops here at the latest */

static Vec2 room_from(const Villager *v, Vec3 other, bool stays, Vec2 vel);

/* ponytail: straight to the next point of the path. The steering of the animals (ANI-01) can take
 * this function's place: what it returns is the only thing the rest knows of paths. */
Vec2 villager_along_path(Villager *v, float pace) {
    const Vec2 to = v->path.points[v->next];
    const VillagerWay way = villager_way_to(v, (Vec3){ to.x, to.y, 0 });
    if (way.m < NEAR_POINT_M) {
        villager_next_point(v);
    }
    /* first he turns, then he goes */
    const float ahead = way.to.x * cosf(v->heading_rad) + way.to.y * sinf(v->heading_rad);
    return vec2_scale(way.to, pace * clampf(0.3f + ahead, 0.15f, 1));
}

void villager_next_point(Villager *v) {
    if (v->next + v->along < 0 || v->next + v->along >= v->path.count) {
        v->along = -v->along;
    }
    v->next += v->along;
}

int32_t villager_nearest_point(const VillagerPath *path, Vec2 at_m) {
    int32_t best = 0;
    for (int32_t i = 1; i < path->count; i++) {
        if (vec2_len(vec2_sub(path->points[i], at_m)) <
            vec2_len(vec2_sub(path->points[best], at_m))) {
            best = i;
        }
    }
    return best;
}

Vec2 villager_with_room(const Villagers *all, const Villager *v, const HerSigns *her, Vec2 vel) {
    Vec2 sum = vel;
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *other = &all->all[i];
        if (other != v && !other->sleeps && other->day.stage != DAY_INSIDE) {
            const bool stays = other->day.stage == DAY_THERE;
            sum = vec2_add(sum, room_from(v, other->body.pos, stays, vel));
        }
    }
    if (her) {
        sum = vec2_add(sum, room_from(v, her->pos, her->stands, vel));
    }
    const float most = fmaxf(vec2_len(vel), BACK_MPS), speed = vec2_len(sum);
    return speed > most ? vec2_scale(sum, most / speed) : sum;
}

/* To the left past whoever is ahead, and straight away from whoever is too near. One who stays where
 * he is, on a bench perhaps, or she who just stands there, is passed on the side one is on: behind
 * them there may be no way out. */
static Vec2 room_from(const Villager *v, Vec3 other, bool stays, Vec2 vel) {
    const VillagerWay way = villager_way_to(v, other);
    const float pace = vec2_len(vel);
    if (way.m >= ROOM_M) {
        return (Vec2){ 0, 0 };
    }
    Vec2 room = { 0, 0 };
    if (pace > 0 && vec2_dot(way.to, vel) > 0.2f * pace) {
        const float aside = ASIDE * (1 - way.m / ROOM_M) + 0.3f;
        const bool is_left_of_me = vel.x * way.to.y - vel.y * way.to.x > 0;
        const float left = stays && is_left_of_me ? -aside : aside;
        room = (Vec2){ -vel.y * left, vel.x * left };
    }
    const float near = fmaxf(1 - way.m / KEEP_OFF_M, 0);
    return vec2_sub(room, vec2_scale(way.to, 2 * BACK_MPS * near));
}

Vec2 villager_not_into_her(const Villager *v, const HerSigns *her, Vec2 vel) {
    if (!her->is_there) {
        return vel;
    }
    const VillagerWay way = villager_way_to(v, her->pos);
    const float may_mps = sqrtf(2 * BRAKES_MPS2 * fmaxf(way.m - BEFORE_HER_M, 0));
    const float over_mps = fmaxf(vec2_dot(vel, way.to) - may_mps, 0);
    return vec2_sub(vel, vec2_scale(way.to, over_mps));
}

VillagerWay villager_way_to(const Villager *v, Vec3 to) {
    const Vec2 off = { to.x - v->body.pos.x, to.y - v->body.pos.y };
    const float m = vec2_len(off);
    return m > 1e-4f ? (VillagerWay){ vec2_scale(off, 1 / m), m } : (VillagerWay){ { 1, 0 }, 0 };
}
