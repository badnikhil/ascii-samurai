#include "village_ways.h"

#include <math.h>
#include <string.h>

#include "bell_tower.h"

#define CELL_M 0.25f
#define REACH_M 50.0f
#define CELLS 400     /* of CELL_M: twice the reach */
#define CLEAR_M 0.32f /* from the middle of who walks there to anything solid */
#define LOW_M 0.12f   /* one steps over it */
#define HIGH_M 2.0f   /* one walks under it */
#define SEES_M 16.0f  /* the longest straight piece of a way */
#define OFF_PATH 1.6f /* a metre across the meadow counts as much as so many on a path */
#define NODES_APART_M 1.3f
#define PATH_NODES_M 3.0f
#define CORNER_M 0.80f /* round a house one goes so far off its walls and its veranda */
#define FENCE_OFF_M 0.75f
#define STAND_OFF_M 0.40f  /* before a seat, to sit down on it */
#define BEFORE_SEAT_M 0.95f
#define SEAT_LEAST_M 0.30f
#define SEAT_MOST_M 0.62f
#define BEFORE_LANTERN_M 1.30f /* from the foot of its post */
#define UNDER_EAVES_M 0.36f /* from the wall */
#define BEHIND_DOOR_M 0.85f
#define BEFORE_ROPE_M 0.7f
#define ROUND_TOWER_M 3.2f /* from the middle of its floor, along both sides */
#define ROUND_BUSY_M 5.0f /* one goes so far round rather than close by who works or sits */
#define WELL_PLACES 3
#define TALK_PAIRS 3
#define TALK_APART_M 1.05f
#define PAIRS_APART_M 3.2f
#define NO_WAY 1e9f
#define WATCH_FIRST_M 2.6f /* from the middle of the square; the next ones farther and farther */
#define WATCH_NEXT_M 0.42f
#define WATCH_TRIES 24
#define SHORE_APART_M 1.5f
#define SHORE_WAY_M 150.0f /* straight across the meadow from the village */
#define KNEE_M 0.5f

typedef struct {
    VillageWays *ways;
    const Village *village;
    MappedLand land;
    const Colliders *colliders;
    Vec2 low; /* the corner of the first cell */
} Survey;

static uint8_t is_shut[CELLS * CELLS]; /* scratch, used at the start only */
static float cost[WAYS_NODES_MAX][WAYS_NODES_MAX];
static bool is_busy[WAYS_NODES_MAX]; /* somebody may be at work there */
static bool is_on_shore[WAYS_NODES_MAX]; /* beyond the cells */

static void shut_cells(const Survey *s, const Colliders *colliders);
static void shut_round(const Survey *s, const Shape *shape);
static bool is_open(const Survey *s, Vec2 at);
static bool sees(const Survey *s, Vec2 a, Vec2 b);
static int32_t add_node(const Survey *s, Vec2 at, float apart_m);
static void add_path_nodes(const Survey *s);
static void add_house(const Survey *s, int32_t i);
static void add_home(const Survey *s, int32_t i);
static void add_side_eaves(const Survey *s, int32_t i, const HouseParts *parts);
static void add_plot(const Survey *s, int32_t i);
static void add_seats_and_well(const Survey *s);
static void add_talk(const Survey *s);
static bool is_clear_of_spots(const Survey *s, Vec2 at);
static void add_posts(const Survey *s);
static void add_bell(const Survey *s, const TempleBell *bell);
static void add_watch(const Survey *s, const ShowPlace *show);
static bool is_free_meadow(const Survey *s, Vec2 from, Vec2 to);
static void add_spot(const Survey *s, VillageSpot spot, Vec2 before);
static void join(const Survey *s);
static void shorten(VillageWays *ways);

void village_ways_make(VillageWays *ways, const Village *village, MappedLand land,
                       const Colliders *colliders, const TempleBell *bell,
                       const ShowPlace *show) {
    memset(ways, 0, sizeof *ways);
    if (!village->is_there) {
        return;
    }
    const Survey s = {
        ways, village, land, colliders,
        { village->middle_m.x - REACH_M, village->middle_m.y - REACH_M }
    };
    memset(is_busy, 0, sizeof is_busy);
    memset(is_on_shore, 0, sizeof is_on_shore);
    shut_cells(&s, colliders);
    for (int32_t i = 0; i < village->house_count; i++) {
        add_house(&s, i);
    }
    for (int32_t i = 0; i < village->plot_count; i++) {
        add_plot(&s, i);
    }
    add_seats_and_well(&s);
    add_posts(&s);
    add_talk(&s);
    add_bell(&s, bell);
    if (show->is_there) {
        add_watch(&s, show);
    }
    add_path_nodes(&s);
    join(&s);
    shorten(ways);
}

static void shut_cells(const Survey *s, const Colliders *colliders) {
    for (int32_t i = 0; i < CELLS * CELLS; i++) {
        const Vec2 at = { s->low.x + CELL_M * ((float)(i % CELLS) + 0.5f),
                          s->low.y + CELL_M * ((float)(i / CELLS) + 0.5f) };
        const Biome here = biomes_at(s->land.biomes, at.x, at.y);
        is_shut[i] = here == BIOME_RIVER || here == BIOME_BROOK || here == BIOME_POND ||
                     here == BIOME_SEA;
    }
    for (int32_t id = 0; id < colliders->id_end; id++) {
        if (colliders->items[id].alive) {
            shut_round(s, &colliders->items[id].shape);
        }
    }
}

static void shut_round(const Survey *s, const Shape *shape) {
    const Vec2 off = vec2_sub(shape->at, s->low);
    const float reach_m = shape->radius_m + CLEAR_M;
    const Vec2 half = { shape->half_m.x + reach_m, shape->half_m.y + reach_m };
    if (off.x + half.x < 0 || off.y + half.y < 0 || off.x - half.x > 2 * REACH_M ||
        off.y - half.y > 2 * REACH_M) {
        return;
    }
    const float ground_m = terrain_height(s->land.terrain, shape->at.x, shape->at.y);
    if (shape->z1 < ground_m + LOW_M || shape->z0 > ground_m + HIGH_M) {
        return;
    }
    const int32_t x0 = (int32_t)fmaxf(floorf((off.x - half.x) / CELL_M), 0),
                  x1 = (int32_t)fminf(ceilf((off.x + half.x) / CELL_M), CELLS),
                  y0 = (int32_t)fmaxf(floorf((off.y - half.y) / CELL_M), 0),
                  y1 = (int32_t)fminf(ceilf((off.y + half.y) / CELL_M), CELLS);
    for (int32_t y = y0; y < y1; y++) {
        for (int32_t x = x0; x < x1; x++) {
            const Vec2 at = { s->low.x + CELL_M * ((float)x + 0.5f),
                              s->low.y + CELL_M * ((float)y + 0.5f) };
            is_shut[y * CELLS + x] |= shape_footprint_gap(shape, at).gap_m < CLEAR_M;
        }
    }
}

static bool is_open(const Survey *s, Vec2 at) {
    const float x = (at.x - s->low.x) / CELL_M, y = (at.y - s->low.y) / CELL_M;
    return x >= 0 && y >= 0 && x < CELLS && y < CELLS &&
           !is_shut[(int32_t)y * CELLS + (int32_t)x];
}

static bool sees(const Survey *s, Vec2 a, Vec2 b) {
    const int32_t steps = (int32_t)ceilf(vec2_len(vec2_sub(b, a)) / (0.6f * CELL_M));
    for (int32_t i = 0; i <= steps; i++) {
        if (!is_open(s, vec2_lerp(a, b, (float)i / (float)(steps > 0 ? steps : 1)))) {
            return false;
        }
    }
    return true;
}

/* -1 where nobody can stand, or when there are enough; one that is near enough serves for both */
static int32_t add_node(const Survey *s, Vec2 at, float apart_m) {
    VillageWays *ways = s->ways;
    if (!is_open(s, at)) {
        return -1;
    }
    for (int32_t i = 0; i < ways->node_count; i++) {
        if (vec2_len(vec2_sub(ways->node[i], at)) < apart_m) {
            return i;
        }
    }
    if (ways->node_count == WAYS_NODES_MAX) {
        return -1;
    }
    ways->node[ways->node_count] = at;
    return ways->node_count++;
}

static void add_path_nodes(const Survey *s) {
    const Biomes *map = s->land.biomes;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        const PathSpan span = map->paths[p];
        for (int32_t i = span.first; i < span.first + span.count; i++) {
            add_node(s, map->path_points[i], PATH_NODES_M);
        }
    }
}

/* the corners that one goes round, and what there is to do at it */
static void add_house(const Survey *s, int32_t i) {
    const House *house = &s->village->houses[i];
    const Vec2 half = { house->walls.half_m.x + CORNER_M, house->walls.half_m.y + CORNER_M };
    const float front = -half.y - house->veranda_m;
    const Vec2 corners[4] = {
        { -half.x, front }, { half.x, front }, { half.x, half.y }, { -half.x, half.y }
    };
    for (int32_t k = 0; k < 4; k++) {
        add_node(s, plot_to_world(&house->walls, corners[k]), NODES_APART_M);
    }
    if (house->kind != HOUSE_STORE) {
        add_home(s, i);
    }
}

static void add_home(const Survey *s, int32_t i) {
    const House *house = &s->village->houses[i];
    const Plot *walls = &house->walls;
    const HouseParts parts = house_parts(house, s->land.terrain);
    const float out_rad = walls->turn_rad - 0.5f * PI_F, wall = -walls->half_m.y;
    const float edge = parts.steps_from_m.y, x = house_doorway(house).x;
    const float foot = edge - HOUSE_STEP_DEEP_M * (float)parts.step_count - 0.55f;
    const float inward = house->door ? -1 : 1; /* from the door along the front */
    VillageSpot spot = { .kind = SPOT_HOME,
                         .at_m = plot_to_world(walls, (Vec2){ x, foot }),
                         .heading_rad = out_rad,
                         .of = i,
                         .in_m = plot_to_world(walls, (Vec2){ x, wall + BEHIND_DOOR_M }) };
    add_spot(s, spot, spot.at_m);
    spot.kind = SPOT_YARD;
    for (int32_t k = 0; k < 3; k++) {
        const float aside = inward * (0.9f + 1.5f * (float)k);
        spot.at_m = plot_to_world(walls, (Vec2){ x + aside, foot - 0.3f - 0.5f * (float)(k & 1) });
        spot.heading_rad = out_rad + (k & 1 ? 0.7f : -0.5f);
        add_spot(s, spot, spot.at_m);
    }
    add_side_eaves(s, i, &parts);
    const float seat_x = parts.steps_from_m.x + inward * 1.75f;
    spot.is_dry = true;
    spot.heading_rad = out_rad;
    spot.seat_m = house->floor_m;
    if (house->veranda_m <= 0) {
        spot.kind = SPOT_EAVES;
        spot.at_m = plot_to_world(walls, (Vec2){ seat_x, wall - UNDER_EAVES_M });
        add_spot(s, spot, plot_to_world(walls, (Vec2){ seat_x, wall - 1.0f }));
        return;
    }
    spot.kind = SPOT_SEAT;
    spot.at_m = plot_to_world(walls, (Vec2){ seat_x, edge - STAND_OFF_M });
    const float up_m =
        spot.seat_m - terrain_height(s->land.terrain, spot.at_m.x, spot.at_m.y);
    if (up_m > SEAT_LEAST_M && up_m < SEAT_MOST_M) {
        add_spot(s, spot, plot_to_world(walls, (Vec2){ seat_x, edge - BEFORE_SEAT_M }));
    }
}

/* at the ends of the house, but not where the firewood is */
static void add_side_eaves(const Survey *s, int32_t i, const HouseParts *parts) {
    const Plot *walls = &s->village->houses[i].walls;
    for (int32_t k = 0; k < 4; k++) {
        const float side = k & 1 ? 1 : -1, y = (k & 2 ? 0.45f : -0.45f) * walls->half_m.y;
        if (parts->has_wood && side * parts->wood_low.x > 0) {
            continue;
        }
        const float x = side * (walls->half_m.x + UNDER_EAVES_M);
        const float out_rad = walls->turn_rad + (side > 0 ? 0 : PI_F);
        const VillageSpot spot = { .kind = SPOT_EAVES,
                                   .at_m = plot_to_world(walls, (Vec2){ x, y }),
                                   .heading_rad = remainderf(out_rad, TAU_F),
                                   .of = i,
                                   .is_dry = true,
                                   .in_m = walls->at_m };
        add_spot(s, spot, plot_to_world(walls, (Vec2){ side * (walls->half_m.x + 1.1f), y }));
    }
}

/* round its fence and in by the gate, wherever that is */
static void add_plot(const Survey *s, int32_t i) {
    const Plot *plot = &s->village->plots[i];
    const Vec2 out = { plot->half_m.x + FENCE_OFF_M + 0.35f, plot->half_m.y + FENCE_OFF_M + 0.35f };
    const Vec2 in = { plot->half_m.x - 0.45f, plot->half_m.y - 0.45f };
    for (int32_t k = 0; k < 4; k++) {
        const float x = k & 1 ? 1 : -1, y = k & 2 ? 1 : -1;
        const Vec2 side = k & 1 ? (Vec2){ 0, y } : (Vec2){ y, 0 };
        add_node(s, plot_to_world(plot, (Vec2){ x * out.x, y * out.y }), NODES_APART_M);
        add_node(s, plot_to_world(plot, (Vec2){ side.x * out.x, side.y * out.y }), 0.5f);
        add_node(s, plot_to_world(plot, (Vec2){ side.x * in.x, side.y * in.y }), 0.5f);
    }
    for (int32_t k = 0; k < 3; k++) {
        const Vec2 at =
            plot_to_world(plot, (Vec2){ 0.55f * (float)(k - 1) * plot->half_m.x, 0 });
        const VillageSpot spot = {
            .kind = SPOT_PLOT, .at_m = at, .heading_rad = plot->turn_rad, .of = i, .in_m = at
        };
        add_spot(s, spot, at);
    }
}

static void add_seats_and_well(const Survey *s) {
    const Village *village = s->village;
    for (int32_t i = 0; i < 2 * village->prop_count; i++) {
        const PlacedProp *prop = &village->props[i / 2];
        if (!prop->what->is_seat) {
            continue;
        }
        const Plot *seat = &prop->plot;
        const float x = i & 1 ? 0.42f : -0.42f, edge = -seat->half_m.y;
        const float ground_m = terrain_height(s->land.terrain, seat->at_m.x, seat->at_m.y);
        const VillageSpot spot = { .kind = SPOT_SEAT,
                                   .at_m = plot_to_world(seat, (Vec2){ x, edge - 0.26f }),
                                   .heading_rad = seat->turn_rad - 0.5f * PI_F,
                                   .of = -1,
                                   .seat_m = ground_m + prop->what->tall_m,
                                   .in_m = seat->at_m,
                                   .needs_prop = i / 2 + 1 };
        add_spot(s, spot, plot_to_world(seat, (Vec2){ x, edge - 0.75f }));
    }
    for (int32_t k = 0, found = 0; village->has_well && k < 12 && found < WELL_PLACES; k++) {
        const float turn = TAU_F * (float)((k * 5) % 12) / 12;
        const Vec2 way = { cosf(turn), sinf(turn) };
        const Vec2 before = vec2_add(village->well.at_m, vec2_scale(way, 1.85f));
        const int32_t had = s->ways->spot_count;
        const VillageSpot spot = {
            .kind = SPOT_WELL,
            .at_m = vec2_add(village->well.at_m, vec2_scale(way, 1.42f)),
            /* sideways: one pail of his pole before him and one behind */
            .heading_rad = remainderf(turn + 0.5f * PI_F, TAU_F),
            .of = -1,
            .in_m = before
        };
        add_spot(s, spot, before);
        found += s->ways->spot_count > had;
    }
}

/* on the side of the path, with the lantern before the face */
static void add_posts(const Survey *s) {
    for (int32_t i = 0; i < s->village->post_count; i++) {
        const LanternPost *post = &s->village->posts[i];
        const Plot arm = { post->foot_m, { 0, 0 }, post->arm_rad };
        const Vec2 at = plot_to_world(&arm, (Vec2){ BEFORE_LANTERN_M, 0 });
        const VillageSpot spot = { .kind = SPOT_LANTERN,
                                   .at_m = at,
                                   .heading_rad = remainderf(post->arm_rad + PI_F, TAU_F),
                                   .of = i,
                                   .in_m = at,
                                   .needs_prop = post->prop + 1 };
        add_spot(s, spot, at);
    }
}

/* at the rope, turned to the bell; and the corners of its tower, to get there round it */
static void add_bell(const Survey *s, const TempleBell *bell) {
    if (!bell->is_there) {
        return;
    }
    const Vec2 at = bell_stand_m(bell, 0);
    const VillageSpot spot = { .kind = SPOT_BELL,
                               .at_m = at,
                               .heading_rad = atan2f(-bell->out.y, -bell->out.x),
                               .of = -1,
                               .in_m = at };
    add_spot(s, spot, vec2_add(at, vec2_scale(bell->out, BEFORE_ROPE_M)));
    for (int32_t i = 0; i < 4; i++) {
        const Vec3 corner = bell_to_world(
            bell, (Vec3){ i & 1 ? ROUND_TOWER_M : -ROUND_TOWER_M,
                          i & 2 ? ROUND_TOWER_M : -ROUND_TOWER_M, 0 });
        add_node(s, (Vec2){ corner.x, corner.y }, NODES_APART_M);
    }
}

/* two and two, round the well or the middle of the square */
static void add_talk(const Survey *s) {
    const Village *village = s->village;
    const Vec2 middle = village->has_well ? village->well.at_m : village->middle_m;
    static const float RING_M[] = { 4.4f, 6.4f };
    for (int32_t i = 0, pairs = 0; i < 24 && pairs < TALK_PAIRS; i++) {
        const float turn = TAU_F * (float)((i * 5) % 12) / 12;
        const Vec2 out = { cosf(turn), sinf(turn) };
        const Vec2 at = vec2_add(middle, vec2_scale(out, RING_M[i / 12]));
        const Vec2 half = vec2_scale((Vec2){ -out.y, out.x }, 0.5f * TALK_APART_M);
        const Vec2 one = vec2_add(at, half), two = vec2_sub(at, half);
        if (!sees(s, one, two) || !is_clear_of_spots(s, at)) {
            continue;
        }
        const VillageSpot spot = { .kind = SPOT_TALK, .of = pairs++ };
        for (int32_t k = 0; k < 2; k++) {
            VillageSpot his = spot;
            his.at_m = k ? two : one;
            his.in_m = k ? one : two;
            his.heading_rad = atan2f(his.in_m.y - his.at_m.y, his.in_m.x - his.at_m.x);
            add_spot(s, his, his.at_m);
        }
    }
}

static bool is_clear_of_spots(const Survey *s, Vec2 at) {
    for (int32_t i = 0; i < s->ways->spot_count; i++) {
        if (vec2_len(vec2_sub(s->ways->spot[i].at_m, at)) < PAIRS_APART_M - TALK_APART_M) {
            return false;
        }
    }
    return true;
}

/* In the street round the square, each a step farther out than the last; and in a loose row along
 * the shore. All of them look to the battery. */
static void add_watch(const Survey *s, const ShowPlace *show) {
    VillageWays *ways = s->ways;
    const Vec2 middle = s->village->middle_m;
    for (int32_t i = 0, found = 0; i < WATCH_TRIES && found < WATCH_PLACES; i++) {
        const float turn = 2.4f * (float)i, out_m = WATCH_FIRST_M + WATCH_NEXT_M * (float)i;
        const Vec2 at = vec2_add(middle, vec2_scale((Vec2){ cosf(turn), sinf(turn) }, out_m));
        const Vec2 to = vec2_sub(show->battery_m, at);
        const int32_t had = ways->spot_count;
        if (is_clear_of_spots(s, at)) {
            add_spot(s, (VillageSpot){ .kind = SPOT_WATCH, .at_m = at, .in_m = at,
                                       .heading_rad = atan2f(to.y, to.x), .of = WATCH_STREET }, at);
        }
        found += ways->spot_count > had;
    }
    const Vec2 over = vec2_norm(vec2_sub(show->battery_m, show->shore_m));
    for (int32_t i = 0; i < WATCH_PLACES; i++) {
        const float along_m = SHORE_APART_M * ((float)i - 0.5f * (WATCH_PLACES - 1));
        const float back_m = i & 1 ? 0.8f : 0;
        const Vec2 at = { show->shore_m.x - along_m * over.y - back_m * over.x,
                          show->shore_m.y + along_m * over.x - back_m * over.y };
        if (ways->node_count == WAYS_NODES_MAX || ways->spot_count == WAYS_SPOTS_MAX) {
            return;
        }
        is_on_shore[ways->node_count] = true;
        ways->node[ways->node_count] = at;
        ways->spot[ways->spot_count++] =
            (VillageSpot){ .kind = SPOT_WATCH, .at_m = at, .in_m = at, .node = ways->node_count++,
                           .heading_rad = atan2f(over.y, over.x), .of = WATCH_SHORE };
    }
}

/* nothing solid stands in the way; brooks are waded */
static bool is_free_meadow(const Survey *s, Vec2 from, Vec2 to) {
    const Terrain *t = s->land.terrain;
    const Vec3 a = { from.x, from.y, terrain_height(t, from.x, from.y) + KNEE_M };
    const Vec3 b = { to.x, to.y, terrain_height(t, to.x, to.y) + KNEE_M };
    ColliderHit hit;
    return !colliders_sweep(s->colliders, &(ShapePath){ a, vec3_sub(b, a), CLEAR_M }, 0, &hit);
}

/* only where one can stand before it */
static void add_spot(const Survey *s, VillageSpot spot, Vec2 before) {
    VillageWays *ways = s->ways;
    spot.node = add_node(s, before, 0.05f);
    if (spot.node >= 0 && ways->spot_count < WAYS_SPOTS_MAX) {
        ways->spot[ways->spot_count++] = spot;
        is_busy[spot.node] = spot.kind != SPOT_HOME;
    }
}

static void join(const Survey *s) {
    VillageWays *ways = s->ways;
    for (int32_t a = 0; a < ways->node_count; a++) {
        cost[a][a] = 0;
        ways->next[a][a] = (uint8_t)a;
        for (int32_t b = a + 1; b < ways->node_count; b++) {
            const Vec2 from = ways->node[a], to = ways->node[b];
            const float long_m = vec2_len(vec2_sub(to, from));
            const bool is_way = is_on_shore[a] || is_on_shore[b]
                                    ? long_m < SHORE_WAY_M && is_free_meadow(s, from, to)
                                    : long_m < SEES_M && sees(s, from, to);
            float off = 0;
            for (int32_t i = 0; is_way && i < 8; i++) {
                const Vec2 at = vec2_lerp(from, to, ((float)i + 0.5f) / 8);
                off += biomes_at(s->land.biomes, at.x, at.y) != BIOME_PATH ? 0.125f : 0;
            }
            const float way_m = long_m * lerpf(1, OFF_PATH, off) +
                                ROUND_BUSY_M * (float)(is_busy[a] + is_busy[b]);
            cost[a][b] = cost[b][a] = is_way ? way_m : NO_WAY;
            ways->next[a][b] = (uint8_t)(is_way ? b : WAYS_NOWHERE);
            ways->next[b][a] = (uint8_t)(is_way ? a : WAYS_NOWHERE);
        }
    }
}

/* Floyd and Warshall: 14 million steps at the most, once */
static void shorten(VillageWays *ways) {
    const int32_t n = ways->node_count;
    for (int32_t over = 0; over < n; over++) {
        for (int32_t a = 0; a < n; a++) {
            const float first = cost[a][over];
            if (first >= NO_WAY) {
                continue;
            }
            for (int32_t b = 0; b < n; b++) {
                if (first + cost[over][b] < cost[a][b]) {
                    cost[a][b] = first + cost[over][b];
                    ways->next[a][b] = ways->next[a][over];
                }
            }
        }
    }
}

int32_t village_ways_nearest(const VillageWays *ways, Vec2 at, int32_t to, int32_t but) {
    int32_t best = WAYS_NOWHERE;
    float best_m = INFINITY;
    for (int32_t i = 0; i < ways->node_count; i++) {
        const float far_m = vec2_len(vec2_sub(ways->node[i], at));
        if (i != but && far_m < best_m && ways->next[i][to] != WAYS_NOWHERE) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

int32_t village_spot_of(const VillageWays *ways, SpotKind kind, int32_t of, int32_t n) {
    for (int32_t i = 0; i < ways->spot_count; i++) {
        const VillageSpot *spot = &ways->spot[i];
        if (spot->kind == kind && (of < 0 || spot->of == of) && n-- == 0) {
            return i;
        }
    }
    return -1;
}

/* the leaf that is nearer to the middle of the house: barrels stand at the other */
Vec2 house_doorway(const House *house) {
    const float bay_m = 2 * house->walls.half_m.x / (float)house->bays_x;
    const float middle = -house->walls.half_m.x + bay_m * ((float)house->door + 0.5f);
    return (Vec2){ middle + (house->door ? -0.25f : 0.25f) * bay_m, 0.25f * bay_m };
}

float house_door_slid_m(const House *house, float open) {
    return (house->door ? 1 : -1) * 1.88f * house_doorway(house).y * open * open * (3 - 2 * open);
}
