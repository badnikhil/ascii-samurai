#include "horse_way.h"

#include <math.h>
#include <stdlib.h>

#define POST_M 2.0f
#define REACH 40 /* posts to each side of her */
#define SIDE (2 * REACH + 1)
#define NONE (-1)
#define WADES_M 0.8f
#define STEEPEST 0.5f
#define CLEAR_M 0.8f    /* of its middle: trunks and walls */
#define STEPS_OVER_M 0.5f
#define BESIDE_HER_M 2.5f /* she may stand at a wall */
#define AFAR_POSTS 22
#define AFAR_LEAST 14
#define HER_EYE_M 1.6f
#define HORSE_HIGH_M 1.8f
#define HORSE_HALF_M 1.2f /* of its length */
#define LOOKS_EVERY_M 3.0f

typedef struct {
    MappedLand land;
    const Colliders *colliders;
    Vec2 middle;               /* she is there */
    int16_t next[SIDE * SIDE]; /* the post after it on the way to her; NONE: no way is known */
    int16_t order[SIDE * SIDE]; /* the posts as they were reached, the nearest to the end first */
    int32_t reached;
    int32_t end; /* the post where all these ways end: hers, or the nearest a horse gets to */
} WayNet;

static Vec2 post_at(const WayNet *net, int32_t post) {
    return (Vec2){ net->middle.x + POST_M * (float)(post % SIDE - REACH),
                   net->middle.y + POST_M * (float)(post / SIDE - REACH) };
}

static float height_at(const WayNet *net, Vec2 at) {
    return terrain_height(net->land.terrain, at.x, at.y);
}

/* could it stand there? */
static bool is_open(const WayNet *net, Vec2 at, float ground_m) {
    const Terrain *t = net->land.terrain;
    if (at.x < POST_M || at.y < POST_M || at.x > t->last_x_m - POST_M || at.y > t->last_y_m - POST_M) {
        return false;
    }
    if (biomes_water_level_m(net->land.biomes, t, at) - ground_m > WADES_M) {
        return false;
    }
    if (vec2_len(vec2_sub(at, net->middle)) < BESIDE_HER_M) {
        return true;
    }
    ColliderId near[8];
    const int32_t count = colliders_query_circle(net->colliders, at, CLEAR_M, near, 8);
    for (int32_t i = 0; i < count; i++) {
        if (colliders_get(net->colliders, near[i])->shape.z1 > ground_m + STEPS_OVER_M) {
            return false;
        }
    }
    return true;
}

/* from one post to the next, by way of the middle between them */
static bool can_step(const WayNet *net, Vec2 from, Vec2 to) {
    const Vec2 middle = vec2_lerp(from, to, 0.5f);
    const float most_m = STEEPEST * 0.5f * vec2_len(vec2_sub(to, from));
    const float middle_m = height_at(net, middle), to_m = height_at(net, to);
    return fabsf(middle_m - height_at(net, from)) <= most_m && fabsf(to_m - middle_m) <= most_m &&
           is_open(net, to, to_m) && is_open(net, middle, middle_m);
}

/* outwards from the end, post by post (breadth first): so the first way to a post is a shortest one */
static void spread_from(WayNet *net, int32_t end) {
    static const int32_t DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 }, DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
    net->end = end;
    net->next[end] = net->order[0] = (int16_t)end;
    net->reached = 1;
    for (int32_t i = 0; i < net->reached; i++) {
        const int32_t here = net->order[i];
        for (int32_t k = 0; k < 8; k++) {
            const int32_t col = here % SIDE + DX[k], row = here / SIDE + DY[k];
            const int32_t there = col + row * SIDE;
            if (col < 0 || row < 0 || col >= SIDE || row >= SIDE || net->next[there] != NONE) {
                continue;
            }
            if (can_step(net, post_at(net, here), post_at(net, there))) {
                net->next[there] = (int16_t)here;
                net->order[net->reached++] = (int16_t)there;
            }
        }
    }
}

static int32_t posts_to_end(const WayNet *net, int32_t post) {
    int32_t count = 0;
    for (; net->next[post] != post; post = net->next[post]) {
        count++;
    }
    return count;
}

/* Is this the piece of land that is asked for: does it hold the post `from`, or, when that is NONE, is
 * it wide enough to come from afar? */
static bool holds(const WayNet *net, int32_t from) {
    return from != NONE ? net->next[from] != NONE
                        : posts_to_end(net, net->order[net->reached - 1]) >= AFAR_LEAST;
}

/* Ways to her; and where trunks, water or a cliff shut her in, to the post nearest to her on the land
 * that is asked for. No post is reached twice, so this costs no more than one spread over the net. */
static bool spread(WayNet *net, int32_t from) {
    for (int32_t i = 0; i < SIDE * SIDE; i++) {
        net->next[i] = NONE;
    }
    for (int32_t ring = 0; ring <= REACH; ring++) {
        for (int32_t post = 0; post < SIDE * SIDE; post++) {
            const int32_t dx = abs(post % SIDE - REACH), dy = abs(post / SIDE - REACH);
            const Vec2 at = post_at(net, post);
            if ((dx > dy ? dx : dy) != ring || net->next[post] != NONE ||
                !is_open(net, at, height_at(net, at))) {
                continue;
            }
            spread_from(net, post);
            if (holds(net, from)) {
                return true;
            }
        }
    }
    return false;
}

/* false when it has more posts than there is room for */
static bool write_way(const WayNet *net, int32_t from, HorseWay *out) {
    *out = (HorseWay){ 0 };
    for (int32_t post = from; net->next[post] != post; post = net->next[post]) {
        if (out->count == HORSE_WAY_POINTS - 1) {
            return false;
        }
        out->point[out->count++] = post_at(net, post);
    }
    out->point[out->count++] = post_at(net, net->end); /* hers is right where she is */
    out->ends_short = net->end != REACH + REACH * SIDE;
    return true;
}

/* can she not see that place: is a rise of the land, a wall or a trunk before it? */
static bool is_covered(const WayNet *net, Vec3 eye, Vec3 place) {
    const Vec3 way = vec3_sub(place, eye);
    const int32_t steps = (int32_t)(vec3_len(way) / LOOKS_EVERY_M);
    for (int32_t i = 1; i < steps; i++) {
        const Vec3 on = vec3_add(eye, vec3_scale(way, (float)i / (float)steps));
        if (height_at(net, (Vec2){ on.x, on.y }) > on.z) {
            return true;
        }
    }
    ColliderHit hit;
    return colliders_sweep(net->colliders, &(ShapePath){ .from = eye, .by = way }, 0, &hit);
}

/* the whole horse, from its head to its tail, whichever way it stands */
static bool is_hidden(const WayNet *net, Vec2 at) {
    const Vec3 eye = { net->middle.x, net->middle.y, height_at(net, net->middle) + HER_EYE_M };
    const Vec2 way = vec2_norm(vec2_sub(at, net->middle)), across = { -way.y, way.x };
    for (int32_t i = -1; i <= 1; i++) {
        const Vec2 part = vec2_add(at, vec2_scale(across, HORSE_HALF_M * (float)i));
        if (!is_covered(net, eye, (Vec3){ part.x, part.y, height_at(net, at) + HORSE_HIGH_M })) {
            return false;
        }
    }
    return true;
}

/* the nearest post where it could stand; NONE when it is off the net or shut in */
static int32_t open_post_near(const WayNet *net, Vec2 at) {
    const int32_t col = REACH + (int32_t)roundf((at.x - net->middle.x) / POST_M);
    const int32_t row = REACH + (int32_t)roundf((at.y - net->middle.y) / POST_M);
    int32_t nearest = NONE;
    for (int32_t y = row - 1; y <= row + 1; y++) {
        for (int32_t x = col - 1; x <= col + 1; x++) {
            const int32_t post = x + y * SIDE;
            if (x < 0 || y < 0 || x >= SIDE || y >= SIDE ||
                !is_open(net, post_at(net, post), height_at(net, post_at(net, post)))) {
                continue;
            }
            if (nearest == NONE || vec2_len(vec2_sub(post_at(net, post), at)) <
                                       vec2_len(vec2_sub(post_at(net, nearest), at))) {
                nearest = post;
            }
        }
    }
    return nearest;
}

bool horse_way_find(HorseWay *out, MappedLand land, const Colliders *colliders, Vec2 from_m,
                    Vec2 to_m) {
    WayNet net = { .land = land, .colliders = colliders, .middle = to_m };
    const int32_t from = open_post_near(&net, from_m);
    return from != NONE && spread(&net, from) && write_way(&net, from, out);
}

bool horse_way_from_afar(HorseWay *out, MappedLand land, const Colliders *colliders, Vec2 to_m,
                         float faces_rad) {
    WayNet net = { .land = land, .colliders = colliders, .middle = to_m };
    if (!spread(&net, NONE)) {
        return false;
    }
    const Vec2 faces = { cosf(faces_rad), sinf(faces_rad) };
    int32_t farthest = net.end, behind_her = NONE;
    for (int32_t i = 0; i < net.reached; i += 7) { /* one of seven is enough to find a hollow */
        const int32_t post = net.order[i], posts = posts_to_end(&net, post);
        if (posts >= HORSE_WAY_POINTS - 1) {
            break;
        }
        if (posts >= AFAR_POSTS && is_hidden(&net, post_at(&net, post))) {
            return write_way(&net, post, out);
        }
        farthest = post;
        if (vec2_dot(vec2_sub(post_at(&net, post), to_m), faces) < 0 && posts >= AFAR_LEAST) {
            behind_her = post;
        }
    }
    return write_way(&net, behind_her != NONE ? behind_her : farthest, out);
}
