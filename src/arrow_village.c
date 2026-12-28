#include "arrow_village.h"

#include <math.h>

#include "village_faces.h"
#include "village_posts.h"

#define REACH_MORE_M 0.7f /* a roof or an arm goes so far beyond the ground a prop takes */
#define TALLEST_M 3.5f
#define CORD_NEAR_M 0.026f /* half the cord and half the head of the arrow */
#define FLAME_WIDE_M 0.04f
#define FLAME_TALL_M 0.09f
#define WALL_NEAR_M 0.6f /* a post of a wall stands so near to its face */

typedef struct {
    Vec3 from, by;
    VillageHit *best;
    bool any;
    const WoodPiece *piece; /* whose faces come next, or NULL */
} Way;

/* Moeller and Trumbore 1997, from both sides */
static bool meets_triangle(const Way *way, Vec3 a, Vec3 b, Vec3 c, float *out_share) {
    const Vec3 ab = vec3_sub(b, a), ac = vec3_sub(c, a), p = vec3_cross(way->by, ac);
    const float det = vec3_dot(ab, p);
    if (fabsf(det) < 1e-9f) {
        return false;
    }
    const Vec3 off = vec3_sub(way->from, a), q = vec3_cross(off, ab);
    const float u = vec3_dot(off, p) / det, v = vec3_dot(way->by, q) / det;
    *out_share = vec3_dot(ac, q) / det;
    return u >= 0 && v >= 0 && u + v <= 1 && *out_share >= 0 && *out_share <= 1;
}

static void meet_face(Way *way, const Vec3 corner[4], uint8_t stuff, int32_t prop) {
    float share;
    if (stuff == FACE_DARK || stuff == FACE_LEAF ||
        (!meets_triangle(way, corner[0], corner[1], corner[2], &share) &&
         !meets_triangle(way, corner[1], corner[3], corner[2], &share)) ||
        (way->any && share >= way->best->share)) {
        return;
    }
    const Vec3 normal = vec3_norm(
        vec3_cross(vec3_sub(corner[1], corner[0]), vec3_sub(corner[2], corner[0])));
    const float side = vec3_dot(normal, way->by) > 0 ? -1 : 1;
    *way->best = (VillageHit){ share, prop, stuff, vec3_scale(normal, side), way->piece };
    way->any = true;
}

/* does the way come within reach_m of an upright line through `at`? */
static bool comes_near(const Way *way, Vec2 at, float reach_m) {
    const Vec2 by = { way->by.x, way->by.y }, off = { at.x - way->from.x, at.y - way->from.y };
    const float share = clampf(vec2_dot(off, by) / fmaxf(vec2_dot(by, by), 1e-9f), 0, 1);
    return vec2_len(vec2_sub(off, vec2_scale(by, share))) < reach_m;
}

static void meet_whole_prop(Way *way, const Sim *sim, int32_t prop) {
    VillageFace faces[WOOD_FACES_MAX];
    const PlacedProp *placed = &sim->village.props[prop];
    VillageLook built = { .faces = faces, .room = WOOD_FACES_MAX, .at = way->from };
    prop_add_faces(&built, placed, &sim->terrain);
    Way from_here = { { 0, 0, 0 }, way->by, way->best, way->any, NULL }; /* as the faces count */
    for (int32_t i = 0; i < built.face_count - built.cut_count; i++) {
        meet_face(&from_here, faces[i].corner, faces[i].stuff, prop);
    }
    way->any = from_here.any;
}

static void meet_piece(Way *way, const Wood *wood, const WoodPiece *piece) {
    way->piece = piece;
    for (int32_t i = 0; i < piece->face_count; i++) {
        Vec3 corner[4];
        for (int32_t k = 0; k < 4; k++) {
            corner[k] = vec3_add(wood->origin,
                                 wood_from_piece(piece, face_part_corner(&piece->faces[i], k)));
        }
        meet_face(way, corner, piece->faces[i].face.stuff, piece->prop);
    }
}

bool arrow_meets_prop(const Sim *sim, Vec3 from, Vec3 by, VillageHit *out) {
    Way way = { from, by, out, false, NULL };
    const Village *village = &sim->village;
    for (int32_t i = 0; i < village->prop_count; i++) {
        const Plot *plot = &village->props[i].plot;
        if (!sim->wood.props_gone[i] &&
            comes_near(&way, plot->at_m, vec2_len(plot->half_m) + REACH_MORE_M) &&
            from.z < terrain_height(&sim->terrain, plot->at_m.x, plot->at_m.y) + TALLEST_M) {
            meet_whole_prop(&way, sim, i);
        }
    }
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        const Vec2 at = { sim->wood.origin.x + piece->at.x, sim->wood.origin.y + piece->at.y };
        if (piece->face_count > 0 && comes_near(&way, at, piece->reach_m)) {
            meet_piece(&way, &sim->wood, piece);
        }
    }
    return way.any;
}

/* Which bay of a wall is it? As HouseWall and HouseBay count, from left to right from outside. */
static bool is_paper_at(const House *house, HouseWall wall, Vec2 local) {
    const Vec2 half = house->walls.half_m;
    const bool is_long = wall == WALL_FRONT || wall == WALL_BACK;
    const float along = wall == WALL_FRONT   ? local.x
                        : wall == WALL_RIGHT ? local.y
                        : wall == WALL_BACK  ? -local.x
                                             : -local.y;
    const float wide = is_long ? half.x : half.y;
    const int32_t bays = is_long ? house->bays_x : house->bays_y;
    const int32_t bay = (int32_t)clampf((along + wide) / (2 * wide) * (float)bays, 0,
                                        (float)(bays - 1));
    return house->bay[wall][bay] == BAY_PAPER;
}

static void meet_walls(Way *way, const House *house) {
    static const struct { HouseWall wall; Vec2 out; } WALLS[WALL_COUNT] = {
        { WALL_FRONT, { 0, -1 } }, { WALL_RIGHT, { 1, 0 } },
        { WALL_BACK, { 0, 1 } },   { WALL_LEFT, { -1, 0 } },
    };
    const Vec2 from = plot_to_local(&house->walls, (Vec2){ way->from.x, way->from.y });
    const Vec2 by = vec2_rot((Vec2){ way->by.x, way->by.y }, -house->walls.turn_rad);
    const Vec2 half = house->walls.half_m;
    for (int32_t i = 0; i < WALL_COUNT; i++) {
        const Vec2 out = WALLS[i].out;
        const float goes = vec2_dot(by, out), off = vec2_dot(from, out);
        const float share = (fabsf(vec2_dot(half, out)) - off) / goes;
        /* also from the room, for one that came in through paper */
        if (goes == 0 || share < 0 || share > 1 || (way->any && share >= way->best->share)) {
            continue;
        }
        const Vec2 at = vec2_add(from, vec2_scale(by, share));
        const float z = way->from.z + share * way->by.z;
        if (fabsf(at.x) > half.x + 1e-3f || fabsf(at.y) > half.y + 1e-3f || z < house->ground_m ||
            z > house->wall_top_m) {
            continue;
        }
        const Vec2 back =
            vec2_rot(vec2_scale(out, goes < 0 ? 1.0f : -1.0f), house->walls.turn_rad);
        *way->best = (VillageHit){ share, -1,
                                   is_paper_at(house, WALLS[i].wall, at) ? FACE_PAPER : FACE_BOARDS,
                                   { back.x, back.y, 0 }, NULL };
        way->any = true;
    }
}

/* unit: out of the slope there */
static Vec3 square_to_roof(const House *house, Vec3 at) {
    const float step_m = 0.05f;
    const Vec2 on = plot_to_local(&house->walls, (Vec2){ at.x, at.y });
    const float here_m = house_slopes_m(house, on);
    const Vec2 rises = { house_slopes_m(house, (Vec2){ on.x + step_m, on.y }) - here_m,
                         house_slopes_m(house, (Vec2){ on.x, on.y + step_m }) - here_m };
    const Vec2 out = vec2_rot(vec2_scale(rises, -1 / step_m), house->walls.turn_rad);
    return vec3_norm((Vec3){ out.x, out.y, 1 });
}

/* it comes down through the thatch */
static void meet_roof(Way *way, const Sim *sim, const House *house) {
    enum { LOOKS = 8 };
    float over_m = 0;
    for (int32_t i = 0; i <= LOOKS; i++) {
        const float share = (float)i / LOOKS, was_m = over_m;
        const Vec3 at = vec3_add(way->from, vec3_scale(way->by, share));
        over_m = at.z - house_roof_m(house, (Vec2){ at.x, at.y });
        if (i == 0 || was_m <= 0 || over_m > 0 || !isfinite(was_m)) {
            continue;
        }
        const float meets = share - (1 - was_m / (was_m - over_m)) / LOOKS;
        if (!roof_fires_is_open(&sim->roof_fires, (Vec2){ at.x, at.y }) &&
            (!way->any || meets < way->best->share)) {
            *way->best = (VillageHit){ meets, -1, FACE_THATCH, square_to_roof(house, at), NULL };
            way->any = true;
        }
    }
}

bool arrow_meets_house(const Sim *sim, Vec3 from, Vec3 by, VillageHit *out) {
    Way way = { from, by, out, false, NULL };
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const House *house = &sim->village.houses[i];
        const float reach_m = vec2_len(house->walls.half_m) + house->eave_out_m;
        if (comes_near(&way, house->walls.at_m, reach_m)) {
            meet_walls(&way, house);
            meet_roof(&way, sim, house);
        }
    }
    return way.any;
}

bool arrow_knows_collider(const Sim *sim, ColliderId id) {
    const Village *village = &sim->village;
    bool knows = false;
    for (int32_t i = 0; i < village->prop_count && !knows; i++) {
        const PlacedProp *prop = &village->props[i];
        knows = id >= prop->first_collider && id < prop->end_collider;
    }
    for (int32_t i = 0; i < wood_count(&sim->wood) && !knows; i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        for (int32_t k = 0; k < piece->block_count && !knows; k++) {
            knows = piece->blocks[k] == id;
        }
    }
    const Collider *solid = colliders_get(&sim->colliders, id);
    for (int32_t i = 0; i < village->house_count && !knows && village_owns(village, id); i++) {
        const House *house = &village->houses[i];
        knows = fabsf(plot_gap(&house->walls, solid->shape.at)) < WALL_NEAR_M &&
                solid->shape.z1 >= house->wall_top_m - 0.01f;
    }
    return knows;
}

/* how near the way comes to an upright line through `at`, and its height there */
static float passes_by_m(Vec3 from, Vec3 by, Vec3 at, float *out_z) {
    const Vec2 way = { by.x, by.y }, off = { at.x - from.x, at.y - from.y };
    const float share = vec2_dot(off, way) / fmaxf(vec2_dot(way, way), 1e-9f);
    if (share < 0 || share > 1) {
        return INFINITY;
    }
    *out_z = from.z + share * by.z;
    return vec2_len(vec2_sub(off, vec2_scale(way, share)));
}

int32_t arrow_meets_cord(const Sim *sim, Vec3 from, Vec3 by) {
    for (int32_t i = 0; i < sim->village.post_count; i++) {
        const LanternPost *post = &sim->village.posts[i];
        const Vec3 hook = village_post_hook(post, &sim->terrain);
        float z = 0;
        if (!sim->wood.props_cut[post->prop] && passes_by_m(from, by, hook, &z) < CORD_NEAR_M &&
            z < hook.z && z > hook.z - VILLAGE_LANTERN_CORD_M) {
            return i;
        }
    }
    return -1;
}

const LanternPost *arrow_post_of(const Village *village, int32_t prop) {
    for (int32_t i = 0; i < village->post_count; i++) {
        if (village->posts[i].prop == prop) {
            return &village->posts[i];
        }
    }
    return NULL;
}

bool arrow_meets_flame(const Sim *sim, int32_t prop, Vec3 from, Vec3 by) {
    const LanternPost *post = arrow_post_of(&sim->village, prop);
    if (!post || sim->wood.props_cut[prop]) {
        return false;
    }
    const Vec3 flame = village_post_flame(post, &sim->terrain);
    float z = 0;
    return passes_by_m(from, by, flame, &z) < FLAME_WIDE_M && fabsf(z - flame.z) < FLAME_TALL_M;
}
