/* the plots of a village as shapes on the ground, and what the rest of the sim gets of it: solid
 * things and ground without grass */
#include <math.h>
#include <string.h>

#include "hash.h"
#include "village.h"

/* A wall that runs askew is a row of round posts close together: the solid shapes only know walls
 * that run east or north. Between two of these her side sinks in by 5 cm. */
#define WALL_POST_M 0.25f
#define WALL_STEP_M 0.42f
#define BAY_POST_M 0.10f /* what stays of a wall that burnt */
#define PAPER_POST_M 0.07f
#define BESIDE_PAPER_M 0.10f
#define ROOM_LAMP_IN_M 1.8f
#define ROOM_LAMP_UP_M 1.35f
#define RACK_POST_M 0.10f
#define THIN_STEP_M 0.38f /* narrower than she is */
#define RACK_TALL_M 2.0f
#define WELL_TALL_M 0.85f
#define STEP_POST_M 0.19f
#define WOOD_POST_M 0.21f
#define CLOSE_STEP_M 0.30f /* between the posts of low things */
#define FENCE_OUT_M 0.45f  /* a fence stands so far outside its plot, with its posts */
#define GATE_M 1.3f
#define TORII_POST_M 0.19f
#define TORII_TALL_M 4.2f
#define INTO_GROUND_M 0.5f
#define BARE_ROUND_HOUSE_M 0.7f
#define BARE_ROUND_WAY_M 1.1f

static void add_house(const House *house, Colliders *colliders);
static void add_wall(const House *house, HouseWall wall, Colliders *colliders);
static void add_in_wall(const House *house, const HouseLine *line, float along_m, Shape post,
                        const SurfaceProps *surface, Colliders *colliders);
static void add_prop(PlacedProp *prop, const Terrain *t, Colliders *colliders);
static void add_torii(const Plot *torii, const Terrain *t, Colliders *colliders);
static void add_parts(const House *house, const Terrain *t, Colliders *colliders);
static void add_row(Vec2 from, Vec2 to, Shape post,
                    const SurfaceProps *surface, Colliders *colliders);
static void add_close_row(const Plot *plot, const Vec2 ends[2], Shape post,
                    const SurfaceProps *surface, Colliders *colliders);
static void add_line(Vec2 from, Vec2 to, const Shape *like, const Terrain *t, Colliders *colliders);
static void add_post(Vec2 at, const Shape *like, const SurfaceProps *surface, const Terrain *t,
                     Colliders *colliders);
static void add_fence(Village *village, const Plot *plot, Vec2 from, Vec2 to);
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
    const Vec2 p = plot_to_local(&house->walls, at), half = house->walls.half_m;
    const bool is_over = fabsf(p.x) <= half.x + house->eave_out_m &&
                         fabsf(p.y) <= half.y + house->eave_out_m;
    return is_over ? house_slopes_m(house, p) : -INFINITY;
}

float house_slopes_m(const House *house, Vec2 p) {
    const float in_x = house->walls.half_m.x + house->eave_out_m - fabsf(p.x);
    const float in_y = house->walls.half_m.y + house->eave_out_m - fabsf(p.y);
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
        covered = plot_gap(&village->plots[i], at) < FENCE_OUT_M + margin_m;
    }
    for (int32_t i = 0; i < village->rack_count && !covered; i++) {
        covered = plot_gap(&village->racks[i], at) < margin_m;
    }
    for (int32_t i = 0; i < village->prop_count && !covered; i++) {
        covered = plot_gap(&village->props[i].plot, at) < margin_m;
    }
    for (int32_t i = 0; i < village->hanging_count && !covered; i++) {
        const Hanging *what = &village->hangings[i];
        const Vec2 off = vec2_sub(at, (Vec2){ what->at.x, what->at.y });
        covered = what->tall_m > 0 && vec2_len(off) < what->half_m + margin_m;
    }
    return covered || (village->has_well && plot_gap(&village->well, at) < margin_m) ||
           (village->has_torii && plot_gap(&village->torii, at) < margin_m);
}

void village_add_colliders(Village *village, const Terrain *t, Colliders *colliders) {
    village->first_collider = colliders->id_end;
    for (int32_t i = 0; i < village->house_count; i++) {
        add_house(&village->houses[i], colliders);
        add_parts(&village->houses[i], t, colliders);
    }
    const Shape pole = shape_post((Vec3){ 0, 0, 0 }, RACK_POST_M, RACK_TALL_M);
    for (int32_t i = 0; i < village->rack_count; i++) {
        const Plot *rack = &village->racks[i];
        add_line(plot_to_world(rack, (Vec2){ -rack->half_m.x, 0 }),
                 plot_to_world(rack, (Vec2){ rack->half_m.x, 0 }), &pole, t, colliders);
    }
    if (village->has_well) {
        const Shape well = shape_post((Vec3){ 0, 0, 0 }, village->well.half_m.x, WELL_TALL_M);
        add_line(village->well.at_m, village->well.at_m, &well, t, colliders);
    }
    village_make_solid(village, 0, t, colliders);
    if (village->has_torii) {
        add_torii(&village->torii, t, colliders);
    }
    for (int32_t i = 0; i < village->hanging_count; i++) {
        const Hanging *what = &village->hangings[i];
        const Shape post = shape_post((Vec3){ 0, 0, 0 }, HANGING_POST_M, what->tall_m);
        Vec2 feet[2];
        const int32_t count = hanging_feet(what, feet);
        for (int32_t k = 0; k < count; k++) {
            add_line(feet[k], feet[k], &post, t, colliders);
        }
    }
    village->end_collider = colliders->id_end;
}

void village_make_solid(Village *village, int32_t first_prop, const Terrain *t,
                        Colliders *colliders) {
    for (int32_t i = first_prop; i < village->prop_count; i++) {
        add_prop(&village->props[i], t, colliders);
    }
    village->end_collider = colliders->id_end; /* what is its own has a picture of its own */
}

/* Posts in a row, as thick as it is wide; one post when it is as long as wide. Of wood they stand
 * side by side: a blade finds no gap. */
static void add_prop(PlacedProp *prop, const Terrain *t, Colliders *colliders) {
    const Plot *plot = &prop->plot;
    const Shape post = shape_post((Vec3){ 0, 0, 0 }, plot->half_m.y, prop->what->tall_m);
    const float end = plot->half_m.x - plot->half_m.y;
    const Vec2 from = plot_to_world(plot, (Vec2){ -end, 0 });
    const Vec2 to = plot_to_world(plot, (Vec2){ end, 0 });
    prop->first_collider = colliders->id_end;
    if (prop->what->timber.share > 0) {
        const SurfaceProps surface = surface_of_timber(&prop->what->timber);
        const int32_t steps = (int32_t)ceilf(end / plot->half_m.y);
        for (int32_t i = 0; i <= steps; i++) {
            const float share = steps ? (float)i / (float)steps : 0;
            add_post(vec2_lerp(from, to, share), &post, &surface, t, colliders);
        }
    } else {
        add_line(from, to, &post, t, colliders);
    }
    prop->end_collider = colliders->id_end;
}

static void add_torii(const Plot *torii, const Terrain *t, Colliders *colliders) {
    const Shape post = shape_post((Vec3){ 0, 0, 0 }, TORII_POST_M, TORII_TALL_M);
    for (int32_t side = -1; side <= 1; side += 2) {
        const Vec2 foot =
            plot_to_world(torii, (Vec2){ (float)side * torii->half_m.x, 0 });
        add_line(foot, foot, &post, t, colliders);
    }
}

/* the walls all round, and the open floor before the front, on which she can jump */
static void add_house(const House *house, Colliders *colliders) {
    const Vec2 half = { house->walls.half_m.x - WALL_POST_M, house->walls.half_m.y - WALL_POST_M };
    const float foot = house->ground_m - INTO_GROUND_M;
    for (int32_t i = 0; i < WALL_COUNT; i++) {
        add_wall(house, (HouseWall)i, colliders);
    }
    const Shape floor = shape_post((Vec3){ 0, 0, foot }, WALL_POST_M, house->floor_m - foot);
    const int32_t rows = (int32_t)ceilf(house->veranda_m / WALL_STEP_M);
    for (int32_t row = 0; row < rows; row++) {
        const float out = lerpf(house->veranda_m, 0, (float)row / (float)rows) - WALL_POST_M;
        const float y = -house->walls.half_m.y - out;
        add_row(plot_to_world(&house->walls, (Vec2){ -half.x, y }),
                plot_to_world(&house->walls, (Vec2){ half.x, y }), floor, &SURFACE_WOOD,
                colliders);
    }
}

Vec2 house_wall_at(const House *house, HouseWall wall, float along) {
    static const Vec2 OUT[WALL_COUNT] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
    const Vec2 out = OUT[wall], half = house->walls.half_m;
    return (Vec2){ (out.x - along * out.y) * half.x, (out.y + along * out.x) * half.y };
}

static bool is_in_wall(float radius_m) { /* of what add_wall puts there */
    return radius_m == WALL_POST_M || radius_m == PAPER_POST_M;
}

void village_open_bay(const Village *village, const House *house, HouseWall wall, int32_t bay,
                      Colliders *colliders) {
    const bool is_end = wall == WALL_LEFT || wall == WALL_RIGHT;
    const float bays = (float)(is_end ? house->bays_y : house->bays_x);
    const Vec2 left = house_wall_at(house, wall, 2 * (float)bay / bays - 1);
    const Vec2 right = house_wall_at(house, wall, 2 * (float)(bay + 1) / bays - 1);
    const Vec2 middle = vec2_lerp(left, right, 0.5f);
    const Vec2 half = { fmaxf(0.5f * fabsf(right.x - left.x), 2 * WALL_POST_M),
                        fmaxf(0.5f * fabsf(right.y - left.y), 2 * WALL_POST_M) };
    const Plot gap = { plot_to_world(&house->walls, middle), half, house->walls.turn_rad };
    for (ColliderId i = village->first_collider; i < village->end_collider; i++) {
        const Collider *solid = colliders_get(colliders, i);
        const bool is_wall = solid->alive && is_in_wall(solid->shape.radius_m) &&
                             solid->shape.z1 == house->wall_top_m;
        if (is_wall && plot_gap(&gap, solid->shape.at) < 0) {
            Shape sill = solid->shape;
            sill.z1 = house->floor_m;
            colliders_remove(colliders, i);
            colliders_add_prop(colliders, &sill, &SURFACE_WOOD); /* gets the same number */
        }
    }
    const float foot = house->ground_m - INTO_GROUND_M;
    const Vec2 ends[2] = { left, right };
    for (int32_t i = 0; i < 2; i++) {
        const Vec2 at = plot_to_world(&house->walls, ends[i]);
        const Shape post =
            shape_post((Vec3){ at.x, at.y, foot }, BAY_POST_M, house->wall_top_m - foot);
        colliders_add_prop(colliders, &post, &SURFACE_WOOD);
    }
}


/* Thick posts behind boards and plaster. Behind paper and doors thin ones, which a blade goes
 * through, and one of wood on both sides of it. */
static void add_wall(const House *house, HouseWall wall, Colliders *colliders) {
    const HouseLine line = house_line(house, wall);
    const float foot = house->ground_m - INTO_GROUND_M, tall_m = house->wall_top_m - foot;
    const Shape thick = shape_post((Vec3){ 0, 0, foot }, WALL_POST_M, tall_m);
    const Shape thin = shape_post((Vec3){ 0, 0, foot }, PAPER_POST_M, tall_m);
    const Shape beam = shape_post((Vec3){ 0, 0, foot }, BESIDE_PAPER_M, tall_m);
    bool was_paper = false;
    for (int32_t i = 0; i < line.bays; i++) {
        const bool is_paper = house->kind != HOUSE_STORE && (house->bay[wall][i] == BAY_PAPER ||
                                                             house->bay[wall][i] == BAY_DOOR);
        const float edge_m = is_paper ? BESIDE_PAPER_M : WALL_POST_M;
        const Shape *like = is_paper ? &thin : &thick;
        const float from_m = line.bay_m * (float)i + edge_m;
        const float long_m = line.bay_m - 2 * edge_m;
        const int32_t steps =
            (int32_t)ceilf(long_m / (is_paper ? 2 * PAPER_POST_M : WALL_STEP_M));
        for (int32_t k = 0; k <= steps; k++) {
            add_in_wall(house, &line, from_m + long_m * (float)k / (float)steps, *like,
                        is_paper ? &SURFACE_PAPER : &SURFACE_HARD_SOIL, colliders);
        }
        if (is_paper || was_paper) {
            add_in_wall(house, &line, line.bay_m * (float)i, beam, &SURFACE_WOOD, colliders);
        }
        was_paper = is_paper;
    }
    if (was_paper) {
        add_in_wall(house, &line, line.bay_m * (float)line.bays, beam, &SURFACE_WOOD, colliders);
    }
}

/* its outer side in the face of the wall */
static void add_in_wall(const House *house, const HouseLine *line, float along_m, Shape post,
                        const SurfaceProps *surface, Colliders *colliders) {
    const Vec2 at = vec2_add(vec2_add(line->left, vec2_scale(line->along, along_m)),
                             vec2_scale(line->out, -post.radius_m));
    post.at = plot_to_world(&house->walls, at);
    colliders_add_prop(colliders, &post, surface);
}

/* steps to climb, firewood and barrels */
static void add_parts(const House *house, const Terrain *t, Colliders *colliders) {
    const HouseParts parts = house_parts(house, t);
    const float foot = house->ground_m - INTO_GROUND_M;
    for (int32_t i = 0; i < parts.step_count; i++) {
        const float y = parts.steps_from_m.y - HOUSE_STEP_DEEP_M * ((float)i + 0.5f);
        const float reach = HOUSE_STEP_HALF_M - STEP_POST_M, x = parts.steps_from_m.x;
        const float top_m = house->floor_m - HOUSE_STEP_UP_M * (float)(i + 1);
        add_close_row(&house->walls, (Vec2[2]){ { x - reach, y }, { x + reach, y } },
                      shape_post((Vec3){ 0, 0, foot }, STEP_POST_M, top_m - foot), &SURFACE_STONE,
                      colliders);
    }
    if (parts.has_wood) {
        const float x = 0.5f * (parts.wood_low.x + parts.wood_high.x);
        add_close_row(&house->walls,
                      (Vec2[2]){ { x, parts.wood_low.y + WOOD_POST_M },
                                 { x, parts.wood_high.y - WOOD_POST_M } },
                      shape_post((Vec3){ 0, 0, foot }, WOOD_POST_M, parts.wood_top_m - foot),
                      &SURFACE_WOOD, colliders);
    }
    for (int32_t i = 0; i < parts.barrel_count; i++) {
        const Vec2 at = plot_to_world(&house->walls, parts.barrels[i]);
        const Shape barrel =
            shape_post((Vec3){ 0, 0, 0 }, parts.barrel_half_m[i], parts.barrel_tall_m[i]);
        add_line(at, at, &barrel, t, colliders);
    }
}

HouseParts house_parts(const House *house, const Terrain *t) {
    const Vec2 half = house->walls.half_m;
    const float bay_m = 2 * half.x / (float)house->bays_x;
    HouseParts parts = { .steps_from_m = { -half.x + bay_m * ((float)house->door + 0.5f),
                                           -half.y - house->veranda_m } };
    const Vec2 foot = plot_to_world(
        &house->walls, (Vec2){ parts.steps_from_m.x, parts.steps_from_m.y - HOUSE_STEP_DEEP_M });
    const float up_m = house->floor_m - terrain_height(t, foot.x, foot.y);
    parts.step_count = (int32_t)fmaxf(ceilf(up_m / HOUSE_STEP_UP_M) - 1, 0);
    if (house->kind == HOUSE_STORE) {
        return parts;
    }
    const float any[4] = { hash_unit(0, 90, house->seed), hash_unit(1, 90, house->seed),
                           hash_unit(2, 90, house->seed), hash_unit(3, 90, house->seed) };
    const float side = any[0] < 0.75f ? -1 : 1; /* mostly the west, which the camera sees */
    const float in = side * (half.x + 0.10f), out = in + side * 2 * WOOD_POST_M;
    parts.has_wood = true;
    parts.wood_low = (Vec2){ fminf(in, out), 0.4f - half.y };
    parts.wood_high = (Vec2){ fmaxf(in, out), parts.wood_low.y + (0.7f + 0.8f * any[1]) * half.y };
    const Vec2 middle =
        plot_to_world(&house->walls, (Vec2){ out, 0.5f * (parts.wood_low.y + parts.wood_high.y) });
    parts.wood_top_m = terrain_height(t, middle.x, middle.y) + 1.15f + 0.3f * any[2];
    parts.barrel_count = 1 + (int32_t)(2.5f * any[3]);
    for (int32_t i = 0; i < parts.barrel_count; i++) {
        const float to_corner = house->door ? 1 : -1;
        parts.barrels[i] = (Vec2){ parts.steps_from_m.x + to_corner * (1.25f + 0.62f * (float)i),
                                   parts.steps_from_m.y - 0.42f };
        parts.barrel_half_m[i] = 0.24f + 0.05f * hash_unit(i, 91, house->seed);
        parts.barrel_tall_m[i] = 0.55f + 0.20f * hash_unit(i, 92, house->seed);
    }
    return parts;
}

HouseLine house_line(const House *house, HouseWall wall) {
    const Vec2 half = house->walls.half_m;
    static const Vec2 OUT[WALL_COUNT] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
    const Vec2 out = OUT[wall], along = { -out.y, out.x };
    const bool is_long = wall == WALL_FRONT || wall == WALL_BACK;
    const float half_long = is_long ? half.x : half.y, half_deep = is_long ? half.y : half.x;
    const int32_t bays = is_long ? house->bays_x : house->bays_y;
    return (HouseLine){ vec2_sub(vec2_scale(out, half_deep), vec2_scale(along, half_long)), along,
                       out, bays, 2 * half_long / (float)bays };
}

Vec3 house_lamp_m(const House *house) {
    const HouseLine front = house_line(house, WALL_FRONT);
    const float along_m = front.bay_m * ((float)(house->bays_x / 2) + 0.5f);
    return (Vec3){ front.left.x + along_m, fminf(front.left.y + ROOM_LAMP_IN_M, 0),
                   ROOM_LAMP_UP_M };
}

void village_fence_in(Village *village, const Plot *plot, int32_t gate) {
    static const Vec2 CORNERS[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
    const Vec2 half = { plot->half_m.x + 0.35f, plot->half_m.y + 0.35f };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 from = { CORNERS[i].x * half.x, CORNERS[i].y * half.y };
        const Vec2 to = { CORNERS[i + 1].x * half.x, CORNERS[i + 1].y * half.y };
        if (i != gate) {
            add_fence(village, plot, from, to);
            continue;
        }
        const float open = 0.5f * GATE_M / vec2_len(vec2_sub(to, from));
        add_fence(village, plot, from, vec2_lerp(from, to, 0.5f - open));
        add_fence(village, plot, vec2_lerp(from, to, 0.5f + open), to);
    }
}

static void add_fence(Village *village, const Plot *plot, Vec2 from, Vec2 to) {
    if (village->fence_count < VILLAGE_FENCES_MAX) {
        village->fences[village->fence_count++] =
            (Fence){ plot_to_world(plot, from), plot_to_world(plot, to) };
    }
}

const Plot *village_prop(const Village *village, const char *name) {
    for (int32_t i = 0; i < village->prop_count; i++) {
        if (!strcmp(village->props[i].what->name, name)) {
            return &village->props[i].plot;
        }
    }
    return NULL;
}

/* posts from the first point up to the last, which the next row has as its first */
static void add_row(Vec2 from, Vec2 to, Shape post,
                    const SurfaceProps *surface, Colliders *colliders) {
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(to, from)) / WALL_STEP_M);
    for (int32_t i = 0; i < steps; i++) {
        post.at = vec2_lerp(from, to, (float)i / (float)steps);
        colliders_add_prop(colliders, &post, surface);
    }
}

/* the last point with it, closer together: her foot stands on them */
static void add_close_row(const Plot *plot, const Vec2 ends[2], Shape post,
                    const SurfaceProps *surface, Colliders *colliders) {
    const Vec2 from = plot_to_world(plot, ends[0]), to = plot_to_world(plot, ends[1]);
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(to, from)) / CLOSE_STEP_M);
    for (int32_t i = 0; i <= steps; i++) {
        post.at = vec2_lerp(from, to, (float)i / (float)steps);
        colliders_add_prop(colliders, &post, surface);
    }
}

/* thin posts from the first point to the last with it, each on the ground where it stands */
static void add_line(Vec2 from, Vec2 to, const Shape *like, const Terrain *t,
                     Colliders *colliders) {
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(to, from)) / THIN_STEP_M);
    for (int32_t i = 0; i <= steps; i++) {
        add_post(steps ? vec2_lerp(from, to, (float)i / (float)steps) : from, like,
                 &SURFACE_HARD_SOIL, t, colliders);
    }
}

static void add_post(Vec2 at, const Shape *like, const SurfaceProps *surface, const Terrain *t,
                     Colliders *colliders) {
    const float ground_m = terrain_height(t, at.x, at.y);
    Shape post = *like;
    post.at = at;
    post.z0 = ground_m - INTO_GROUND_M;
    post.z1 = ground_m + like->z1;
    colliders_add_prop(colliders, &post, surface);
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
