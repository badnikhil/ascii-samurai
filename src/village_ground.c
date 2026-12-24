/* the plots of a village as shapes on the ground, and what the rest of the sim gets of it: solid
 * things and ground without grass */
#include <math.h>

#include "village.h"

/* A wall that runs askew is a row of round posts close together: the solid shapes only know walls
 * that run east or north. Between two of these her side sinks in by 5 cm. */
#define WALL_POST_M 0.25f
#define WALL_STEP_M 0.42f
#define FENCE_POST_M 0.10f
#define FENCE_STEP_M 0.38f /* narrower than she is */
#define FENCE_TALL_M 1.25f
#define RACK_TALL_M 2.0f
#define WELL_TALL_M 0.85f
#define BENCH_TALL_M 0.44f
#define CART_TALL_M 0.85f
#define TORII_POST_M 0.19f
#define TORII_TALL_M 4.2f
#define INTO_GROUND_M 0.5f
#define BARE_ROUND_HOUSE_M 0.7f
#define BARE_ROUND_WAY_M 1.1f

static void add_house(const House *house, Colliders *colliders);
static void add_row(Vec2 from, Vec2 to, Shape post, Colliders *colliders);
static void add_line(Vec2 from, Vec2 to, const Shape *like, const Terrain *t, Colliders *colliders);
static bool is_bare(const Village *village, Vec2 at);

Vec2 plot_to_world(const Plot *plot, Vec2 local) {
    return vec2_add(plot->at_m, vec2_rot(local, plot->turn_rad));
}

Vec2 plot_to_local(const Plot *plot, Vec2 at) {
    return vec2_rot(vec2_sub(at, plot->at_m), -plot->turn_rad);
}

float plot_gap(const Plot *plot, Vec2 at) {
    const Vec2 p = plot_to_local(plot, at);
    const float x = fabsf(p.x) - plot->half_m.x, y = fabsf(p.y) - plot->half_m.y;
    if (x <= 0 || y <= 0) {
        return fmaxf(x, y);
    }
    return hypotf(x, y);
}

/* Two rectangles are apart when a line along a side of one of them goes between. */
bool plots_meet(const Plot *a, const Plot *b, float margin_m) {
    const Plot grown = { a->at_m, { a->half_m.x + margin_m, a->half_m.y + margin_m }, a->turn_rad };
    const Plot *pair[2] = { &grown, b };
    for (int32_t i = 0; i < 2; i++) {
        const Plot *one = pair[i], *other = pair[1 - i];
        const Vec2 off = plot_to_local(one, other->at_m);
        const float turn = other->turn_rad - one->turn_rad;
        const float c = fabsf(cosf(turn)), s = fabsf(sinf(turn));
        const Vec2 half = other->half_m;
        if (fabsf(off.x) > one->half_m.x + half.x * c + half.y * s ||
            fabsf(off.y) > one->half_m.y + half.x * s + half.y * c) {
            return false;
        }
    }
    return true;
}

float plot_drop(const Terrain *t, const Plot *plot, float *out_low, float *out_high) {
    float low_m = INFINITY, high_m = -INFINITY;
    const Vec2 east = vec2_rot((Vec2){ 1, 0 }, plot->turn_rad); /* once: this is asked very often */
    for (int32_t i = 0; i < 81; i++) {
        const Vec2 local = { plot->half_m.x * ((float)(i % 9) / 4 - 1),
                             plot->half_m.y * ((float)(i / 9) / 4 - 1) };
        const Vec2 at = vec2_add(plot->at_m, (Vec2){ local.x * east.x - local.y * east.y,
                                                     local.x * east.y + local.y * east.x });
        const float height_m = terrain_height(t, at.x, at.y);
        low_m = fminf(low_m, height_m);
        high_m = fmaxf(high_m, height_m);
    }
    if (out_low) {
        *out_low = low_m;
        *out_high = high_m;
    }
    return high_m - low_m;
}

float house_roof_m(const House *house, Vec2 at) {
    const Vec2 p = plot_to_local(&house->walls, at);
    const float in_x = house->walls.half_m.x + house->eave_out_m - fabsf(p.x);
    const float in_y = house->walls.half_m.y + house->eave_out_m - fabsf(p.y);
    if (in_x < 0 || in_y < 0) {
        return -INFINITY;
    }
    const float in = in_x < house->gable_in_m ? fminf(in_x, in_y) : in_y;
    return house->wall_top_m + house->roof_thick_m + (in - house->eave_out_m) * house->roof_rise;
}

bool village_covers(const Village *village, Vec2 at, float margin_m) {
    if (!village->is_there) {
        return false;
    }
    bool covered = vec2_len(vec2_sub(at, village->middle_m)) < VILLAGE_SQUARE_M + margin_m;
    for (int32_t i = 0; i < village->house_count && !covered; i++) {
        const House *house = &village->houses[i];
        covered =
            plot_gap(&house->walls, at) < fmaxf(house->eave_out_m, house->veranda_m) + margin_m;
    }
    for (int32_t i = 0; i < village->plot_count && !covered; i++) {
        covered = plot_gap(&village->plots[i], at) < margin_m;
    }
    for (int32_t i = 0; i < village->rack_count && !covered; i++) {
        covered = plot_gap(&village->racks[i], at) < margin_m;
    }
    return covered || (village->has_well && plot_gap(&village->well, at) < margin_m) ||
           (village->has_torii && plot_gap(&village->torii, at) < margin_m);
}

void village_add_colliders(Village *village, const Terrain *t, Colliders *colliders) {
    village->first_collider = colliders->id_end;
    for (int32_t i = 0; i < village->house_count; i++) {
        add_house(&village->houses[i], colliders);
    }
    const Shape fence = shape_post((Vec3){ 0, 0, 0 }, FENCE_POST_M, FENCE_TALL_M);
    for (int32_t i = 0; i < village->fence_count; i++) {
        add_line(village->fences[i].from_m, village->fences[i].to_m, &fence, t, colliders);
    }
    const Shape pole = shape_post((Vec3){ 0, 0, 0 }, FENCE_POST_M, RACK_TALL_M);
    for (int32_t i = 0; i < village->rack_count; i++) {
        const Plot *rack = &village->racks[i];
        add_line(plot_to_world(rack, (Vec2){ -rack->half_m.x, 0 }),
                 plot_to_world(rack, (Vec2){ rack->half_m.x, 0 }), &pole, t, colliders);
    }
    if (village->has_well) {
        const Shape well = shape_post((Vec3){ 0, 0, 0 }, village->well.half_m.x, WELL_TALL_M);
        add_line(village->well.at_m, village->well.at_m, &well, t, colliders);
    }
    if (village->has_bench) {
        const Plot *bench = &village->bench;
        const Shape seat = shape_post((Vec3){ 0, 0, 0 }, bench->half_m.y, BENCH_TALL_M);
        add_line(plot_to_world(bench, (Vec2){ bench->half_m.y - bench->half_m.x, 0 }),
                 plot_to_world(bench, (Vec2){ bench->half_m.x - bench->half_m.y, 0 }), &seat, t,
                 colliders);
    }
    if (village->has_cart) {
        const Plot *cart = &village->cart;
        const Shape bed = shape_post((Vec3){ 0, 0, 0 }, cart->half_m.y, CART_TALL_M);
        add_line(plot_to_world(cart, (Vec2){ cart->half_m.y - cart->half_m.x, 0 }),
                 plot_to_world(cart, (Vec2){ cart->half_m.x - cart->half_m.y, 0 }), &bed, t,
                 colliders);
    }
    if (village->has_torii) {
        const Shape post = shape_post((Vec3){ 0, 0, 0 }, TORII_POST_M, TORII_TALL_M);
        for (int32_t side = -1; side <= 1; side += 2) {
            const Vec2 foot =
                plot_to_world(&village->torii, (Vec2){ (float)side * village->torii.half_m.x, 0 });
            add_line(foot, foot, &post, t, colliders);
        }
    }
    village->end_collider = colliders->id_end;
}

/* the walls all round, and the open floor before the front, on which she can jump */
static void add_house(const House *house, Colliders *colliders) {
    static const Vec2 CORNERS[WALL_COUNT + 1] = {
        { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }
    };
    const Vec2 half = { house->walls.half_m.x - WALL_POST_M, house->walls.half_m.y - WALL_POST_M };
    const float foot = house->ground_m - INTO_GROUND_M;
    const Shape wall = shape_post((Vec3){ 0, 0, foot }, WALL_POST_M, house->wall_top_m - foot);
    for (int32_t i = 0; i < WALL_COUNT; i++) {
        const Vec2 from = { CORNERS[i].x * half.x, CORNERS[i].y * half.y };
        const Vec2 to = { CORNERS[i + 1].x * half.x, CORNERS[i + 1].y * half.y };
        add_row(plot_to_world(&house->walls, from), plot_to_world(&house->walls, to), wall,
                colliders);
    }
    const Shape floor = shape_post((Vec3){ 0, 0, foot }, WALL_POST_M, house->floor_m - foot);
    const int32_t rows = (int32_t)ceilf(house->veranda_m / WALL_STEP_M);
    for (int32_t row = 0; row < rows; row++) {
        const float out = lerpf(house->veranda_m, 0, (float)row / (float)rows) - WALL_POST_M;
        const float y = -house->walls.half_m.y - out;
        add_row(plot_to_world(&house->walls, (Vec2){ -half.x, y }),
                plot_to_world(&house->walls, (Vec2){ half.x, y }), floor, colliders);
    }
}

/* posts from the first point up to the last, which the next row has as its first */
static void add_row(Vec2 from, Vec2 to, Shape post, Colliders *colliders) {
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(to, from)) / WALL_STEP_M);
    for (int32_t i = 0; i < steps; i++) {
        post.at = vec2_lerp(from, to, (float)i / (float)steps);
        colliders_add_prop(colliders, &post, &SURFACE_HARD_SOIL);
    }
}

/* thin posts from the first point to the last with it, each on the ground where it stands */
static void add_line(Vec2 from, Vec2 to, const Shape *like, const Terrain *t,
                     Colliders *colliders) {
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(to, from)) / FENCE_STEP_M);
    for (int32_t i = 0; i <= steps; i++) {
        Shape post = *like;
        post.at = steps ? vec2_lerp(from, to, (float)i / (float)steps) : from;
        const float ground_m = terrain_height(t, post.at.x, post.at.y);
        post.z0 = ground_m - INTO_GROUND_M;
        post.z1 = ground_m + like->z1;
        colliders_add_prop(colliders, &post, &SURFACE_HARD_SOIL);
    }
}

void village_clear_grass(const Village *village, Grass *grass) {
    if (!village->is_there) {
        return;
    }
    const float reach = VILLAGE_REACH_M;
    const Vec2 low = { village->middle_m.x - reach, village->middle_m.y - reach };
    const Vec2 high = { village->middle_m.x + reach, village->middle_m.y + reach };
    const GroundRect rect = ground_prepare_write(grass->grid, ground_rect_covering(low, high));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const Vec2 at = { ((float)ix + 0.5f) * GROUND_CELL_M,
                              ((float)iy + 0.5f) * GROUND_CELL_M };
            if (is_bare(village, at)) {
                grass_make_bare(grass, ground_index(grass->grid, ix, iy));
            }
        }
    }
    grass_fields_changed(grass);
}

static bool is_bare(const Village *village, Vec2 at) {
    bool bare = vec2_len(vec2_sub(at, village->middle_m)) < VILLAGE_SQUARE_M;
    for (int32_t i = 0; i < village->house_count && !bare; i++) {
        const House *house = &village->houses[i];
        bare = plot_gap(&house->walls, at) < house->veranda_m + BARE_ROUND_HOUSE_M;
        const Vec2 p = plot_to_local(&house->walls, at); /* the yard before the door */
        bare = bare || (fabsf(p.x) < house->walls.half_m.x && p.y < 0 &&
                        p.y > -house->walls.half_m.y - VILLAGE_YARD_M);
    }
    for (int32_t i = 0; i < village->plot_count && !bare; i++) {
        bare = plot_gap(&village->plots[i], at) < 0.2f;
    }
    for (int32_t i = 0; i < village->rack_count && !bare; i++) {
        bare = plot_gap(&village->racks[i], at) < 0.5f;
    }
    return bare || (village->has_torii && plot_gap(&village->torii, at) < BARE_ROUND_WAY_M - 0.6f);
}

bool is_on_one_bank(const Biomes *map, Vec2 middle, Vec2 at) {
    const int32_t steps = 1 + (int32_t)vec2_len(vec2_sub(at, middle));
    for (int32_t i = 0; i <= steps; i++) {
        const Vec2 p = vec2_lerp(middle, at, (float)i / (float)steps);
        const Biome biome = biomes_at(map, p.x, p.y);
        if (biome == BIOME_RIVER || biome == BIOME_SEA || biome == BIOME_POND) {
            return false;
        }
    }
    return true;
}

bool can_be_built_on(Biome biome) {
    return biome == BIOME_VILLAGE || biome == BIOME_MEADOW || biome == BIOME_PATH ||
           biome == BIOME_FOREST || biome == BIOME_BAMBOO;
}
