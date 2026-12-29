#include "villager_rounds.h"

#include <math.h>

#include "villager_bell.h"
#include "villager_lanterns.h"
#include "villager_plan.h"

#define WAITS_WITHIN_M 30.0f
#define PLAYS_WITHIN_M 13.0f
#define CALLS_WITHIN_M 14.0f
#define BESIDE_HER_M 1.9f /* nearer she is in the way */
#define VISITS_M 26.0f
#define NEAR_MIDDLE_M 16.0f
#define ROOM_M 1.3f

static int32_t play_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
static int32_t talk_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
static int32_t call_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
static int32_t watch_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
static bool is_taken(const Villagers *all, const Villager *v, int32_t spot);
static float gap_m(const Villager *v, Vec2 to);
static bool is_free(const Villagers *all, const Villager *v, const VillagersAround *around,
                    Vec2 at);

int32_t villager_round_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    const VillagerDay *day = &v->day;
    const int32_t me = (int32_t)(v - all->all), house = ways->spot[day->home].of;
    int32_t spot = -1;
    switch (day->duty) {
    case DUTY_SWEEP: spot = village_spot_of(ways, SPOT_YARD, house, day->round % 3); break;
    case DUTY_WATER: /* there and back */
        for (int32_t i = 0; !(day->round & 1) && i < 3 && spot < 0; i++) {
            spot = village_spot_of(ways, SPOT_WELL, -1, (me + i) % 3);
            spot = spot >= 0 && is_taken(all, v, spot) ? -1 : spot;
        }
        break;
    case DUTY_TALK:
        spot = day->round & 1 ? call_spot(all, v, around) : talk_spot(all, v, around);
        break;
    case DUTY_TEND: {
        const int32_t plots = around->village->plot_count;
        for (int32_t i = 0; i < plots && spot < 0; i++) {
            spot = village_spot_of(ways, SPOT_PLOT, (me + i) % plots, day->round % 3);
            spot = spot >= 0 && is_taken(all, v, spot) ? -1 : spot;
        }
        break;
    }
    case DUTY_LAMPS: spot = villager_lantern_next(all, v, around); break;
    case DUTY_PLAY: spot = play_spot(all, v, around); break;
    case DUTY_WATCH: spot = watch_spot(all, v, around); break;
    case DUTY_REST: spot = villager_dry_spot(all, v, around); break;
    case DUTY_BELL: spot = village_spot_of(ways, SPOT_BELL, -1, 0); break;
    case DUTY_HOME: break;
    }
    return spot < 0 || (spot != day->home && is_taken(all, v, spot)) ? day->home : spot;
}

int32_t villager_dry_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    int32_t best = v->day.home;
    if (v->day.shelters && (villager_works_in_rain(v) || !villager_waits_in_rain(v))) {
        return best;
    }
    float best_m = v->day.shelters ? WAITS_WITHIN_M : INFINITY;
    for (int32_t i = 0; i < ways->spot_count; i++) {
        const VillageSpot *spot = &ways->spot[i];
        const bool serves = v->day.shelters ? spot->is_dry : spot->kind == SPOT_SEAT;
        const bool is_his = spot->of < 0 || spot->of == ways->spot[v->day.home].of;
        /* one rests at home or on the bench; in the rain one does not ask */
        const bool knows_it_gone = spot->needs_prop > 0 && spot->needs_prop == v->day.found_gone;
        if (!serves || (!v->day.shelters && !is_his) || is_taken(all, v, i) || knows_it_gone ||
            ways->next[ways->spot[v->day.home].node][spot->node] == WAYS_NOWHERE) {
            continue;
        }
        const float far_m = gap_m(v, spot->at_m);
        if (far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

/* anywhere on the square, as a child runs about */
static int32_t play_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const int32_t count = around->ways->spot_count;
    const Vec2 middle = around->village->middle_m;
    const int32_t first = (int32_t)(villager_any(v, 100 + v->day.round) * (float)count);
    for (int32_t i = 0; i < count; i++) {
        const int32_t at = (first + i) % count;
        const VillageSpot *spot = &around->ways->spot[at];
        const bool is_open = spot->kind == SPOT_YARD || spot->kind == SPOT_WELL ||
                             spot->kind == SPOT_LANTERN || spot->kind == SPOT_TALK;
        if (is_open && at != v->day.spot && !is_taken(all, v, at) &&
            vec2_len(vec2_sub(spot->at_m, middle)) < PLAYS_WITHIN_M) {
            return at;
        }
    }
    return -1;
}

/* where somebody waits for company, else where nobody is yet */
static int32_t talk_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    int32_t empty = -1;
    for (int32_t i = 0; i + 1 < ways->spot_count; i++) {
        if (ways->spot[i].kind != SPOT_TALK || ways->spot[i + 1].kind != SPOT_TALK ||
            ways->spot[i].of != ways->spot[i + 1].of) {
            continue;
        }
        const bool one = is_taken(all, v, i), two = is_taken(all, v, i + 1);
        if (one != two) {
            return one ? i + 1 : i;
        }
        empty = !one && empty < 0 ? i : empty;
    }
    return empty;
}

/* Every other one on the shore, the rest in the street, where he who rings the bell later is
 * too: it is near. Where one place is full, at the other. */
static int32_t watch_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const int32_t first = villager_is_ringer(all, v) ? WATCH_STREET : (int32_t)(v - all->all) % 2;
    for (int32_t i = 0; i < 2 * WATCH_PLACES; i++) {
        const int32_t place = (first + i / WATCH_PLACES) % 2, nth = i % WATCH_PLACES;
        const int32_t spot = village_spot_of(around->ways, SPOT_WATCH, place, nth);
        if (spot >= 0 && !is_taken(all, v, spot)) {
            return spot;
        }
    }
    return -1;
}

/* An errand. If she is in the village and has not been greeted yet, it leads by where she is;
 * else to another house. */
static int32_t call_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    const Vec2 her = { around->her.pos.x, around->her.pos.y };
    int32_t best = -1;
    float best_m = around->her.is_there && v->day.greet_s <= 0 ? CALLS_WITHIN_M : 0;
    for (int32_t i = 0; i < ways->spot_count; i++) {
        const VillageSpot *spot = &ways->spot[i];
        const float far_m = vec2_len(vec2_sub(spot->at_m, her));
        const bool serves =
            spot->kind == SPOT_YARD || spot->kind == SPOT_TALK || spot->kind == SPOT_LANTERN;
        if (serves && far_m > BESIDE_HER_M && far_m < best_m && !is_taken(all, v, i)) {
            best_m = far_m;
            best = i;
        }
    }
    const int32_t houses = around->village->house_count, own = ways->spot[v->day.home].of;
    for (int32_t i = 0; best < 0 && i < houses; i++) {
        const int32_t house = (own + 1 + v->day.round + i) % houses;
        const int32_t yard = village_spot_of(ways, SPOT_YARD, house, 1);
        const bool is_near = yard >= 0 && vec2_len(vec2_sub(ways->spot[yard].at_m,
                                                           around->village->middle_m)) < VISITS_M;
        best = is_near && house != own && !is_taken(all, v, yard) ? yard : best;
    }
    return best;
}

static bool is_taken(const Villagers *all, const Villager *v, int32_t spot) {
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *other = &all->all[i];
        if (other != v && other->day.stage > DAY_INSIDE && other->day.spot == spot) {
            return true;
        }
    }
    return false;
}

static float gap_m(const Villager *v, Vec2 to) {
    return vec2_len(vec2_sub(to, (Vec2){ v->body.pos.x, v->body.pos.y }));
}

int32_t villager_first_round(const Villagers *all, const Villager *v) {
    const int32_t me = (int32_t)(v - all->all);
    return me / VILLAGER_KINDS & 1; /* two of a kind do not do the same */
}

void villager_put_on_way(const Villagers *all, Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const VillageWays *ways = around->ways;
    const bool calls = day->duty == DUTY_TALK && ways->spot[day->spot].kind != SPOT_TALK;
    if (day->shelters || (day->duty != DUTY_WATER && day->duty != DUTY_PLAY && !calls)) {
        return;
    }
    int32_t from = ways->spot[day->home].node, to = ways->spot[day->spot].node;
    if (day->duty == DUTY_WATER && day->round & 1) { /* he is coming home from the well */
        const int32_t well = village_spot_of(ways, SPOT_WELL, -1, (int32_t)(v - all->all) % 3);
        to = from;
        from = well >= 0 ? ways->spot[well].node : from;
    }
    float whole_m = 0;
    for (int32_t at = from; at != to; at = ways->next[at][to]) {
        if (ways->next[at][to] == WAYS_NOWHERE) {
            return;
        }
        whole_m += vec2_len(vec2_sub(ways->node[ways->next[at][to]], ways->node[at]));
    }
    /* so far from the busy end, which is the middle of the village */
    for (int32_t try = 0; try < 6 && whole_m > 1; try++) {
        const float off_m = NEAR_MIDDLE_M * (0.15f + 0.4f * villager_any(v, 2)) + 1.4f * (float)try;
        float left_m = to == ways->spot[day->home].node ? fminf(off_m, 0.8f * whole_m)
                                                        : fmaxf(whole_m - off_m, 0);
        int32_t at = from, next = ways->next[at][to];
        float long_m = vec2_len(vec2_sub(ways->node[next], ways->node[at]));
        while (left_m > long_m && next != to) {
            left_m -= long_m;
            at = next;
            next = ways->next[at][to];
            long_m = vec2_len(vec2_sub(ways->node[next], ways->node[at]));
        }
        const Vec2 way = vec2_sub(ways->node[next], ways->node[at]);
        const Vec2 on = vec2_lerp(ways->node[at], ways->node[next], fminf(left_m / long_m, 1));
        if (is_free(all, v, around, on)) {
            entity_place(&v->body,
                         (Vec3){ on.x, on.y, terrain_height(around->ground.terrain, on.x, on.y) });
            v->body.grounded = true;
            v->heading_rad = v->facing_rad = atan2f(way.y, way.x);
            v->does = VILLAGER_WALKS;
            day->node = next;
            day->stage = DAY_WAY;
            day->gap_m = INFINITY;
            return;
        }
    }
}

static bool is_free(const Villagers *all, const Villager *v, const VillagersAround *around,
                    Vec2 at) {
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *other = &all->all[i];
        if (other != v && other->day.stage != DAY_INSIDE && gap_m(other, at) < ROOM_M) {
            return false;
        }
    }
    const Vec2 her = { around->her.pos.x, around->her.pos.y };
    return !around->her.is_there || vec2_len(vec2_sub(her, at)) > 2 * ROOM_M;
}
