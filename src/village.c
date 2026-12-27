#include "village.h"

#include <math.h>
#include <string.h>

#include "rng.h"

#define WAYS_MAX 512
#define VILLAGE_SALT 0x76696c6cu /* keeps its chances apart from those of the other systems */
#define TRIES 900                /* places looked at for each thing that is built */
#define ROUNDS 8     /* each with land a little steeper and farther out than the one before */
#define DROP_M 0.75f /* between the highest and the lowest ground under a house, at first */
#define MORE_DROP_M 0.2f
#define MOST_DROP_M 1.35f
#define HOUSES_REACH_M 34.0f /* of their middles from that of the village */
#define MORE_REACH_M 1.5f
#define FROM_WAY_M 1.5f  /* between the middle of a path and an eave */
#define NEAR_WAY_M 15.0f /* no house stands farther from a path, at first */
#define APART_M 1.7f     /* between two houses: one walks through there */
#define TURNED_RAD 0.16f /* a house is that much askew at most */
#define FLOOR_UP_M 0.38f /* over the highest ground under it */
#define STEPS_MAX 6      /* more, and a ladder leads to the door */
#define PLOT_DROP_M 1.3f
#define TORII_AT_M 27.0f /* from the middle, along the path */
#define TORII_HALF_M 1.75f
#define TORII_FREE_M 0.95f /* from the middle of a post to that of any path */
#define SAMPLE_M 0.45f     /* a brook is a metre wide */
#define WAY_FREE_M 0.8f    /* beside the middle of a path, up to anything solid */
#define WAY_LONG_M 3.0f    /* from one point of a path to the next, see biomes.h */
#define NOWHERE 1e9f

typedef struct {
    Vec2 from, to;
} Way;

typedef struct { /* what is known while the village is laid out */
    Village *village;
    MappedLand land;
    Rng rng;
    Way ways[WAYS_MAX];
    int32_t way_count;
    float drop_m, reach_m, near_way_m;
} Site;

typedef struct { /* what a place for something has to keep to */
    float apart_m, from_way_m, drop_m;
} Keep;

static void collect_ways(Site *site);
static void add_houses(Site *site, HouseKind kind, int32_t wanted);
static House house_of(Site *site, HouseKind kind);
static bool find_house_place(Site *site, House *house);
static float house_cost(const Site *site, const House *house, Vec2 way_at);
static bool parts_are_bad(const Site *site, House *house);
static void set_heights(House *house, const Terrain *t);
static void set_bays(House *house);
static void add_well(Site *site);
static void add_props(Site *site);
static bool find_prop_place(const Site *site, const VillageProp *what, Plot *plot);
static bool find_near_well(const Site *site, Vec2 *out_at);
static float free_place(const Site *site, float out_m, Vec2 *out_at);
static void add_torii(Site *site);
static void add_racks(Site *site, Keep keep);
static void add_plots(Site *site);
static void add_fence_panels(Village *village);
static float yard_deep(const House *house);
static Plot lot_of(const House *house);
static bool is_free(const Site *site, const Plot *plot, Keep keep);
static bool is_dry_and_near(const Site *site, const Plot *plot);
static float way_near(const Site *site, Vec2 at, Vec2 *out_at, Vec2 *out_along);
static bool is_on_a_way(const Site *site, const Plot *plot, float margin_m);

void village_make(Village *village, MappedLand land, uint32_t seed) {
    memset(village, 0, sizeof *village);
    if (!land.biomes->biome) {
        return;
    }
    village->is_there = true;
    village->middle_m = land.biomes->places[PLACE_VILLAGE].at_m;
    Site site = { .village = village,
                  .land = land,
                  .drop_m = DROP_M,
                  .reach_m = HOUSES_REACH_M,
                  .near_way_m = NEAR_WAY_M };
    rng_seed(&site.rng, seed ^ VILLAGE_SALT);
    collect_ways(&site);
    add_torii(&site);
    add_well(&site);
    add_props(&site);
    const int32_t houses =
        VILLAGE_HOUSES_MIN + 2 + (int32_t)rng_range(&site.rng, 0, VILLAGE_HOUSES_MAX - 9);
    for (int32_t round = 0; round < ROUNDS && village->house_count < houses; round++) {
        add_houses(&site, HOUSE_LARGE, VILLAGE_LARGE);
        add_houses(&site, HOUSE_FARM, houses);
        site.drop_m = fminf(site.drop_m + MORE_DROP_M, MOST_DROP_M);
        site.reach_m += MORE_REACH_M;
        site.near_way_m += 2 * MORE_REACH_M;
    }
    do {
        add_houses(&site, HOUSE_STORE, village->house_count + VILLAGE_STORES_MAX);
        site.reach_m += MORE_REACH_M;
    } while (village->store_count == 0 && site.reach_m < VILLAGE_REACH_M);
    add_racks(&site, (Keep){ 1.3f, 1.0f, 0.9f });
    if (village->rack_count == 0) { /* closer to the houses, and on steeper ground */
        add_racks(&site, (Keep){ 0.4f, 0.9f, 1.6f });
    }
    add_plots(&site);
    add_fence_panels(village);
}

PlacedProp *village_add_prop(Village *village, const VillageProp *what, const Plot *plot) {
    if (village->prop_count == VILLAGE_PROPS_MAX) {
        return NULL;
    }
    PlacedProp *prop = &village->props[village->prop_count++];
    *prop = (PlacedProp){ .what = what, .plot = *plot };
    return prop;
}

/* the paths near the middle, each once for every place that it leads to */
static void collect_ways(Site *site) {
    const Biomes *map = site->land.biomes;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        const PathSpan span = map->paths[p];
        for (int32_t i = span.first; i + 1 < span.first + span.count; i++) {
            const Way way = { map->path_points[i], map->path_points[i + 1] };
            const float far_m = vec2_len(vec2_sub(way.from, site->village->middle_m));
            if (far_m < VILLAGE_REACH_M + NEAR_WAY_M && site->way_count < WAYS_MAX) {
                site->ways[site->way_count++] = way;
            }
        }
    }
}

/* until there are `wanted` buildings, or no more room */
static void add_houses(Site *site, HouseKind kind, int32_t wanted) {
    Village *village = site->village;
    while (village->house_count < wanted) {
        House house = house_of(site, kind);
        if (!find_house_place(site, &house)) {
            return;
        }
        set_heights(&house, site->land.terrain);
        village->houses[village->house_count++] = house;
        village->store_count += kind == HOUSE_STORE;
    }
}

static House house_of(Site *site, HouseKind kind) {
    static const struct {
        int32_t bays_x, more_x, bays_y;
        float rise, thick_m, eave_out_m, veranda_m;
    } KINDS[] = {
        [HOUSE_FARM] = { 4, 2, 3, 0.95f, 0.38f, 0.85f, 0.75f },
        [HOUSE_LARGE] = { 6, 2, 4, 0.90f, 0.45f, 1.00f, 0.95f },
        [HOUSE_STORE] = { 2, 2, 2, 0.62f, 0.12f, 0.55f, 0 },
    };
    House house = { .kind = kind, .seed = rng_u32(&site->rng) };
    house.bays_x =
        KINDS[kind].bays_x + (int32_t)rng_range(&site->rng, 0, (float)KINDS[kind].more_x);
    house.bays_y = KINDS[kind].bays_y;
    house.roof_rise = KINDS[kind].rise + rng_range(&site->rng, -0.06f, 0.06f);
    house.eave_out_m = KINDS[kind].eave_out_m;
    house.roof_thick_m = KINDS[kind].thick_m;
    const bool has_veranda = kind == HOUSE_LARGE || rng_unit(&site->rng) < 0.5f;
    house.veranda_m = has_veranda ? KINDS[kind].veranda_m : 0;
    house.has_smoke = kind != HOUSE_STORE && rng_unit(&site->rng) < 0.6f;
    const float bay_m = HOUSE_BAY_M * rng_range(&site->rng, 0.94f, 1.04f); /* no two rulers alike */
    house.walls.half_m =
        (Vec2){ 0.5f * bay_m * (float)house.bays_x, 0.5f * bay_m * (float)house.bays_y };
    const float deep_m = house.walls.half_m.y + house.eave_out_m;
    const float gable = kind == HOUSE_LARGE ? 0.5f : rng_unit(&site->rng) < 0.4f ? 0.72f : 1;
    house.gable_in_m = kind == HOUSE_STORE ? 0 : gable * deep_m;
    set_bays(&house);
    return house;
}

/* the best of many places by chance, turned to the south as far as the path there lets it */
static bool find_house_place(Site *site, House *house) {
    float least = NOWHERE;
    Plot best = house->walls;
    for (int32_t i = 0; i < TRIES; i++) {
        const float turn = rng_range(&site->rng, 0, TAU_F);
        const float out = site->reach_m * sqrtf(rng_unit(&site->rng));
        const float askew = rng_range(&site->rng, -TURNED_RAD, TURNED_RAD);
        Vec2 way_at, along;
        house->walls.at_m =
            vec2_add(site->village->middle_m, vec2_scale((Vec2){ cosf(turn), sinf(turn) }, out));
        if (way_near(site, house->walls.at_m, &way_at, &along) > site->near_way_m) {
            continue;
        }
        const float way_turn = atan2f(along.y, along.x);
        house->walls.turn_rad = way_turn;
        for (int32_t quarter = 1; quarter < 4; quarter++) {
            const float other = way_turn + 0.5f * PI_F * (float)quarter;
            if (cosf(other) > cosf(house->walls.turn_rad)) { /* more to the south */
                house->walls.turn_rad = other;
            }
        }
        house->walls.turn_rad = remainderf(house->walls.turn_rad + askew, TAU_F);
        const float cost = house_cost(site, house, way_at);
        if (cost < least) {
            const Plot lot = lot_of(house);
            const Keep keep = { APART_M, FROM_WAY_M, NOWHERE };
            if (plot_drop(site->land.terrain, &house->walls, NULL, NULL) <= site->drop_m &&
                !is_on_a_way(site, &house->walls, house->eave_out_m + FROM_WAY_M) &&
                !parts_are_bad(site, house) && is_free(site, &lot, keep)) {
                least = cost;
                best = house->walls;
            }
        }
    }
    house->walls = best;
    return least < NOWHERE;
}

/* a yard may lie on a path, but not the steps, of which there are not many, and the barrels */
static bool parts_are_bad(const Site *site, House *house) {
    set_heights(house, site->land.terrain);
    const HouseParts parts = house_parts(house, site->land.terrain);
    const float half_long_m = 0.5f * HOUSE_STEP_DEEP_M * (float)parts.step_count;
    const Plot steps = { plot_to_world(&house->walls, (Vec2){ parts.steps_from_m.x,
                                                              parts.steps_from_m.y - half_long_m }),
                         { HOUSE_STEP_HALF_M, half_long_m },
                         house->walls.turn_rad };
    Vec2 way_at, along;
    for (int32_t i = 0; i < parts.barrel_count; i++) {
        const Vec2 at = plot_to_world(&house->walls, parts.barrels[i]);
        if (way_near(site, at, &way_at, &along) < parts.barrel_half_m[i] + WAY_FREE_M) {
            return true;
        }
    }
    return parts.step_count > STEPS_MAX || is_on_a_way(site, &steps, WAY_FREE_M);
}

/* Large houses near the square, the others along the paths, storehouses beside a house: metres,
 * more or less. */
static float house_cost(const Site *site, const House *house, Vec2 way_at) {
    const Vec2 at = house->walls.at_m;
    const float out_m = vec2_len(vec2_sub(at, site->village->middle_m));
    const float way_m = vec2_len(vec2_sub(at, way_at));
    const float drop_m = plot_drop(site->land.terrain, &house->walls, NULL, NULL);
    float cost = 0.7f * out_m + 0.5f * way_m + 9 * drop_m;
    if (house->kind == HOUSE_LARGE) {
        cost = 1.5f * out_m + 9 * drop_m;
    } else if (house->kind == HOUSE_STORE) {
        float beside_m = NOWHERE;
        for (int32_t i = 0; i < site->village->house_count; i++) {
            const House *other = &site->village->houses[i];
            if (other->kind != HOUSE_STORE) {
                beside_m = fminf(beside_m, plot_gap(&other->walls, at));
            } else if (vec2_len(vec2_sub(at, other->walls.at_m)) < 14) {
                cost += 20;
            }
        }
        cost += 2 * beside_m;
    }
    return cost;
}

static void set_heights(House *house, const Terrain *t) {
    static const float WALL_M[] = { [HOUSE_FARM] = 2.65f,
                                    [HOUSE_LARGE] = 2.95f,
                                    [HOUSE_STORE] = 3.3f };
    float high_m;
    plot_drop(t, &house->walls, &house->ground_m, &high_m);
    house->floor_m = high_m + FLOOR_UP_M;
    house->wall_top_m = house->floor_m + WALL_M[house->kind];
}

static void set_bays(House *house) {
    for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
        for (int32_t i = 0; i < HOUSE_BAYS_MAX; i++) {
            const float any = hash_unit(i, wall, house->seed);
            BayKind bay = any < 0.45f ? BAY_BOARDS : BAY_PLASTER;
            if (house->kind == HOUSE_STORE) {
                bay = BAY_PLASTER;
            } else if (wall == WALL_FRONT) {
                bay = any < 0.18f ? BAY_BOARDS : BAY_PAPER;
            } else if (wall != WALL_BACK && any > 0.72f) {
                bay = BAY_PAPER;
            }
            house->bay[wall][i] = (uint8_t)bay;
        }
    }
    /* the earth floor with the hearth is at one end, and there is the way in */
    const bool is_right = (house->seed & 1) != 0;
    house->door = house->kind == HOUSE_STORE ? house->bays_x / 2 : is_right ? house->bays_x - 1 : 0;
    if (house->kind == HOUSE_FARM) {
        house->bay[WALL_FRONT][is_right ? 0 : house->bays_x - 1] = BAY_PLASTER;
        house->bay[WALL_FRONT][house->bays_x / 2] = BAY_PAPER;
    }
    house->bay[WALL_FRONT][house->door] = BAY_DOOR;
}

/* beside the middle of the square, where the most room is between the paths */
static void add_well(Site *site) {
    Village *village = site->village;
    village->well = (Plot){ { 0, 0 }, { 0.62f, 0.62f }, 0.3f };
    village->has_well = free_place(site, VILLAGE_SQUARE_M - 1.9f, &village->well.at_m) > 1.6f;
}

static void add_props(Site *site) {
    Village *village = site->village;
    for (int32_t i = 0; i < VILLAGE_PROP_COUNT; i++) {
        const VillageProp *what = &VILLAGE_PROPS[i];
        Plot plot = { .half_m = what->half_m, .turn_rad = what->turn_rad };
        if (find_prop_place(site, what, &plot)) {
            village_add_prop(village, what, &plot);
        }
    }
}

static bool find_prop_place(const Site *site, const VillageProp *what, Plot *plot) {
    const Village *village = site->village;
    Vec2 way_at, along;
    switch (what->place) {
    case BY_THE_WELL:
        plot->at_m = plot_to_world(&village->well, what->at_m);
        plot->turn_rad += village->well.turn_rad;
        return village->has_well;
    case BY_THE_GATE:
        plot->at_m = plot_to_world(&village->torii, what->at_m);
        plot->turn_rad += village->torii.turn_rad;
        /* on some islands another path runs close by */
        return village->has_torii && !is_on_a_way(site, plot, WAY_FREE_M);
    case NEAR_THE_WELL: return village->has_well && find_near_well(site, &plot->at_m);
    case ON_THE_SQUARE:
        if (free_place(site, VILLAGE_SQUARE_M - 2.0f, &plot->at_m) <= 1.7f) {
            return false;
        }
        way_near(site, plot->at_m, &way_at, &along);
        plot->turn_rad += atan2f(along.y, along.x);
        return true;
    }
    return false;
}

static bool find_near_well(const Site *site, Vec2 *out_at) {
    /* on the screen, whose right is (0.87, -0.5): left and right of the well, then a little
     * farther back */
    static const Vec2 BESIDE_WELL_M[4] = {
        { -1.9f, 1.1f }, { 1.9f, -1.1f }, { 2.0f, 0.5f }, { -0.7f, 2.1f }
    };
    const float least_m = 1.4f; /* from its middle to that of a path */
    float free_m = least_m;
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 at = vec2_add(site->village->well.at_m, BESIDE_WELL_M[i]);
        Vec2 way_at, along;
        const float from_way_m = way_near(site, at, &way_at, &along);
        if (from_way_m > free_m) {
            free_m = from_way_m;
            *out_at = at;
        }
    }
    return free_m > least_m;
}

/* Of 32 places so far from the middle the one farthest from the paths and the well; returns how far
 * that is, 0 when there is none. */
static float free_place(const Site *site, float out_m, Vec2 *out_at) {
    const Village *village = site->village;
    float most_m = 0;
    for (int32_t i = 0; i < 32; i++) {
        const Vec2 at =
            vec2_add(village->middle_m, vec2_rot((Vec2){ out_m, 0 }, TAU_F * (float)i / 32));
        Vec2 way_at, along;
        float free_m = way_near(site, at, &way_at, &along);
        if (village->has_well) {
            free_m = fminf(free_m, vec2_len(vec2_sub(at, village->well.at_m)) - 1.4f);
        }
        if (free_m > most_m && can_be_built_on(biomes_at(site->land.biomes, at.x, at.y))) {
            most_m = free_m;
            *out_at = at;
        }
    }
    return most_m;
}

/* across the way to the hill of the shrine, where it leaves the village */
static void add_torii(Site *site) {
    const Biomes *map = site->land.biomes;
    const PathSpan span = map->paths[PLACE_SHRINE];
    for (int32_t i = span.first + span.count - 2; i > span.first; i--) {
        const Vec2 at = map->path_points[i];
        if (vec2_len(vec2_sub(at, site->village->middle_m)) < TORII_AT_M ||
            !can_be_built_on(biomes_at(map, at.x, at.y))) {
            continue;
        }
        const Vec2 along = vec2_sub(map->path_points[i - 1], map->path_points[i + 1]);
        const Plot torii = { at, { TORII_HALF_M, 0.3f }, atan2f(along.y, along.x) - 0.5f * PI_F };
        const Vec2 left = plot_to_world(&torii, (Vec2){ -TORII_HALF_M, 0 });
        const Vec2 right = plot_to_world(&torii, (Vec2){ TORII_HALF_M, 0 });
        Vec2 way_at, way_along; /* another path may run close by */
        if (fminf(way_near(site, left, &way_at, &way_along),
                  way_near(site, right, &way_at, &way_along)) > TORII_FREE_M) {
            site->village->torii = torii;
            site->village->has_torii = true;
            return;
        }
    }
}

/* beside the way to the beach, from the edge of the village inwards */
static void add_racks(Site *site, Keep keep) {
    const Biomes *map = site->land.biomes;
    const PathSpan span = map->paths[PLACE_BEACH];
    Village *village = site->village;
    for (int32_t i = span.first + 1; i + 1 < span.first + span.count; i++) {
        const Vec2 at = map->path_points[i];
        const Vec2 along = vec2_norm(vec2_sub(map->path_points[i + 1], map->path_points[i - 1]));
        for (int32_t side = -1; side <= 1; side += 2) {
            const float out = (float)side * rng_range(&site->rng, 2.3f, 3.4f);
            const Plot rack = { vec2_add(at, vec2_scale((Vec2){ -along.y, along.x }, out)),
                                { rng_range(&site->rng, 1.7f, 2.4f), 0.55f },
                                atan2f(along.y, along.x) + rng_range(&site->rng, -0.2f, 0.2f) };
            if (village->rack_count < VILLAGE_RACKS_MAX && is_free(site, &rack, keep)) {
                village->racks[village->rack_count++] = rack;
            }
        }
    }
}

/* one beside a house, square to it, wherever there is room */
static void add_plots(Site *site) {
    Village *village = site->village;
    const Keep keep = { 1.2f, 1.2f, PLOT_DROP_M };
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        for (int32_t try = 0; try < 24 && house->kind != HOUSE_STORE; try++) {
            Plot plot = { .turn_rad = house->walls.turn_rad };
            plot.half_m =
                (Vec2){ rng_range(&site->rng, 2.0f, 3.6f), rng_range(&site->rng, 1.6f, 2.8f) };
            const Vec2 room = { house->walls.half_m.x + plot.half_m.x + house->eave_out_m + 1.5f,
                                house->walls.half_m.y + plot.half_m.y + house->eave_out_m + 1.5f };
            const float slide = rng_range(&site->rng, -0.5f, 0.5f);
            const int32_t side = try % 3;
            const Vec2 off = side == 2 ? (Vec2){ slide * room.x, room.y }
                                       : (Vec2){ side ? room.x : -room.x, slide * room.y };
            plot.at_m = plot_to_world(&house->walls, off);
            if (village->plot_count < VILLAGE_PLOTS_MAX && is_free(site, &plot, keep)) {
                village->plots[village->plot_count++] = plot;
                village_fence_in(village, &plot, side == 2 ? 0 : side ? 3 : 1);
                break;
            }
        }
    }
}

/* A fence stands in pieces of about a metre, each with a post of its own: that is how much of it a
 * blow can take away. */
static void add_fence_panels(Village *village) {
    for (int32_t i = 0; i < village->fence_count; i++) {
        const Vec2 from = village->fences[i].from_m, to = village->fences[i].to_m;
        const Vec2 along = vec2_sub(to, from);
        const VillageProp *what = &VILLAGE_FENCE_PANEL;
        const int32_t count = (int32_t)ceilf(vec2_len(along) / (2 * what->half_m.x));
        for (int32_t k = 0; k < count; k++) {
            const Plot plot = { vec2_lerp(from, to, ((float)k + 0.5f) / (float)count),
                                { 0.5f * vec2_len(along) / (float)count, what->half_m.y },
                                atan2f(along.y, along.x) };
            village_add_prop(village, what, &plot);
        }
    }
}

/* what a house takes of the land: its eaves, and the yard before the front */
static Plot lot_of(const House *house) {
    const float eave_m = house->eave_out_m, yard_m = yard_deep(house);
    Plot lot = house->walls;
    lot.half_m = (Vec2){ lot.half_m.x + eave_m, lot.half_m.y + 0.5f * (eave_m + yard_m) };
    lot.at_m = plot_to_world(&house->walls, (Vec2){ 0, 0.5f * (eave_m - yard_m) });
    return lot;
}

static float yard_deep(const House *house) {
    return house->kind == HOUSE_STORE ? 1.6f : VILLAGE_YARD_M;
}

static bool is_free(const Site *site, const Plot *plot, Keep keep) {
    const Village *village = site->village;
    if (!is_dry_and_near(site, plot) ||
        plot_gap(plot, village->middle_m) < VILLAGE_SQUARE_M + 0.3f ||
        (village->has_torii && plots_meet(plot, &village->torii, 2.0f)) ||
        (keep.drop_m < NOWHERE && plot_drop(site->land.terrain, plot, NULL, NULL) > keep.drop_m)) {
        return false;
    }
    for (int32_t i = 0; i < village->prop_count; i++) {
        if (plots_meet(plot, &village->props[i].plot, village->props[i].what->free_m)) {
            return false;
        }
    }
    for (int32_t i = 0; i < village->house_count; i++) {
        const Plot lot = lot_of(&village->houses[i]);
        if (plots_meet(plot, &lot, keep.apart_m)) {
            return false;
        }
    }
    for (int32_t i = 0; i < village->plot_count; i++) {
        if (plots_meet(plot, &village->plots[i], keep.apart_m + 0.4f)) {
            return false;
        }
    }
    for (int32_t i = 0; i < village->rack_count; i++) {
        if (plots_meet(plot, &village->racks[i], keep.apart_m)) {
            return false;
        }
    }
    /* a yard may lie on a path: one walks over it; houses ask for their walls themselves */
    return keep.drop_m >= NOWHERE || !is_on_a_way(site, plot, keep.from_way_m);
}

/* no water, beach or rock under it or beside it, and no river between it and the middle */
static bool is_dry_and_near(const Site *site, const Plot *plot) {
    const Vec2 half = { plot->half_m.x + 1, plot->half_m.y + 1 };
    const int32_t cols = (int32_t)ceilf(2 * half.x / SAMPLE_M),
                  rows = (int32_t)ceilf(2 * half.y / SAMPLE_M);
    for (int32_t i = 0; i < (cols + 1) * (rows + 1); i++) {
        const Vec2 local = { lerpf(-half.x, half.x, (float)(i % (cols + 1)) / (float)cols),
                             lerpf(-half.y, half.y, (float)(i / (cols + 1)) / (float)rows) };
        const Vec2 at = plot_to_world(plot, local);
        if (!can_be_built_on(biomes_at(site->land.biomes, at.x, at.y)) ||
            vec2_len(vec2_sub(at, site->village->middle_m)) > VILLAGE_REACH_M - 1) {
            return false;
        }
    }
    return is_on_one_bank(site->land.biomes, site->village->middle_m, plot->at_m);
}

/* how far the nearest path is, its nearest point and which way it runs there */
static float way_near(const Site *site, Vec2 at, Vec2 *out_at, Vec2 *out_along) {
    float least_m = NOWHERE;
    for (int32_t i = 0; i < site->way_count; i++) {
        const Way *way = &site->ways[i];
        const Vec2 by = vec2_sub(way->to, way->from);
        const float len2 = fmaxf(vec2_dot(by, by), 1e-6f);
        const float share = clampf(vec2_dot(vec2_sub(at, way->from), by) / len2, 0, 1);
        const Vec2 nearest = vec2_lerp(way->from, way->to, share);
        const float far_m = vec2_len(vec2_sub(at, nearest));
        if (far_m < least_m) {
            least_m = far_m;
            *out_at = nearest;
            *out_along = vec2_norm(by);
        }
    }
    return least_m;
}

static bool is_on_a_way(const Site *site, const Plot *plot, float margin_m) {
    const float reach_m = vec2_len(plot->half_m) + margin_m + WAY_LONG_M;
    for (int32_t i = 0; i < site->way_count; i++) {
        const Way *way = &site->ways[i];
        if (vec2_len(vec2_sub(way->from, plot->at_m)) > reach_m) {
            continue;
        }
        for (int32_t part = 0; part < 6; part++) { /* 0.6 m apart at most */
            if (plot_gap(plot, vec2_lerp(way->from, way->to, (float)part / 5)) < margin_m) {
                return true;
            }
        }
    }
    return false;
}
