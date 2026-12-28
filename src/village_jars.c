#include "village_jars.h"

#include <math.h>

#include "village_faces.h"

#define JAR_SIDES 12
#define JAR_RINGS 7
#define WATER_BELOW_RIM_M 0.05f
#define GLAZED_MOST 0.45f /* VillageFace.glow of clay: how high on the jar; above a half: inside */

#define ROW_OFF_M 2.35f /* from the middle of the well to that of the row beside it */
#define ROW_APART_M 0.49f
#define FOURTH_OFF_M 2.6f /* from the middle of the row, along it */
#define ROW_FROM_WAY_M 1.0f
#define OPEN_BELOW_M 1.8f
#define OPEN_BELOW_HALF_M 1.4f
#define ROOM_M 0.42f    /* round a jar: nothing else is solid there */
#define BESIDE_WALL_M 0.42f
#define SAKE_APART_M 0.29f

#define LANTERNS 3
#define LANTERN_ASIDE_M 1.35f /* of the middle of a path */
#define LANTERN_NEAREST_M 4.0f /* to the middle of the village, */
#define LANTERN_FARTHEST_M 24.0f
#define LANTERNS_APART_M 9.0f /* and to one another */
#define PATH_POINTS_MOST 24    /* of a path, from its end in the middle on: farther out no lantern stands */
#define UNDER_TREE_M 5.6f     /* the first one stands so near to a tall tree */
#define TALL_TREE_M 7.0f

typedef struct {
    float up, wide; /* shares of its height and of its broadest radius */
} JarRing;

static const JarRing BROAD[JAR_RINGS] = { { 0, 0.58f },     { 0.16f, 0.78f }, { 0.38f, 0.95f },
                                          { 0.60f, 1 },     { 0.78f, 0.93f }, { 0.91f, 0.78f },
                                          { 1, 0.80f } };
static const JarRing NECKED[JAR_RINGS] = { { 0, 0.70f },     { 0.18f, 0.93f }, { 0.42f, 1 },
                                           { 0.62f, 0.90f }, { 0.77f, 0.52f }, { 0.89f, 0.34f },
                                           { 1, 0.36f } };

static void add_jar(Site3 *site);
static void add_stone_lantern(Site3 *site);

const VillageProp VILLAGE_WATER_JAR = {
    .name = "water jar", .add_faces = add_jar, .half_m = { 0.235f, 0.235f }, .tall_m = 0.64f
};
const VillageProp VILLAGE_RICE_JAR = {
    .name = "rice jar", .add_faces = add_jar, .half_m = { 0.20f, 0.20f }, .tall_m = 0.48f
};
const VillageProp VILLAGE_SAKE_JAR = {
    .name = "sake jar", .add_faces = add_jar, .half_m = { 0.14f, 0.14f }, .tall_m = 0.40f
};
const VillageProp VILLAGE_STONE_LANTERN = { .name = "stone lantern",
                                            .add_faces = add_stone_lantern,
                                            .half_m = { 0.24f, 0.24f },
                                            .tall_m = 1.30f };

bool prop_is_jar(const VillageProp *what) {
    return what->add_faces == add_jar;
}

static const JarRing *rings_of(const VillageProp *what) {
    return what == &VILLAGE_SAKE_JAR ? NECKED : BROAD;
}

/* The wall is a line of rings; the way goes out from half its height, so it meets it once. */
Vec3 jar_wall_at(const VillageProp *what, Vec3 way, bool *out_open) {
    const JarRing *rings = rings_of(what);
    const float tall = what->tall_m, wide = what->half_m.x, half = 0.5f * tall;
    const Vec2 out = vec2_norm((Vec2){ way.x, way.y });
    const float goes = vec2_len((Vec2){ way.x, way.y });
    *out_open = false;
    const float foot_r = rings[0].wide * wide;
    if (way.z < 0 && goes * half <= foot_r * -way.z) { /* its bottom */
        return vec3_scale(way, half / -way.z);
    }
    for (int32_t i = 0; i + 1 < JAR_RINGS; i++) {
        const Vec2 a = { rings[i].wide * wide, rings[i].up * tall - half };
        const Vec2 b = { rings[i + 1].wide * wide, rings[i + 1].up * tall - half };
        /* which side of the way are the two rings on? */
        const float side_a = goes * a.y - way.z * a.x, side_b = goes * b.y - way.z * b.x;
        if (side_a <= 0 && side_b >= 0) {
            const Vec2 at = vec2_lerp(a, b, side_a / fminf(side_a - side_b, -1e-9f));
            return (Vec3){ out.x * at.x, out.y * at.x, at.y };
        }
    }
    *out_open = true;
    const float rim_r = rings[JAR_RINGS - 1].wide * wide;
    return (Vec3){ out.x * rim_r, out.y * rim_r, half };
}

static const VillageProp *prop_of(const Site3 *site) {
    static const VillageProp *const JARS[] = { &VILLAGE_WATER_JAR, &VILLAGE_RICE_JAR,
                                               &VILLAGE_SAKE_JAR };
    const VillageProp *what = JARS[0];
    for (int32_t i = 1; i < 3; i++) {
        what = site->plot.half_m.x == JARS[i]->half_m.x ? JARS[i] : what;
    }
    return what;
}

/* its wall from outside, and what one sees through its mouth */
static void add_jar(Site3 *site) {
    const VillageProp *what = prop_of(site);
    const JarRing *rings = rings_of(what);
    const float tall = what->tall_m, wide = what->half_m.x;
    for (int32_t k = 0; k < JAR_SIDES; k++) {
        const float a = TAU_F * (float)k / JAR_SIDES, b = TAU_F * (float)(k + 1) / JAR_SIDES;
        const Vec2 from = { cosf(a), sinf(a) }, to = { cosf(b), sinf(b) };
        for (int32_t i = 0; i + 1 < JAR_RINGS; i++) {
            const float low = rings[i].wide * wide, high = rings[i + 1].wide * wide;
            const float foot = rings[i].up * tall, top = rings[i + 1].up * tall;
            add_face_lit(site,
                         (Vec3[4]){ { high * from.x, high * from.y, top },
                                    { high * to.x, high * to.y, top },
                                    { low * from.x, low * from.y, foot },
                                    { low * to.x, low * to.y, foot } },
                         FACE_CLAY, GLAZED_MOST * rings[i + 1].up);
        }
    }
    const float in = 0.66f * rings[JAR_RINGS - 1].wide * wide, up = tall - WATER_BELOW_RIM_M;
    add_face(site, (Vec3[4]){ { -in, in, up }, { in, in, up }, { -in, -in, up }, { in, -in, up } },
             what == &VILLAGE_RICE_JAR ? FACE_GRAIN : FACE_DARK);
}

/* Five solids that only lie on each other: foot, shaft, table with the light box on it, cap with
 * its knob. Their numbers are STONE_PART in stone_lantern.c. */
static void add_stone_lantern(Site3 *site) {
    const FaceStuff stone = FACE_STONE;
    add_round_beam(site, (Vec3){ 0, 0, -0.03f }, (Vec3){ 0, 0, 0.16f }, (Vec2){ 0.24f, 0.19f },
                   stone);
    add_round_beam(site, (Vec3){ 0, 0, 0.16f }, (Vec3){ 0, 0, 0.62f }, (Vec2){ 0.105f, 0.09f },
                   stone);
    add_round_beam(site, (Vec3){ 0, 0, 0.62f }, (Vec3){ 0, 0, 0.72f }, (Vec2){ 0.13f, 0.21f },
                   stone);
    add_beam(site, (Vec3){ 0, 0, 0.72f }, (Vec3){ 0, 0, 0.95f }, 0.13f, stone);
    add_round_beam(site, (Vec3){ 0, 0, 0.95f }, (Vec3){ 0, 0, 1.16f }, (Vec2){ 0.31f, 0.08f },
                   stone);
    add_round_beam(site, (Vec3){ 0, 0, 1.16f }, (Vec3){ 0, 0, 1.30f }, (Vec2){ 0.075f, 0.03f },
                   stone);
    for (int32_t side = 0; side < 4; side++) { /* its windows */
        const Vec2 out = vec2_rot((Vec2){ 0.134f, 0 }, 0.5f * PI_F * (float)side);
        const Vec2 right = vec2_scale((Vec2){ -out.y, out.x }, 0.55f);
        add_face(site,
                 (Vec3[4]){ { out.x - right.x, out.y - right.y, 0.91f },
                            { out.x + right.x, out.y + right.y, 0.91f },
                            { out.x - right.x, out.y - right.y, 0.77f },
                            { out.x + right.x, out.y + right.y, 0.77f } },
                 FACE_DARK);
    }
}

typedef struct {
    Village *village;
    MappedLand land;
    Colliders *colliders;
} Yard;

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

static bool has_room(const Yard *yard, Vec2 at) {
    ColliderId near;
    return can_be_built_on(biomes_at(yard->land.biomes, at.x, at.y)) &&
           colliders_query_circle(yard->colliders, at, ROOM_M, &near, 1) == 0;
}

static void stand(const Yard *yard, const VillageProp *what, Vec2 at, float up_m) {
    PlacedProp *prop = village_add_prop(yard->village, what, &(Plot){ at, what->half_m, 0 });
    if (!prop) {
        return;
    }
    prop->up_m = up_m;
    const Vec3 foot = { at.x, at.y, terrain_height(yard->land.terrain, at.x, at.y) + up_m };
    const Shape shape = shape_post(foot, what->half_m.x, what->tall_m);
    prop->first_collider = colliders_add(yard->colliders, &shape,
                                         prop_is_jar(what) ? &SURFACE_CLAY : &SURFACE_STONE);
    prop->end_collider = prop->first_collider + 1;
}

/* Three side by side, square to the way the land falls, uphill of the open square and off the
 * paths; a fourth farther along. */
static void stand_by_well(const Yard *yard) {
    enum { TURNS = 24 };
    const Vec2 well = yard->village->well.at_m;
    float best = -INFINITY;
    Vec2 middle = well, along = { 1, 0 };
    for (int32_t i = 0; i < TURNS; i++) {
        const Vec2 off = vec2_rot((Vec2){ ROW_OFF_M, 0 }, TAU_F * (float)i / TURNS);
        const Vec2 at = vec2_add(well, off);
        const TerrainSample land = terrain_sample(yard->land.terrain, at.x, at.y);
        const Vec2 uphill = vec2_norm((Vec2){ land.slope_x, land.slope_y });
        const Vec2 row = { -uphill.y, uphill.x };
        bool is_free = true;
        float way_m = INFINITY;
        for (int32_t k = -1; k <= 1; k++) {
            const Vec2 foot = vec2_add(at, vec2_scale(row, ROW_APART_M * (float)k));
            is_free = is_free && has_room(yard, foot);
            way_m = fminf(way_m, way_gap_m(yard->land.biomes, foot));
        }
        ColliderId near; /* open ground for the water to run over */
        const Vec2 below = vec2_sub(at, vec2_scale(uphill, OPEN_BELOW_M));
        is_free = is_free &&
                  colliders_query_circle(yard->colliders, below, OPEN_BELOW_HALF_M, &near, 1) == 0;
        const float score = fminf(way_m, 1.6f) + 0.5f * vec2_dot(vec2_norm(off), uphill);
        if (is_free && way_m > ROW_FROM_WAY_M && score > best) {
            best = score;
            middle = at;
            along = row;
        }
    }
    if (best == -INFINITY) {
        return;
    }
    for (int32_t k = -1; k <= 1; k++) {
        stand(yard, &VILLAGE_WATER_JAR, vec2_add(middle, vec2_scale(along, ROW_APART_M * (float)k)),
              0);
    }
    for (int32_t side = -1; side <= 1; side += 2) {
        const Vec2 at = vec2_add(middle, vec2_scale(along, FOURTH_OFF_M * (float)side));
        if (has_room(yard, at)) {
            stand(yard, &VILLAGE_WATER_JAR, at, 0);
            return;
        }
    }
}

/* against an end wall: water and rice, before a storehouse sake, one jar on three others */
static void stand_by_house(const Yard *yard, const House *house) {
    const Vec2 half = house->walls.half_m;
    for (int32_t side = -1; side <= 1; side += 2) {
        const float x = (float)side * (half.x + BESIDE_WALL_M);
        const Vec2 at = plot_to_world(&house->walls, (Vec2){ x, -0.55f * half.y });
        const Vec2 next = plot_to_world(&house->walls, (Vec2){ x, -0.55f * half.y + 0.55f });
        ColliderId near;
        if (colliders_query_circle(yard->colliders, at, 0.26f, &near, 1) > 0 ||
            colliders_query_circle(yard->colliders, next, 0.26f, &near, 1) > 0) {
            continue;
        }
        if (house->kind != HOUSE_STORE) {
            stand(yard, &VILLAGE_WATER_JAR, at, 0);
            stand(yard, &VILLAGE_RICE_JAR, next, 0);
            return;
        }
        Vec2 middle = { 0, 0 };
        for (int32_t k = 0; k < 3; k++) {
            const Vec2 off = { (float)side * (k == 2 ? 0.87f * SAKE_APART_M : 0),
                               (k == 0 ? 0 : k == 1 ? 1 : 0.5f) * SAKE_APART_M };
            const Vec2 foot = plot_to_world(&house->walls, (Vec2){ x + off.x, off.y });
            middle = vec2_add(middle, vec2_scale(foot, 1.0f / 3));
            stand(yard, &VILLAGE_SAKE_JAR, foot, 0);
        }
        stand(yard, &VILLAGE_SAKE_JAR, middle, VILLAGE_SAKE_JAR.tall_m);
        return;
    }
}

static bool is_under_tree(const Trees *trees, Vec2 at) {
    bool is = false;
    for (int32_t i = 0; i < trees->count && !is; i++) {
        const Tree *tree = &trees->items[i];
        is = tree->height_m > TALL_TREE_M &&
             hypotf(tree->foot.x - at.x, tree->foot.y - at.y) < UNDER_TREE_M;
    }
    return is;
}

/* beside the paths, near the middle; the first where a tall tree could come down on it */
static void stand_lanterns(const Yard *yard, const Trees *trees) {
    const Biomes *map = yard->land.biomes;
    Vec2 stood[LANTERNS];
    for (int32_t count = 0; count < LANTERNS; count++) {
        float best_m = LANTERN_FARTHEST_M;
        for (int32_t i = 0; i < 2 * PLACE_COUNT * PATH_POINTS_MOST; i++) {
            const PathSpan span = map->paths[i / 2 / PATH_POINTS_MOST];
            const int32_t point = span.count - 2 - i / 2 % PATH_POINTS_MOST;
            if (point < 0) {
                continue;
            }
            const Vec2 a = map->path_points[span.first + point];
            const Vec2 way = vec2_norm(vec2_sub(map->path_points[span.first + point + 1], a));
            const float side = i & 1 ? LANTERN_ASIDE_M : -LANTERN_ASIDE_M;
            const Vec2 at = vec2_add(a, (Vec2){ -way.y * side, way.x * side });
            const float far_m = vec2_len(vec2_sub(at, yard->village->middle_m));
            bool is_free = far_m > LANTERN_NEAREST_M && far_m < best_m && has_room(yard, at) &&
                           way_gap_m(map, at) > LANTERN_ASIDE_M - 0.3f &&
                           (count > 0 || is_under_tree(trees, at));
            for (int32_t k = 0; k < count; k++) {
                is_free = is_free && vec2_len(vec2_sub(stood[k], at)) > LANTERNS_APART_M;
            }
            if (is_free) {
                best_m = far_m;
                stood[count] = at;
            }
        }
        if (best_m == LANTERN_FARTHEST_M) {
            stood[count] = (Vec2){ -INFINITY, 0 };
        } else {
            stand(yard, &VILLAGE_STONE_LANTERN, stood[count], 0);
        }
    }
}

void village_jars_stand(Village *village, MappedLand land, const Trees *trees,
                        Colliders *colliders) {
    const Yard yard = { village, land, colliders };
    if (!village->is_there) {
        return;
    }
    if (village->has_well) {
        stand_by_well(&yard);
    }
    stand_lanterns(&yard, trees);
    for (int32_t i = 0; i < village->house_count; i++) {
        stand_by_house(&yard, &village->houses[i]);
    }
}
