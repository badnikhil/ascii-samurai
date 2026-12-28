#include "villager_pails.h"

#include <math.h>

#include "physics_constants.h"
#include "roof_fire.h"
#include "thrown_water.h"
#include "villager_load.h"

/* who goes, and where to */
#define HEARS_M 45.0f
#define PAST_SAVING 0.7f /* so much of a roof is alight or gone */
#define DOWNWIND_M 13.0f /* a roof is in danger so near a fire, */
#define UPWIND_M 5.0f    /* and with the wind the other way */
#define WET_ENOUGH 0.5f
#define CLOSE_BEFORE_M 2.5f /* he wets dry straw so close before the fire, too: */
#define DRY_COUNTS 4.0f     /* a metre before it, as WALK_COUNTS */
#define FROM_FLAMES_M 2.6f /* he stands so far from a burning wall */
#define FROM_GRASS_M 1.8f /* from anything else that burns, */
#define FROM_WALL_M 1.0f   /* and from any other */
#define APART_M 1.7f       /* from who throws beside him */
#define RAIN_DOES_IT_MM_H 2.0f
#define ASKS_AGAIN_S 1.5f /* whether there is something to do, or still the same */
#define WALK_COUNTS 0.30f /* a metre to walk, against 1 m/s that he has to throw faster */
#define NOT_YET_ALIGHT 7.0f /* the same, for a roof that only may catch */
#define CELLS_ASIDE 2       /* PERF: every other cell is looked at, either way */

/* on his way */
#define AT_NODE_M 0.55f
#define AT_PLACE_M 0.25f
#define AT_WELL_M 1.3f
#define STRAYED_M 1.0f
#define STUCK_S 3.0f
#define LOOKS_AHEAD_S 0.4f
#define KNEE_M 0.5f
#define SHOULDERS_M 0.3f
#define GETS_ON_M 0.10f

/* the pail. A man throws a pail of ten litres some 5 m far and 3 m up: from memory */
#define PAIL_KG 10.0f
#define THROWS_MOST_MPS 9.4f
#define HAND_UP_M 1.35f
#define FILLS_S 2.4f
#define TURNED_RAD 0.25f
#define SWING_BACK_S 0.45f
#define LEAVES_FROM_S 0.60f
#define LEAVES_FOR_S 0.13f
#define SWING_S 1.15f
#define ARM_M 0.50f /* of one who is as tall as she */
#define HANDLE_M 0.20f
#define PULL_S 0.8f /* hand over hand at the rope */

typedef struct {
    int32_t stand; /* of VillageWays.node; -1: none */
    Vec3 aim;
    float score; /* the least is best */
} Work;

typedef struct { /* a place on a roof that is worth water */
    Vec2 local; /* on the axes of the house */
    Vec3 at;
    float costs; /* as Work.score */
} Aim;
#define AIMS_MAX 256

static bool finds_work(const Villagers *all, const Villager *v, const VillagersAround *around,
                       int32_t only_from, Work *out);
static void go_for_water(const Villagers *all, Villager *v, const VillagersAround *around);
static void walk(Villager *v, const VillagersAround *around);
static void fill_up(Villager *v, const VillagersAround *around);
static void throw_it(Villager *v, const VillagersAround *around);

static Vec2 place_of(const Villager *v) {
    return (Vec2){ v->body.pos.x, v->body.pos.y };
}

bool villager_can_help(const Villager *v) {
    return v->kind == VILLAGER_WOMAN || v->kind == VILLAGER_FARMER || v->kind == VILLAGER_BROAD;
}

static void stop_helping(Villager *v, const VillagersAround *around) {
    VillagerPail *pail = &v->pail;
    const int32_t home = around->ways->spot[v->day.home].node;
    if (pail->helps) {
        pail->helps = false;
        pail->swings_s = 0;
        v->day.spot = v->day.home;
        v->day.stage = DAY_WAY;
        v->day.runs = false;
        v->day.node = village_ways_nearest(around->ways, place_of(v), home, WAYS_NOWHERE);
        v->day.node = v->day.node == WAYS_NOWHERE ? home : v->day.node;
        v->day.left_s = v->day.stuck_s = 0;
        v->day.gap_m = INFINITY;
    }
}

bool villager_pails_decide(const Villagers *all, Villager *v, const VillagersAround *around) {
    VillagerPail *pail = &v->pail;
    const VillagerDay *day = &v->day;
    const bool is_out = day->stage == DAY_WAY || day->stage == DAY_THERE;
    const RoofFires *roofs = around->flames.roofs;
    if (!villager_can_help(v) || !is_out || !roofs || !around->village->has_well ||
        roofs->burning == 0 || around->rain_mm_h > RAIN_DOES_IT_MM_H || !around->water ||
        vec2_len(roof_fires_way_off(roofs, place_of(v), HEARS_M)) == 0) {
        stop_helping(v, around);
        return false;
    }
    pail->rests_s = fmaxf(pail->rests_s - around->dt_s, 0);
    if (!pail->helps) {
        Work work;
        if (pail->rests_s > 0 || !finds_work(all, v, around, -1, &work)) {
            pail->rests_s = pail->rests_s > 0 ? pail->rests_s : ASKS_AGAIN_S;
            return false;
        }
        pail->helps = true;
        pail->stand = -1;
        pail->swings_s = 0;
        v->day.sit = 0;
        v->day.node = village_ways_nearest(around->ways, place_of(v),
                                           around->ways->spot[v->day.home].node, WAYS_NOWHERE);
        if (v->tool != TOOL_PAIL || pail->fill < 1) {
            go_for_water(all, v, around);
        }
    }
    if (pail->fill >= 1 && pail->stand < 0) {
        Work work;
        if (!finds_work(all, v, around, -1, &work)) {
            pail->rests_s = ASKS_AGAIN_S;
            stop_helping(v, around);
            return false;
        }
        pail->stand = work.stand;
        pail->aim = work.aim;
        v->day.stage = DAY_WAY;
        v->day.gap_m = INFINITY;
    } else if (pail->fill <= 0 && pail->stand >= 0 && pail->swings_s <= 0) {
        go_for_water(all, v, around);
    }
    if (v->day.stage == DAY_WAY && pail->stand >= 0 && pail->rests_s <= 0) {
        pail->rests_s = ASKS_AGAIN_S; /* the fire has gone on meanwhile */
        Work work;
        if (!finds_work(all, v, around, pail->stand, &work)) {
            pail->stand = -1;
            v->does = VILLAGER_STANDS;
            return true;
        }
        pail->aim = work.aim;
    }
    if (pail->stand >= 0 && pail->swings_s <= 0 && /* flames drove him off his place */
        vec2_len(vec2_sub(around->ways->node[pail->stand], place_of(v))) > STRAYED_M) {
        v->day.stage = DAY_WAY;
    }
    if (v->day.stage == DAY_WAY) {
        walk(v, around);
    } else if (pail->stand < 0) {
        fill_up(v, around);
    } else {
        Work work;
        if (pail->swings_s <= 0 && !finds_work(all, v, around, pail->stand, &work)) {
            pail->stand = -1; /* nothing left to do from here */
            v->does = VILLAGER_STANDS;
            return true;
        }
        pail->aim = pail->swings_s <= 0 ? work.aim : pail->aim;
        throw_it(v, around);
    }
    return true;
}

/* the well place that fewest are at or on the way to */
static void go_for_water(const Villagers *all, Villager *v, const VillagersAround *around) {
    int32_t best = -1;
    float best_m = INFINITY;
    for (int32_t i = 0; i < around->ways->spot_count; i++) {
        const VillageSpot *spot = &around->ways->spot[i];
        if (spot->kind != SPOT_WELL) {
            continue;
        }
        float far_m = vec2_len(vec2_sub(spot->at_m, place_of(v)));
        for (int32_t k = 0; k < all->count; k++) {
            const Villager *other = &all->all[k];
            const bool is_there = other != v && other->day.spot == i &&
                                  other->day.stage != DAY_INSIDE && other->pail.stand < 0;
            far_m += is_there ? HEARS_M : 0;
        }
        if (far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    v->day.spot = best >= 0 ? best : v->day.home;
    v->day.stage = DAY_WAY;
    v->day.gap_m = INFINITY;
    v->pail.stand = -1;
}

/* does the water get there over the eaves? */
static bool gets_over(const House *house, Vec3 from, Vec3 aim, float mps, Vec3 way) {
    enum { LOOKS = 10 };
    const float level_mps = mps * hypotf(way.x, way.y);
    const float whole_s = hypotf(aim.x - from.x, aim.y - from.y) / fmaxf(level_mps, 0.1f);
    for (int32_t i = 1; i < LOOKS; i++) {
        const float t = whole_s * (float)i / LOOKS;
        const Vec2 at = { from.x + mps * way.x * t, from.y + mps * way.y * t };
        const float up_m = from.z + mps * way.z * t - 0.5f * GRAVITY_MPS2 * t * t;
        if (up_m < house_roof_m(house, at)) {
            return false;
        }
    }
    return true;
}

/* Where water does good on that roof: on what burns, or on dry straw close before it; of a roof
 * that may catch, on the side to the fire. */
static int32_t find_aims(const RoofFire *roof, const House *house, const VillagersAround *around,
                         Aim out[AIMS_MAX]) {
    const Vec2 half = { house->walls.half_m.x + house->eave_out_m,
                        house->walls.half_m.y + house->eave_out_m };
    const float step_m = CELLS_ASIDE * ROOF_CELL_M;
    Vec2 burning[AIMS_MAX];
    int32_t count = 0, burning_count = 0;
    for (float y = 0.5f * step_m - half.y; y < half.y; y += step_m) {
        for (float x = 0.5f * step_m - half.x; x < half.x && count < AIMS_MAX; x += step_m) {
            const Vec2 local = { x, y };
            const RoofCell *cell = roof->is_known ? &roof->cells[roof_cell_at(roof, local)] : NULL;
            if (cell && cell->burns) {
                burning[burning_count++] = local;
            }
            if (!cell || (cell->burnt < 0.7f && cell->wet < WET_ENOUGH)) {
                out[count++] = (Aim){ local, roof_place(house, local), 0 };
            }
        }
    }
    for (int32_t i = 0; i < count; i++) {
        const Vec2 at = { out[i].at.x, out[i].at.y };
        float off_m = roof->burning > 0 ? CLOSE_BEFORE_M + 1 : 0;
        for (int32_t k = 0; k < burning_count; k++) {
            off_m = fminf(off_m, vec2_len(vec2_sub(burning[k], out[i].local)));
        }
        out[i].costs = roof->burning > 0 ? DRY_COUNTS * off_m
                                         : NOT_YET_ALIGHT + 0.5f * vec2_len(roof_fires_way_off(
                                                                around->flames.roofs, at, HEARS_M));
        if (off_m > CLOSE_BEFORE_M) {
            out[i] = out[--count];
            i--;
        }
    }
    return count;
}

/* the best of them for one who throws from there */
static void look_at_roof(const House *house, const Aim *aims, int32_t count,
                         const VillagersAround *around, int32_t stand, float walk_m, Work *best) {
    const Vec2 node = around->ways->node[stand];
    const Vec3 hand = { node.x, node.y,
                        terrain_height(around->ground.terrain, node.x, node.y) + HAND_UP_M };
    for (int32_t i = 0; i < count; i++) {
        Vec3 way;
        const float mps = throw_least_mps(hand, aims[i].at, &way);
        const float score = mps + WALK_COUNTS * walk_m + aims[i].costs;
        if (mps < THROWS_MOST_MPS && score < best->score &&
            gets_over(house, hand, aims[i].at, mps, way)) {
            *best = (Work){ stand, aims[i].at, score };
        }
    }
}

static bool is_free(const Villagers *all, const Villager *v, const VillagersAround *around,
                    int32_t node) {
    const Vec2 at = around->ways->node[node];
    bool is = true;
    for (int32_t i = 0; i < all->count && is; i++) {
        const Villager *other = &all->all[i];
        is = other == v || !other->pail.helps || other->pail.stand < 0 ||
             vec2_len(vec2_sub(around->ways->node[other->pail.stand], at)) > APART_M;
    }
    return is;
}

static bool is_in_danger(const House *house, const VillagersAround *around) {
    const Vec2 off = roof_fires_way_off(around->flames.roofs, house->walls.at_m,
                                        DOWNWIND_M + house->walls.half_m.x);
    const float gap_m = vec2_len(off) - house->walls.half_m.x;
    return vec2_len(off) > 0 &&
           (gap_m < UPWIND_M || vec2_dot(off, around->flames.wind_mps) > 0);
}

/* only_from: this node alone; -1: any that he gets to */
static bool finds_work(const Villagers *all, const Villager *v, const VillagersAround *around,
                       int32_t only_from, Work *out) {
    const RoofFires *roofs = around->flames.roofs;
    const VillageWays *ways = around->ways;
    const int32_t home = ways->spot[v->day.home].node;
    const Vec2 mine = place_of(v);
    *out = (Work){ -1, { 0, 0, 0 }, INFINITY };
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        const RoofFire *roof = &roofs->all[i];
        const bool burns = roof->burning > 0;
        if (house->kind == HOUSE_STORE || !(burns || is_in_danger(house, around)) ||
            roof_fire_lost(roof) > PAST_SAVING) {
            continue;
        }
        Aim aims[AIMS_MAX];
        const int32_t count = find_aims(roof, house, around, aims);
        const int32_t first = only_from < 0 ? 0 : only_from;
        const int32_t end = only_from < 0 ? ways->node_count : only_from + 1;
        for (int32_t n = first; n < end; n++) {
            const Vec2 at = ways->node[n];
            const float gap_m = plot_gap(&house->walls, at);
            const bool is_hot = vec2_len(roof_fires_way_off(roofs, at, FROM_FLAMES_M)) > 0 ||
                                vec2_len(flames_way_off(&around->flames, at, FROM_GRASS_M)) > 0;
            if (gap_m > THROWS_MOST_MPS || gap_m < FROM_WALL_M || is_hot ||
                ways->next[n][home] == WAYS_NOWHERE || !is_free(all, v, around, n)) {
                continue;
            }
            look_at_roof(house, aims, count, around, n, vec2_len(vec2_sub(at, mine)), out);
        }
    }
    return out->stand >= 0;
}

/* the last place on his way: where he throws, or fills the pail */
static Vec2 goal_of(const Villager *v, const VillagersAround *around) {
    return v->pail.stand >= 0 ? around->ways->node[v->pail.stand]
                              : around->ways->spot[v->day.spot].at_m;
}

static int32_t end_node(const Villager *v, const VillagersAround *around) {
    return v->pail.stand >= 0 ? v->pail.stand : around->ways->spot[v->day.spot].node;
}

/* where he goes now: straight there once he is at the last node */
static Vec2 next_place(const Villager *v, const VillagersAround *around) {
    return v->day.node == WAYS_NOWHERE ? goal_of(v, around) : around->ways->node[v->day.node];
}

/* In a hurry nobody keeps to the paths: straight there when nothing is in the way. */
static bool sees_goal(const Villager *v, const VillagersAround *around) {
    const Vec2 by = vec2_sub(goal_of(v, around), place_of(v));
    const Vec3 from = { v->body.pos.x, v->body.pos.y, v->body.pos.z + KNEE_M };
    const ShapePath path = { from, { by.x, by.y, 0 }, SHOULDERS_M };
    ColliderHit hit;
    return !colliders_sweep(around->ground.colliders, &path, 0, &hit) &&
           !grass_fire_bars(around->flames.grass, place_of(v), goal_of(v, around));
}

static void walk(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const int32_t end = end_node(v, around);
    v->pail.looks_s += around->dt_s;
    if (day->node != WAYS_NOWHERE && v->pail.looks_s > LOOKS_AHEAD_S) {
        v->pail.looks_s = 0;
        if (sees_goal(v, around)) {
            day->node = WAYS_NOWHERE;
            day->gap_m = 1e3f;
        }
    }
    day->runs = true;
    v->does = VILLAGER_WALKS;
    if (day->node == WAYS_NOWHERE && day->gap_m == INFINITY) { /* he sets out */
        day->node = village_ways_nearest(around->ways, place_of(v), end, WAYS_NOWHERE);
        day->stuck_s = 0;
    }
    const float gap_m = vec2_len(vec2_sub(next_place(v, around), place_of(v)));
    if (day->node == WAYS_NOWHERE) {
        const bool reaches_well = v->pail.stand < 0 && /* nobody queues for a place at it */
                                  plot_gap(&around->village->well, place_of(v)) < AT_WELL_M;
        day->stage = gap_m < AT_PLACE_M || reaches_well ? DAY_THERE : DAY_WAY;
        day->left_s = 0;
    } else if (gap_m < AT_NODE_M) {
        const int32_t next = around->ways->next[day->node][end];
        day->node = day->node == end ? WAYS_NOWHERE : next;
        day->gap_m = 1e3f;
        return;
    }
    day->stuck_s += around->dt_s;
    if (gap_m < day->gap_m - GETS_ON_M) {
        day->stuck_s = 0;
        day->gap_m = gap_m;
    }
    if (day->stuck_s > STUCK_S) {
        day->node = village_ways_nearest(around->ways, place_of(v), end, day->node);
        day->stuck_s = 0;
        day->gap_m = 1e3f;
    }
}

Vec2 villager_pails_way(const Villager *v, const VillagersAround *around) {
    if (v->does != VILLAGER_WALKS || v->stoop > 0.3f) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 miss = vec2_sub(next_place(v, around), place_of(v));
    const float gap_m = vec2_len(miss);
    const Vec2 to = vec2_norm(miss);
    const float ahead = to.x * cosf(v->heading_rad) + to.y * sinf(v->heading_rad);
    const bool is_last = v->day.node == WAYS_NOWHERE;
    return vec2_scale(to, clampf(0.3f + ahead, 0.15f, 1) *
                              (is_last ? clampf(gap_m / 0.8f, 0.2f, 1) : 1));
}

float villager_pails_heading(const Villager *v, const VillagersAround *around) {
    const Vec2 to = v->pail.stand >= 0 ? (Vec2){ v->pail.aim.x, v->pail.aim.y }
                                       : around->village->well.at_m;
    const Vec2 way = v->day.stage == DAY_WAY ? vec2_sub(next_place(v, around), place_of(v))
                                             : vec2_sub(to, place_of(v));
    return atan2f(way.y, way.x);
}

static bool is_turned(const Villager *v, const VillagersAround *around) {
    return fabsf(remainderf(villager_pails_heading(v, around) - v->heading_rad, TAU_F)) <
           TURNED_RAD;
}

static void fill_up(Villager *v, const VillagersAround *around) {
    v->does = VILLAGER_STANDS;
    if (v->tool != TOOL_PAIL) { /* it stood by the well, and what he carried is there now */
        v->tool = TOOL_PAIL;
        v->pail.fill = 0;
        villager_load_take(v, around->ground.terrain);
    }
    if (is_turned(v, around) || v->pail.fill > 0) {
        v->does = VILLAGER_WORKS;
        v->pail.fill = fminf(v->pail.fill + around->dt_s / FILLS_S, 1);
    }
}

static void throw_it(Villager *v, const VillagersAround *around) {
    VillagerPail *pail = &v->pail;
    v->does = VILLAGER_STANDS;
    if (pail->swings_s <= 0 && !is_turned(v, around)) {
        return;
    }
    const float was_s = pail->swings_s - LEAVES_FROM_S;
    pail->swings_s += around->dt_s;
    const float now_s = pail->swings_s - LEAVES_FROM_S;
    const int32_t before =
        (int32_t)(clampf(was_s / LEAVES_FOR_S, 0, 1) * (float)WATER_LUMPS_OF_PAIL);
    const int32_t after =
        (int32_t)(clampf(now_s / LEAVES_FOR_S, 0, 1) * (float)WATER_LUMPS_OF_PAIL);
    for (int32_t i = before; i < after; i++) {
        Vec3 way;
        const Vec3 from = v->load.basket[0];
        const float mps = throw_least_mps(from, pail->aim, &way);
        thrown_water_leave(around->water, from, vec3_scale(way, fminf(mps, THROWS_MOST_MPS)),
                           PAIL_KG / WATER_LUMPS_OF_PAIL);
        pail->fill = 1 - (float)(i + 1) / WATER_LUMPS_OF_PAIL;
    }
    if (pail->swings_s > SWING_S) {
        pail->swings_s = 0;
        pail->fill = 0;
    }
}

/* how far his arms are round from hanging down, forwards */
static float swung_rad(float swings_s) {
    const float back = smoothf(0, SWING_BACK_S, swings_s);
    const float on = smoothf(SWING_BACK_S, LEAVES_FROM_S + LEAVES_FOR_S, swings_s);
    const float down = smoothf(LEAVES_FROM_S + 2 * LEAVES_FOR_S, SWING_S, swings_s);
    return lerpf(lerpf(-0.75f * back, 2.0f, on), 0, down);
}

/* Carried it hangs from his right hand. For the throw the left one takes its side, both swing it
 * back and up before him, and its bottom goes on outwards from the hands. */
void villager_pail_hold(Villager *v, float dt_s) {
    VillagerLoad *load = &v->load;
    const VillagerFacing to = villager_facing(v);
    const float size = v->build.hip_m / HIP_HEIGHT_M;
    const float turned = swung_rad(v->pail.swings_s);
    const float both = smoothf(0, 0.2f, v->pail.swings_s) *
                       smoothf(SWING_S, SWING_S - 0.2f, v->pail.swings_s);
    const Vec3 out = vec3_add(vec3_scale(to.fwd, sinf(turned)), (Vec3){ 0, 0, -cosf(turned) });
    Vec3 hand = v->gait.body.joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    hand = vec3_add(hand, vec3_scale(to.left, lerpf(-0.07f, 0.10f, both)));
    hand = vec3_add(hand, vec3_scale(out, ARM_M * size));
    load->grip = hand;
    load->prev_basket[0] = load->basket[0];
    load->basket[0] = vec3_add(hand, vec3_scale(out, HANDLE_M));
    if (dt_s <= 0) {
        load->prev_basket[0] = load->basket[0];
    }
    villager_arm_to(v, SIDE_RIGHT, hand, out);
    const Vec3 left = v->gait.body.joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
    if (both > 0) {
        const Vec3 side = vec3_add(vec3_add(hand, vec3_scale(out, 0.12f)),
                                   vec3_scale(to.left, 0.17f));
        villager_arm_to(v, SIDE_LEFT, vec3_lerp(left, side, both), out);
    }
    load->swing = v->stoop > 0 ? load->swing + dt_s / PULL_S : 0;
    load->swing -= floorf(load->swing);
    if (v->stoop > 0) { /* at the rope of the well, before him */
        Vec3 rope = vec3_add(v->body.pos, vec3_scale(to.fwd, 0.45f));
        rope.z += lerpf(1.25f, 0.75f, 0.5f - 0.5f * cosf(TAU_F * load->swing));
        villager_arm_to(v, SIDE_LEFT, vec3_lerp(left, rope, v->stoop), to.fwd);
    }
}

float villager_pail_bow_rad(const Villager *v) {
    const float s = v->pail.swings_s;
    const float back = smoothf(0, SWING_BACK_S, s) * smoothf(LEAVES_FROM_S, SWING_BACK_S, s);
    const float on = smoothf(SWING_BACK_S, LEAVES_FROM_S, s) * smoothf(SWING_S, LEAVES_FROM_S, s);
    return 0.24f * back - 0.14f * on;
}
