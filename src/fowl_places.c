/* where birds can sit, feed and fish, found once from what stands in the village and round the lake;
 * and what is in their way in the air */
#include <math.h>

#include "bell_tower.h"
#include "fowl.h"
#include "hash.h"
#include "roof_fire.h"
#include "tree_form.h"

#define RIDGE_BEAM_M 0.375f /* on the roll of straw lies a beam, so far over the ridge; */
#define RIDGE_TILES_M 0.13f /* or on tiles a low wall: village_house.c */
#define FENCE_LONG_M 2.5f
#define TREES_WITHIN_M 40.0f
#define TREES_USED 14
#define CROWN_BOUGHS 3
#define EAVES_OUT_M 0.35f /* before the wall, under the roof */
#define GROUND_TRIES 400
#define GROUND_WITHIN_M 15.0f
#define GROUND_CLEAR_M 1.1f
#define LOW_GRASS_M 0.05f
#define GROUNDS_APART_M 7.0f
#define SHALLOW_M 0.17f /* a heron stands so deep, */
#define SHORE_M 0.9f    /* or a little deeper, so far from dry land */
#define RAYS 48
#define RIDGE_ROLL_M 0.70f /* over and beside the line of the ridge: the roll and its timbers */
#define ARM_THICK_M 0.07f /* of a lantern post */
#define GABLE_FROM_M 0.30f /* no slope rises so much in one step */
#define TRUNK_ROOM_M 0.25f

static void add_roost(Fowls *fowls, const FowlRoost *roost);
static void add_ridge(Fowls *fowls, const House *house, int32_t number);
static void add_tower_ridge(Fowls *fowls, const TempleBell *bell);
static void add_eaves(Fowls *fowls, const House *house, int32_t number, const Terrain *terrain);
static void add_fences(Fowls *fowls, const Village *village, const Terrain *terrain);
static float fence_top_m(const Terrain *terrain, Vec2 at);
static bool fence_is_whole(const FowlRoost *roost, const FowlSurroundings *around);
static void add_posts(Fowls *fowls, const Village *village, const Terrain *terrain);
static void add_crown(Fowls *fowls, const Tree *tree, int32_t number);
static void find_grounds(Fowls *fowls, const FowlSurroundings *around);
static float grass_round_m(const Grass *grass, Vec2 at);
static float room_round_m(const Village *village, Vec2 at);
static void find_shallows(Fowls *fowls, const FowlSurroundings *around);

void fowl_find_places(Fowls *fowls, const FowlSurroundings *around) {
    const Village *village = around->village;
    const Terrain *terrain = around->land.terrain;
    for (int32_t i = 0; i < village->house_count; i++) {
        add_ridge(fowls, &village->houses[i], i);
        add_eaves(fowls, &village->houses[i], i, terrain);
    }
    add_tower_ridge(fowls, around->bell);
    add_posts(fowls, village, terrain);
    add_fences(fowls, village, terrain);
    int32_t used = 0;
    for (int32_t i = 0; i < around->trees->count && used < TREES_USED; i++) {
        const Tree *tree = &around->trees->items[i];
        const Vec2 foot = { tree->foot.x, tree->foot.y };
        if (vec2_len(vec2_sub(foot, village->middle_m)) < TREES_WITHIN_M) {
            add_crown(fowls, tree, i);
            used++;
        }
    }
    find_grounds(fowls, around);
    find_shallows(fowls, around);
}

static void add_roost(Fowls *fowls, const FowlRoost *roost) {
    if (fowls->roost_count < FOWL_ROOSTS_MAX) {
        fowls->roosts[fowls->roost_count++] = *roost;
    }
}

static Vec3 on_house(const House *house, Vec2 local, float z) {
    const Vec2 at = plot_to_world(&house->walls, local);
    return (Vec3){ at.x, at.y, z };
}

/* what lies along the ridge, and is sat on */
static float ridge_over_m(const House *house) {
    return house->kind == HOUSE_STORE ? RIDGE_TILES_M : RIDGE_BEAM_M;
}

static void add_ridge(Fowls *fowls, const House *house, int32_t number) {
    const float half = house->walls.half_m.x + house->eave_out_m - house->gable_in_m;
    const float z = house->wall_top_m + house->roof_thick_m +
                    house->walls.half_m.y * house->roof_rise + ridge_over_m(house);
    add_roost(fowls, &(FowlRoost){ .kind = ROOST_RIDGE,
                                   .from = on_house(house, (Vec2){ -half, 0 }, z),
                                   .to = on_house(house, (Vec2){ half, 0 }, z),
                                   .way_in = { 0, 0, 1 },
                                   .house = number,
                                   .tree = FOWL_NOWHERE,
                                   .stands = COLLIDER_NONE });
}

/* on the round beam over the tiles */
static void add_tower_ridge(Fowls *fowls, const TempleBell *bell) {
    if (!bell->is_there) {
        return;
    }
    const float half = TOWER_HALF_LONG_M, up_m = TOWER_RIDGE_UP_M + TOWER_RIDGE_BEAM_M;
    add_roost(fowls, &(FowlRoost){ .kind = ROOST_RIDGE,
                                   .from = bell_to_world(bell, (Vec3){ -half, 0, up_m }),
                                   .to = bell_to_world(bell, (Vec3){ half, 0, up_m }),
                                   .way_in = { 0, 0, 1 },
                                   .house = FOWL_NOWHERE,
                                   .tree = FOWL_NOWHERE,
                                   .stands = COLLIDER_NONE });
}

/* the dry strip along its back */
static void add_eaves(Fowls *fowls, const House *house, int32_t number, const Terrain *terrain) {
    const Vec2 half = house->walls.half_m;
    const float y = half.y + EAVES_OUT_M;
    Vec3 from = on_house(house, (Vec2){ -0.7f * half.x, y }, 0);
    Vec3 to = on_house(house, (Vec2){ 0.7f * half.x, y }, 0);
    from.z = terrain_height(terrain, from.x, from.y);
    to.z = terrain_height(terrain, to.x, to.y);
    const Vec3 wall = on_house(house, (Vec2){ -0.7f * half.x, half.y }, from.z);
    const Vec3 out = vec3_norm(vec3_sub(from, wall));
    add_roost(fowls, &(FowlRoost){ .kind = ROOST_EAVES,
                                   .from = from,
                                   .to = to,
                                   .way_in = vec3_norm((Vec3){ out.x, out.y, 0.15f }),
                                   .house = number,
                                   .tree = FOWL_NOWHERE,
                                   .stands = COLLIDER_NONE });
}

static void add_fences(Fowls *fowls, const Village *village, const Terrain *terrain) {
    for (int32_t i = 0; i < village->fence_count; i++) {
        const Fence *fence = &village->fences[i];
        const Vec2 from = fence->from_m, to = fence->to_m;
        if (vec2_len(vec2_sub(to, from)) >= FENCE_LONG_M) {
            add_roost(fowls, &(FowlRoost){ .kind = ROOST_FENCE,
                                           .from = { from.x, from.y, fence_top_m(terrain, from) },
                                           .to = { to.x, to.y, fence_top_m(terrain, to) },
                                           .way_in = { 0, 0, 1 },
                                           .house = FOWL_NOWHERE,
                                           .tree = FOWL_NOWHERE,
                                           .stands = COLLIDER_NONE });
        }
    }
}

static float fence_top_m(const Terrain *terrain, Vec2 at) {
    return terrain_height(terrain, at.x, at.y) + VILLAGE_FENCE_PANEL.tall_m;
}

/* does each panel of it still stand? */
static bool fence_is_whole(const FowlRoost *roost, const FowlSurroundings *around) {
    const Vec2 from = { roost->from.x, roost->from.y };
    const Vec2 along = vec2_sub((Vec2){ roost->to.x, roost->to.y }, from);
    const Village *village = around->village;
    for (int32_t i = 0; i < village->prop_count; i++) {
        const PlacedProp *prop = &village->props[i];
        const Vec2 off = vec2_sub(prop->plot.at_m, from);
        const float share = clampf(vec2_dot(off, along) / vec2_dot(along, along), 0, 1);
        if (prop->what == &VILLAGE_FENCE_PANEL &&
            vec2_len(vec2_sub(off, vec2_scale(along, share))) < 0.2f &&
            !colliders_get(around->colliders, prop->first_collider)->alive) {
            return false;
        }
    }
    return true;
}

static void add_posts(Fowls *fowls, const Village *village, const Terrain *terrain) {
    for (int32_t i = 0; i < village->post_count; i++) {
        const Vec2 foot = village->posts[i].foot_m;
        const float ground_m = terrain_height(terrain, foot.x, foot.y);
        const Vec2 arm = vec2_scale(vec2_rot((Vec2){ 1, 0 }, village->posts[i].arm_rad),
                                    VILLAGE_POST_ARM_M);
        const Vec3 top = { foot.x, foot.y, ground_m + VILLAGE_POST_UP_M };
        const Vec3 on_arm = { foot.x + arm.x, foot.y + arm.y,
                              ground_m + VILLAGE_POST_HOOK_M + ARM_THICK_M };
        add_roost(fowls, &(FowlRoost){ .kind = ROOST_POST,
                                       .from = top,
                                       .to = on_arm,
                                       .way_in = { 0, 0, 1 },
                                       .house = FOWL_NOWHERE,
                                       .tree = FOWL_NOWHERE,
                                       .stands = village->props[village->posts[i].prop]
                                                     .first_collider });
    }
}

/* on the highest cloud of needles, and on those that stand out farthest in the upper half */
static void add_crown(Fowls *fowls, const Tree *tree, int32_t number) {
    static TreeForm form; /* too large for the stack */
    tree_form(tree, &form);
    const float high = TREE_CLOUD_SHAPE[tree->kind].high;
    bool is_taken[TREE_CLOUDS_MAX] = { false };
    for (int32_t nth = 0; nth <= CROWN_BOUGHS; nth++) {
        int32_t best = -1;
        float best_m = -INFINITY;
        for (int32_t i = 0; i < form.cloud_count; i++) {
            const Vec3 at = form.clouds[i].middle;
            const float out_m = at.z > 0.55f * tree->height_m ? hypotf(at.x, at.y) : -INFINITY;
            const float score = nth == 0 ? at.z : out_m;
            if (!is_taken[i] && score > best_m) {
                best = i;
                best_m = score;
            }
        }
        if (best < 0) {
            return;
        }
        const TreeCloud *cloud = &form.clouds[best];
        for (int32_t i = 0; i < form.cloud_count; i++) { /* the next one on another side */
            const Vec3 off = vec3_sub(form.clouds[i].middle, cloud->middle);
            is_taken[i] = is_taken[i] || vec3_len(off) < 1.2f;
        }
        const Vec3 top = vec3_add(tree->foot, vec3_add(cloud->middle,
                                                       (Vec3){ 0, 0, high * cloud->half_m }));
        const Vec3 side = { 0.8f * cloud->out.x, 0.8f * cloud->out.y, 1 };
        const float half = 0.5f * cloud->half_m;
        add_roost(fowls, &(FowlRoost){ .kind = ROOST_CROWN,
                                       .from = { top.x - half, top.y, top.z - 0.02f },
                                       .to = { top.x + half, top.y, top.z - 0.02f },
                                       .way_in = vec3_norm(side),
                                       .house = FOWL_NOWHERE,
                                       .tree = number,
                                       .stands = tree->solid });
    }
}

/* how long the grass is there, on the mean: in tall grass no sparrow sees who comes */
static float grass_round_m(const Grass *grass, Vec2 at) {
    float sum_m = 0;
    for (int32_t i = 0; i < 9; i++) {
        const Vec2 off = { 1.2f * (float)(i % 3 - 1), 1.2f * (float)(i / 3 - 1) };
        const GroundCell cell = ground_cell_of(vec2_add(at, off));
        if (grass->is_sown && ground_contains(grass->grid, cell.ix, cell.iy)) {
            const int32_t k = ground_index(grass->grid, cell.ix, cell.iy);
            sum_m += 0.01f * (float)grass->length_cm[k] * (float)grass->cover[k] / UINT8_MAX;
        }
    }
    return sum_m / 9;
}

/* the widest free places near the middle of the village, some way from each other */
static void find_grounds(Fowls *fowls, const FowlSurroundings *around) {
    const Village *village = around->village;
    for (int32_t nth = 0; nth < FOWL_GROUNDS_MAX; nth++) {
        Vec2 best = { 0, 0 };
        float best_m = GROUND_CLEAR_M;
        for (int32_t i = 0; i < GROUND_TRIES; i++) {
            const float turn = TAU_F * hash_unit(i, nth, 0xf001u);
            const float far_m = GROUND_WITHIN_M * sqrtf(hash_unit(i, nth, 0xf002u));
            const Vec2 at = { village->middle_m.x + far_m * cosf(turn),
                              village->middle_m.y + far_m * sinf(turn) };
            const Vec3 up = terrain_normal(around->land.terrain, at.x, at.y);
            const bool is_open = up.z > 0.97f && grass_round_m(around->grass, at) < LOW_GRASS_M;
            float room_m = is_open ? room_round_m(village, at) : 0;
            for (int32_t k = 0; k < fowls->ground_count; k++) {
                const Vec3 other = fowls->grounds[k];
                if (hypotf(other.x - at.x, other.y - at.y) < GROUNDS_APART_M) {
                    room_m = 0;
                }
            }
            if (room_m > best_m) {
                best_m = room_m;
                best = at;
            }
        }
        if (best_m > GROUND_CLEAR_M) {
            fowls->grounds[fowls->ground_count++] =
                (Vec3){ best.x, best.y, terrain_height(around->land.terrain, best.x, best.y) };
        }
    }
}

/* from there to the nearest eaves, well, fence or thing */
static float room_round_m(const Village *village, Vec2 at) {
    float room_m = village->has_well ? plot_gap(&village->well, at) : INFINITY;
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        room_m = fminf(room_m, plot_gap(&house->walls, at) -
                                   fmaxf(house->eave_out_m, house->veranda_m + HOUSE_STEP_DEEP_M));
    }
    for (int32_t i = 0; i < village->prop_count; i++) {
        room_m = fminf(room_m, plot_gap(&village->props[i].plot, at));
    }
    return village->has_torii ? fminf(room_m, plot_gap(&village->torii, at)) : room_m;
}

static void find_shallows(Fowls *fowls, const FowlSurroundings *around) {
    const Biomes *map = around->land.biomes;
    const Vec2 middle = map->places[PLACE_POND].at_m;
    fowls->water_m = map->pond_level_m;
    for (int32_t i = 0; i < RAYS && fowls->shallow_count < FOWL_SHALLOWS_MAX; i += 2) {
        const float turn = TAU_F * (float)i / RAYS;
        const Vec2 way = { cosf(turn), sinf(turn) };
        for (float r = 1.5f * map->places[PLACE_POND].radius_m; r > 2; r -= 0.1f) {
            const Vec2 at = vec2_add(middle, vec2_scale(way, r));
            const Vec2 back = vec2_add(at, vec2_scale(way, SHORE_M));
            const float bed_m = terrain_height(around->land.terrain, at.x, at.y);
            const float bank_m = terrain_height(around->land.terrain, back.x, back.y);
            if (bed_m < fowls->water_m - SHALLOW_M) {
                if (bank_m > fowls->water_m - SHALLOW_M) {
                    fowls->shallows[fowls->shallow_count++] = (Vec3){ at.x, at.y, bed_m };
                }
                break;
            }
        }
    }
}

bool fowl_roost_holds(const FowlRoost *roost, const FowlSurroundings *around) {
    if (roost->tree != FOWL_NOWHERE && around->trees->items[roost->tree].is_felled) {
        return false;
    }
    if (roost->house != FOWL_NOWHERE && around->roofs->all[roost->house].has_burnt) {
        return false;
    }
    if (roost->kind == ROOST_FENCE) {
        return fence_is_whole(roost, around);
    }
    return roost->stands == COLLIDER_NONE || colliders_get(around->colliders, roost->stands)->alive;
}

Vec3 fowl_seat_on(const FowlRoost *roost, const Fowl *bird, int32_t many,
                  const FowlSurroundings *around) {
    if (roost->kind == ROOST_POST) { /* one on its top, the other on its arm */
        return bird->place == 0 ? roost->from : roost->to;
    }
    const Vec3 along = vec3_sub(roost->to, roost->from);
    const float long_m = vec3_len(along);
    const float apart_m = fminf(FOWL_BUILD[bird->kind].apart_m, long_m / (float)many);
    const float loose = 0.7f * (fowl_own(bird, 0x5ea7u) - 0.5f);
    const float off_m = apart_m * ((float)bird->place + loose - 0.5f * (float)(many - 1));
    const float share = long_m > 0 ? clampf(0.5f + off_m / long_m, 0, 1) : 0;
    Vec3 seat = vec3_add(roost->from, vec3_scale(along, share));
    if (roost->kind == ROOST_EAVES) {
        seat.z = terrain_height(around->land.terrain, seat.x, seat.y);
    } else if (roost->kind == ROOST_FENCE) {
        seat.z = fence_top_m(around->land.terrain, (Vec2){ seat.x, seat.y });
    } else if (roost->tree != FOWL_NOWHERE) {
        const Tree *tree = &around->trees->items[roost->tree];
        const float bends = tree_bend_at(tree, seat.z - tree->foot.z);
        const Vec2 tip = around->trees->sway[roost->tree].tip_m;
        seat.x += bends * tip.x;
        seat.y += bends * tip.y;
    }
    return seat;
}

float fowl_top_m(const FowlSurroundings *around, Vec2 at, int32_t but) {
    float top_m = terrain_height(around->land.terrain, at.x, at.y);
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        const float reach_m = house->walls.half_m.x + house->walls.half_m.y;
        if (fabsf(at.x - house->walls.at_m.x) < reach_m &&
            fabsf(at.y - house->walls.at_m.y) < reach_m) {
            top_m = fmaxf(top_m, house_roof_m(house, at) + RIDGE_BEAM_M);
        }
    }
    const Trees *trees = around->trees;
    const TreeSquares near = trees_squares(trees, at, 5);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        for (int32_t k = trees->first_in_square[y * trees->squares_x + near.x0];
             k < trees->first_in_square[y * trees->squares_x + near.x1 + 1]; k++) {
            const Tree *tree = &trees->items[k];
            const float far_m = hypotf(at.x - tree->foot.x, at.y - tree->foot.y);
            if (k != but && !tree->is_felled && far_m < tree->crown_m) {
                const float in = 1 - far_m / tree->crown_m;
                const float low_m = tree->crown_base_m;
                top_m = fmaxf(top_m, tree->foot.z + lerpf(low_m, tree->height_m, sqrtf(in)));
            }
        }
    }
    return top_m;
}

static void push_out(Vec3 *mps, Vec3 out) {
    const float into = vec3_dot(*mps, out);
    if (into < 0) {
        *mps = vec3_sub(*mps, vec3_scale(out, into));
    }
}

/* the shorter way out: up through the straw, or back out over the eaves or the walls */
static void out_of_house(const House *house, Vec3 was, Vec3 *at, Vec3 *mps) {
    const Vec2 p = plot_to_local(&house->walls, (Vec2){ at->x, at->y });
    const float top_m = house_roof_m(house, (Vec2){ at->x, at->y }) +
                        (fabsf(p.y) < RIDGE_ROLL_M ? ridge_over_m(house) : 0);
    if (at->z >= top_m) { /* over it, or beside it: then the top is nowhere */
        return;
    }
    const bool in_straw = at->z > top_m - house->roof_thick_m - ridge_over_m(house);
    const float past_m = in_straw || at->z > house->wall_top_m ? house->eave_out_m : 0;
    const float in_x = house->walls.half_m.x + past_m - fabsf(p.x);
    const float in_y = house->walls.half_m.y + past_m - fabsf(p.y);
    if (in_x <= 0 || in_y <= 0) {
        return;
    }
    const float under_m = top_m - at->z;
    if (under_m < fminf(in_x, in_y) && under_m > GABLE_FROM_M) { /* the upright gable over a hip */
        const Vec2 back = vec2_norm((Vec2){ was.x - at->x, was.y - at->y });
        at->x = was.x;
        at->y = was.y;
        push_out(mps, (Vec3){ back.x, back.y, 0 });
        return;
    }
    if (under_m < fminf(in_x, in_y)) {
        at->z = top_m;
        push_out(mps, (Vec3){ 0, 0, 1 });
        return;
    }
    const Vec2 to = in_x < in_y ? (Vec2){ p.x + copysignf(in_x, p.x), p.y }
                                : (Vec2){ p.x, p.y + copysignf(in_y, p.y) };
    const Vec2 world = plot_to_world(&house->walls, to);
    const Vec2 out = vec2_norm(vec2_sub(world, (Vec2){ at->x, at->y }));
    at->x = world.x;
    at->y = world.y;
    push_out(mps, (Vec3){ out.x, out.y, 0 });
}

void fowl_keep_out(const FowlSurroundings *around, Vec3 was, Vec3 *at, Vec3 *mps) {
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        const float reach_m = house->walls.half_m.x + house->walls.half_m.y;
        if (fabsf(at->x - house->walls.at_m.x) < reach_m &&
            fabsf(at->y - house->walls.at_m.y) < reach_m) {
            out_of_house(house, was, at, mps);
        }
    }
    const Trees *trees = around->trees;
    const TreeSquares near = trees_squares(trees, (Vec2){ at->x, at->y }, 1);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        for (int32_t k = trees->first_in_square[y * trees->squares_x + near.x0];
             k < trees->first_in_square[y * trees->squares_x + near.x1 + 1]; k++) {
            const Tree *tree = &trees->items[k];
            const Vec2 off = { at->x - tree->foot.x, at->y - tree->foot.y };
            const float room_m = tree->trunk_m + TRUNK_ROOM_M, far_m = vec2_len(off);
            if (!tree->is_felled && far_m < room_m &&
                at->z < tree->foot.z + 0.85f * tree->height_m) {
                const Vec2 out = far_m > 1e-3f ? vec2_scale(off, 1 / far_m) : (Vec2){ 1, 0 };
                at->x = tree->foot.x + room_m * out.x;
                at->y = tree->foot.y + room_m * out.y;
                push_out(mps, (Vec3){ out.x, out.y, 0 });
            }
        }
    }
    const float ground_m = terrain_height(around->land.terrain, at->x, at->y);
    if (at->z < ground_m) {
        at->z = ground_m;
        push_out(mps, (Vec3){ 0, 0, 1 });
    }
}
