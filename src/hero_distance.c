#include "hero_distance.h"

#include <math.h>

#include "clock.h"

/* From the middle of her to what she cuts at: there the outer third of the blade meets it. */
#define CUT_ROOM_M 0.8f
#define SLACK_M 0.05f  /* she does not step back for less */
#define BACK_MPS 4.0f  /* she would, had she the way: it is the push of her feet that counts */
#define PUSH_MPS2 6.0f /* what they have on dry grass, less a little */
#define PALM_M 0.05f   /* more than her hands reach out */
/* what is in the way is looked for between her knees and her shoulders */
#define PROBE_RADIUS_M 0.1f
#define PROBE_FROM_M 0.5f
#define PROBE_TO_M 1.4f
#define SQUARE_COS 0.9f /* a key less than 26 degrees off does not slide her round a post */
#define INTO_COS 0.5f
/* She steps only where the ground holds her, and ends so far from where it would not: it falls off
 * no steeper than this, looked at every so many metres. */
#define HOLDS_SLOPE 0.6f
#define EDGE_M 0.3f
#define LOOKS_EVERY_M 0.1f

typedef struct {
    float room_m; /* from the middle of her, or as far as was asked */
    Vec2 into;    /* it, a unit vector; 0 when nothing is there */
} Ahead;

static void keep_off(const Swordswoman *she, const Colliders *colliders, Vec2 move);
static bool lacks_room(const Swordswoman *she, float room_m, float goes_mps);
static void take_step(const Swordswoman *she, const EntitySurroundings *around, Vec2 way);
static Ahead look_ahead(const Entity *body, const Colliders *colliders, Vec2 way, float up_to_m);
static float holds_her_m(const Entity *body, const EntitySurroundings *around, Vec2 way,
                         float up_to_m);
static float ground_near(const EntitySurroundings *around, Vec3 at);
static float speed_along(const Entity *body, Vec2 way);

Input hero_keep_distance(const Swordswoman *she, const EntitySurroundings *around,
                         const Input *in) {
    Input hers = *in;
    if (!she->body->grounded || she->sword->move == MOVE_SHEATHED) {
        return hers;
    }
    keep_off(she, around->colliders, in->move);
    const Vec2 ahead = { cosf(she->legs->facing_rad), sinf(she->legs->facing_rad) };
    const float goes_mps = speed_along(she->body, ahead);
    const float coast_m = fmaxf(hero_coast_m(goes_mps), 0);
    const float step_m = hero_sword_step_m(she->sword);
    const float up_to_m = CUT_ROOM_M + step_m + coast_m;
    const float room_m = look_ahead(she->body, around->colliders, ahead, up_to_m).room_m;
    const float spare_m = room_m - coast_m - CUT_ROOM_M; /* once she has come to a stop */
    const bool is_near = spare_m < -SLACK_M;
    if (lacks_room(she, room_m, goes_mps)) {
        hero_sword_wait(she->sword, goes_mps);
    }
    if (is_near && vec2_dot(in->move, ahead) > INTO_COS * vec2_len(in->move)) {
        hers.move = (Vec2){ 0, 0 };
    }
    /* in the blow itself she stands */
    if (is_near && (hero_sword_reach(she->sword).far_m > 0 || !hero_sword_in_cut(she->sword))) {
        take_step(she, around, vec2_scale(ahead, spare_m));
    } else if (step_m > 0 && spare_m > 0) {
        take_step(she, around, vec2_scale(ahead, fminf(step_m, spare_m)));
    }
    return hers;
}

/* The keys bring her no nearer to what they point at; along it they do. */
static void keep_off(const Swordswoman *she, const Colliders *colliders, Vec2 move) {
    const Vec2 way = vec2_norm(move);
    const float coast_m = fmaxf(hero_coast_m(speed_along(she->body, way)), 0);
    /* it may be so far along the way and still be near, straight across */
    const float up_to_m = CUT_ROOM_M / INTO_COS + coast_m;
    const Ahead it = look_ahead(she->body, colliders, way, up_to_m);
    const float square = vec2_dot(it.into, way);
    if (square > 0 && (it.room_m - coast_m) * square < CUT_ROOM_M) {
        hero_keep_off(she->legs, square > SQUARE_COS ? way : it.into);
    }
}

/* Would her hands run into it while they are furthest out, if she pushes back from now on? */
static bool lacks_room(const Swordswoman *she, float room_m, float goes_mps) {
    const SwordReach reach = hero_sword_reach(she->sword);
    const float nearest_s = clampf(goes_mps / PUSH_MPS2, reach.from_s, reach.to_s);
    const float goes_m = (goes_mps - 0.5f * PUSH_MPS2 * nearest_s) * nearest_s;
    return reach.far_m > 0 && room_m - goes_m < reach.far_m + PALM_M;
}

static void take_step(const Swordswoman *she, const EntitySurroundings *around, Vec2 way) {
    const Vec2 ahead = { cosf(she->legs->facing_rad), sinf(she->legs->facing_rad) };
    const Vec2 to = vec2_norm(way);
    const float asked_m = vec2_len(way);
    const float held_m = holds_her_m(she->body, around, to, asked_m + EDGE_M) - EDGE_M;
    const float pace_mps = vec2_dot(to, ahead) < 0 ? BACK_MPS : HERO_WALK_MPS;
    hero_take_step(she->legs, vec2_scale(to, clampf(held_m, 0, asked_m)), pace_mps);
}

static Ahead look_ahead(const Entity *body, const Colliders *colliders, Vec2 way, float up_to_m) {
    const Vec3 from = { body->pos.x, body->pos.y, body->pos.z + PROBE_FROM_M };
    const ShapePath path = { from, { up_to_m * way.x, up_to_m * way.y, 0 }, PROBE_RADIUS_M };
    ColliderHit hit;
    if (!colliders_sweep(colliders, &path, PROBE_TO_M - PROBE_FROM_M, &hit)) {
        return (Ahead){ up_to_m, { 0, 0 } };
    }
    return (Ahead){ hit.share * up_to_m + PROBE_RADIUS_M,
                    vec2_norm((Vec2){ -hit.normal.x, -hit.normal.y }) };
}

/* how far that way the ground does not fall off too steeply, over a kerb neither */
static float holds_her_m(const Entity *body, const EntitySurroundings *around, Vec2 way,
                         float up_to_m) {
    Vec3 at = body->pos;
    for (float gone_m = 0; gone_m < up_to_m; gone_m += LOOKS_EVERY_M) {
        at.x += LOOKS_EVERY_M * way.x;
        at.y += LOOKS_EVERY_M * way.y;
        const float ground_m = ground_near(around, at);
        if (ground_m < at.z - LOOKS_EVERY_M * HOLDS_SLOPE) {
            return gone_m;
        }
        at.z = ground_m;
    }
    return up_to_m;
}

/* the terrain, or the top of what stands on it if that is about as high as `at` */
static float ground_near(const EntitySurroundings *around, Vec3 at) {
    const ShapePath down = { { at.x, at.y, at.z + LOOKS_EVERY_M },
                             { 0, 0, -2 * LOOKS_EVERY_M },
                             0 };
    const float terrain_m = terrain_height(around->terrain, at.x, at.y);
    ColliderHit hit;
    return colliders_sweep(around->colliders, &down, 0, &hit)
               ? fmaxf(terrain_m, down.from.z + hit.share * down.by.z)
               : terrain_m;
}

static float speed_along(const Entity *body, Vec2 way) {
    return body->vel.x * way.x + body->vel.y * way.y;
}
