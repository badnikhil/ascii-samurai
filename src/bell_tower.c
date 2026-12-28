#include "bell_tower.h"

#include <math.h>

#include "grass_sow.h"
#include "village_faces.h"

#define HALF_M 2.10f /* of the floor */
#define POST_AT_M 1.55f
#define POST_M 0.11f
#define POST_UP_M 3.42f /* from here on all heights are over the floor */
#define TIE_UP_M 2.98f
#define BEARS_UP_M (BELL_MOUTH_UP_M + BELL_HOOK_UP_M + 0.17f) /* the beam with the hook */
#define ROPES_UP_M (BEAM_UP_M + BEAM_ROPES_M + 0.09f)         /* the one with the ropes */
#define RIDGE_UP_M (TOWER_EAVE_UP_M + TOWER_DEEP_M * TOWER_RISE)
#define ROOF_THICK_M 0.15f
#define STEP_M 0.42f
#define INTO_GROUND_M 0.5f

/* where it may stand */
#define FROM_MIDDLE_M 30.0f
#define TO_MIDDLE_M 42.0f
#define EVERY_M 1.0f
#define ROOM_M 3.5f       /* nothing solid so near its middle */
#define FROM_PATH_M 4.0f
#define SLOPES_MOST_M 0.9f /* from the lowest to the highest ground under it */
#define DRY_M 4.0f
#define WATER_WITHIN_M 8.0f
#define WATER_COUNTS_M 0.5f /* as so much higher ground */
#define FAR_COUNTS 0.02f    /* for each metre from the middle */
#define STANDS_OFF_M 0.40f  /* his middle from the rope in his hands */
#define FALLS_ROOM_M 1.2f   /* round where he stands */

static void add_bell_tower(Site3 *site);
static const VillageProp VILLAGE_BELL_TOWER = { .name = "bell tower",
                                                .add_faces = add_bell_tower,
                                                .half_m = { HALF_M, HALF_M },
                                                .tall_m = TOWER_FLOOR_M };

static bool is_water(const TowerSite *site, Vec2 at) {
    const Biome here = biomes_at(site->land.biomes, at.x, at.y);
    return here == BIOME_RIVER || here == BIOME_BROOK || here == BIOME_POND || here == BIOME_SEA;
}

static bool is_free(const TowerSite *site, Vec2 at, float round_m) {
    ColliderId near;
    return colliders_query_circle(site->colliders, at, round_m, &near, 1) == 0;
}

/* how good a place it is, metres of height; -INFINITY: it cannot stand there */
static float worth_m(const TowerSite *site, Vec2 at) {
    enum { ROUND = 16 };
    const Terrain *terrain = site->land.terrain;
    if (!can_be_built_on(biomes_at(site->land.biomes, at.x, at.y)) || !is_free(site, at, ROOM_M)) {
        return -INFINITY;
    }
    const Vec2 middle = site->village->middle_m;
    float low_m = INFINITY, high_m = -INFINITY;
    bool has_water = false;
    for (int32_t i = 0; i < ROUND; i++) {
        const Vec2 way = vec2_rot((Vec2){ 1, 0 }, TAU_F * (float)i / ROUND);
        const Vec2 corner = vec2_add(at, vec2_scale(way, HALF_M * sqrtf(2)));
        const float ground_m = terrain_height(terrain, corner.x, corner.y);
        const Vec2 off = vec2_add(at, vec2_scale(way, FROM_PATH_M));
        low_m = fminf(low_m, ground_m);
        high_m = fmaxf(high_m, ground_m);
        if (is_water(site, vec2_add(at, vec2_scale(way, DRY_M))) ||
            biomes_at(site->land.biomes, off.x, off.y) == BIOME_PATH) {
            return -INFINITY;
        }
        for (float far_m = DRY_M; far_m < WATER_WITHIN_M; far_m += EVERY_M) {
            has_water = has_water || is_water(site, vec2_add(at, vec2_scale(way, far_m)));
        }
    }
    const float up_m = terrain_height(terrain, at.x, at.y) -
                       terrain_height(terrain, middle.x, middle.y);
    return high_m - low_m > SLOPES_MOST_M
               ? -INFINITY
               : up_m + (has_water ? WATER_COUNTS_M : 0) -
                     FAR_COUNTS * vec2_len(vec2_sub(at, middle));
}

/* turned so that there is room at the rope, by quarters: a cover against rain knows no others */
static bool find_way(const TowerSite *site, Vec2 at, Vec2 *out) {
    const float far_m = BELL_LIP_M + BEAM_GAP_M + BEAM_LONG_M + 1.4f;
    for (int32_t quarter = 0; quarter < 4; quarter++) {
        static const Vec2 WAYS[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        const Vec2 stands = vec2_add(at, vec2_scale(WAYS[quarter], far_m));
        if (is_free(site, stands, FALLS_ROOM_M) && !is_water(site, stands)) {
            *out = WAYS[quarter];
            return true;
        }
    }
    return false;
}

static void make_solid(const TempleBell *bell, PlacedProp *prop, const TowerSite *site) {
    Colliders *colliders = site->colliders;
    const Vec2 at = { bell->floor.x, bell->floor.y };
    const float foot_m = bell->floor.z - TOWER_FLOOR_M - INTO_GROUND_M;
    prop->first_collider = colliders->id_end;
    const Shape floor = shape_wall((Vec3){ at.x, at.y, foot_m }, (Vec2){ HALF_M, HALF_M },
                                   TOWER_FLOOR_M + INTO_GROUND_M);
    colliders_add_prop(colliders, &floor, &SURFACE_STONE);
    const Vec3 step_at = bell_to_world(bell, (Vec3){ -HALF_M - 0.5f * STEP_M, 0, 0 });
    const Shape step = shape_wall((Vec3){ step_at.x, step_at.y, foot_m },
                                  (Vec2){ 0.5f * STEP_M, 0.5f * STEP_M },
                                  0.5f * TOWER_FLOOR_M + INTO_GROUND_M);
    colliders_add_prop(colliders, &step, &SURFACE_STONE);
    for (int32_t i = 0; i < 4; i++) {
        const Vec3 foot = bell_to_world(
            bell, (Vec3){ i & 1 ? POST_AT_M : -POST_AT_M, i & 2 ? POST_AT_M : -POST_AT_M, 0 });
        const Shape post = shape_post(foot, POST_M, POST_UP_M);
        colliders_add_prop(colliders, &post, &SURFACE_WOOD);
    }
    const Shape bronze = shape_post(bell_to_world(bell, (Vec3){ 0, 0, BELL_MOUTH_UP_M }),
                                    BELL_LIP_M, BELL_HIGH_M);
    colliders_add_prop(colliders, &bronze, &SURFACE_STONE);
    prop->end_collider = colliders->id_end;
    site->village->end_collider = colliders->id_end; /* its own: it has a picture of its own */
}

static void keep_off_rain(const TempleBell *bell, Rain *rain) {
    for (int32_t side = 0; side < 2; side++) {
        const RoofLotPlace slope = bell_roof_lot(bell, side);
        const Vec2 in = vec2_scale(slope.up, 0.5f * TOWER_DEEP_M);
        const Vec2 along = vec2_scale(slope.along, TOWER_HALF_LONG_M);
        const RainCover cover = { .at = vec2_add(slope.eave_m, in),
                                  .half_m = { fabsf(in.x) + fabsf(along.x),
                                              fabsf(in.y) + fabsf(along.y) },
                                  .top_m = slope.eave_z_m + 0.5f * TOWER_DEEP_M * TOWER_RISE,
                                  .thick_m = ROOF_THICK_M,
                                  .rise = vec2_scale(slope.up, TOWER_RISE),
                                  .surface = RAIN_ON_ROOF };
        (void)rain_add_cover(rain, &cover); /* full: it rains in */
    }
}

void bell_tower_stand(TempleBell *bell, const TowerSite *site) {
    Village *village = site->village;
    const int32_t cells = (int32_t)(TO_MIDDLE_M / EVERY_M);
    Vec2 best_at = { 0, 0 }, out = { 1, 0 };
    float best_m = -INFINITY;
    for (int32_t i = 0; village->is_there && i < (2 * cells + 1) * (2 * cells + 1); i++) {
        const Vec2 off = { EVERY_M * (float)(i % (2 * cells + 1) - cells),
                           EVERY_M * (float)(i / (2 * cells + 1) - cells) };
        const float far_m = vec2_len(off);
        if (far_m < FROM_MIDDLE_M || far_m > TO_MIDDLE_M) {
            continue;
        }
        const Vec2 at = vec2_add(village->middle_m, off);
        const float is_m = worth_m(site, at);
        Vec2 way;
        if (is_m > best_m && find_way(site, at, &way)) {
            best_m = is_m;
            best_at = at;
            out = way;
        }
    }
    const Plot plot = { best_at, VILLAGE_BELL_TOWER.half_m, atan2f(out.y, out.x) };
    PlacedProp *prop =
        best_m > -INFINITY ? village_add_prop(village, &VILLAGE_BELL_TOWER, &plot) : NULL;
    if (!prop) {
        return;
    }
    const float ground_m = terrain_height(site->land.terrain, best_at.x, best_at.y);
    bell_hang(bell, (Vec3){ best_at.x, best_at.y, ground_m + TOWER_FLOOR_M }, out);
    make_solid(bell, prop, site);
    keep_off_rain(bell, site->rain);
    const Vec2 bare = { HALF_M + 0.5f, HALF_M + 0.5f };
    grass_clear(site->grass, vec2_sub(best_at, bare), vec2_add(best_at, bare));
    const Vec2 stands = bell_stand_m(bell, 0), trodden = { 0.8f, 0.8f };
    grass_clear(site->grass, vec2_sub(stands, trodden), vec2_add(stands, trodden));
}

Vec2 bell_stand_m(const TempleBell *bell, float beam_rad) {
    const Vec3 rope = bell_rope_end(bell, beam_rad, 1);
    return vec2_add((Vec2){ rope.x, rope.y }, vec2_scale(bell->out, STANDS_OFF_M));
}

RoofLotPlace bell_roof_lot(const TempleBell *bell, int32_t side) {
    const float turn = side == 0 ? 1 : -1;
    const Vec3 eave = bell_to_world(bell, (Vec3){ 0, -turn * TOWER_DEEP_M, TOWER_EAVE_UP_M });
    return (RoofLotPlace){ .eave_m = { eave.x, eave.y },
                           .along = bell->out,
                           .up = { -turn * bell->out.y, turn * bell->out.x },
                           .half_m = TOWER_HALF_LONG_M,
                           .deep_m = TOWER_DEEP_M,
                           .rise = TOWER_RISE,
                           .eave_z_m = eave.z };
}

/* ---- its shape; z = 0 is the ground ---- */

static Vec3 over_floor(float x, float y, float up) {
    return (Vec3){ x, y, TOWER_FLOOR_M + up };
}

/* tiles above, boards below, and between them what one sees at the eaves and at the ends */
static void add_slope(Site3 *site, float side) {
    const float x = side * TOWER_HALF_LONG_M, y = side * TOWER_DEEP_M;
    const Vec3 top[4] = { over_floor(-x, 0, RIDGE_UP_M), over_floor(x, 0, RIDGE_UP_M),
                          over_floor(-x, -y, TOWER_EAVE_UP_M), over_floor(x, -y, TOWER_EAVE_UP_M) };
    Vec3 low[4];
    for (int32_t i = 0; i < 4; i++) {
        low[i] = vec3_sub(top[i], (Vec3){ 0, 0, ROOF_THICK_M });
    }
    add_face(site, top, FACE_TILE);
    add_face(site, (Vec3[4]){ low[2], low[3], low[0], low[1] }, FACE_BOARDS);
    add_face(site, (Vec3[4]){ top[2], top[3], low[2], low[3] }, FACE_WOOD);
    add_face(site, (Vec3[4]){ top[3], top[1], low[3], low[1] }, FACE_WOOD);
    add_face(site, (Vec3[4]){ top[0], top[2], low[0], low[2] }, FACE_WOOD);
    /* the upright boards in the gable, over the ties */
    const Vec3 peak = over_floor(side * POST_AT_M, 0, RIDGE_UP_M - ROOF_THICK_M);
    const float half = (RIDGE_UP_M - ROOF_THICK_M - TIE_UP_M) / TOWER_RISE;
    const Vec3 left = over_floor(side * POST_AT_M, -side * half, TIE_UP_M);
    const Vec3 right = over_floor(side * POST_AT_M, side * half, TIE_UP_M);
    add_face(site, (Vec3[4]){ peak, peak, left, right }, FACE_BOARDS);
    add_face(site, (Vec3[4]){ peak, peak, right, left }, FACE_BOARDS);
}

static void add_timbers(Site3 *site) {
    const float at = POST_AT_M, past = POST_AT_M + 0.34f;
    for (int32_t i = 0; i < 4; i++) {
        const float x = i & 1 ? at : -at, y = i & 2 ? at : -at;
        add_round_beam(site, over_floor(x, y, -0.02f), over_floor(x, y, 0.14f),
                       (Vec2){ 0.21f, 0.16f }, FACE_STONE);
        add_round_beam(site, over_floor(x, y, 0.12f), over_floor(x, y, POST_UP_M),
                       (Vec2){ POST_M, 0.92f * POST_M }, FACE_WOOD);
    }
    for (int32_t s = -1; s <= 1; s += 2) {
        const float side = (float)s * at;
        add_beam(site, over_floor(-past, side, TIE_UP_M), over_floor(past, side, TIE_UP_M), 0.07f,
                 FACE_WOOD);
        add_beam(site, over_floor(side, -past, TIE_UP_M - 0.02f),
                 over_floor(side, past, TIE_UP_M - 0.02f), 0.07f, FACE_WOOD);
        add_beam(site, over_floor(-TOWER_HALF_LONG_M, side, POST_UP_M - 0.12f),
                 over_floor(TOWER_HALF_LONG_M, side, POST_UP_M - 0.12f), 0.08f, FACE_WOOD);
    }
    add_beam(site, over_floor(0, -past, BEARS_UP_M), over_floor(0, past, BEARS_UP_M), 0.13f,
             FACE_WOOD);
    add_beam(site, over_floor(-TOWER_HALF_LONG_M + 0.2f, 0, ROPES_UP_M),
             over_floor(TOWER_HALF_LONG_M - 0.05f, 0, ROPES_UP_M), 0.09f, FACE_WOOD);
    add_beam(site, over_floor(-TOWER_HALF_LONG_M - 0.05f, 0, RIDGE_UP_M + 0.05f),
             over_floor(TOWER_HALF_LONG_M + 0.05f, 0, RIDGE_UP_M + 0.05f), 0.13f, FACE_BUNDLE);
}

static void add_bell_tower(Site3 *site) {
    add_box(site, (Vec3){ -HALF_M, -HALF_M, -INTO_GROUND_M },
            (Vec3){ HALF_M, HALF_M, TOWER_FLOOR_M }, FACE_STONE);
    add_box(site, (Vec3){ -HALF_M - STEP_M, -0.6f, -INTO_GROUND_M },
            (Vec3){ -HALF_M, 0.6f, 0.5f * TOWER_FLOOR_M }, FACE_STONE);
    add_timbers(site);
    add_slope(site, 1);
    add_slope(site, -1);
    static const Vec3 LAMP = TOWER_LAMP_M;
    for (int32_t s = -1; s <= 1 && site->look->lamp_count < VILLAGE_LAMPS_MAX; s += 2) {
        const float side = (float)s, up_m = LAMP.z - TOWER_LAMP_CORD_M;
        const Vec2 at = plot_to_world(&site->plot, (Vec2){ side * LAMP.x, side * LAMP.y });
        site->look->is_on_post[site->look->lamp_count] = true;
        site->look->lamps[site->look->lamp_count++] =
            (Vec4){ at.x - site->look->at.x, at.y - site->look->at.y,
                    site->base_m + TOWER_FLOOR_M + up_m - 0.5f * VILLAGE_LANTERN_TALL_M -
                        site->look->at.z,
                    1.2f };
    }
}
