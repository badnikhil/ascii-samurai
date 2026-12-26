#include "villager_day.h"

#include <math.h>

#include "clock.h"
#include "hash.h"
#include "hero.h"
#include "village_posts.h"

#define HOURS 24.0f
#define EARLY_H 0.7f       /* from the first to the last of them, at every change of the day */
#define SALT 0x64617973u
#define DAMP_MM_H 0.15f    /* from here on one looks for a roof, */
#define DRY_MM_H 0.05f     /* and goes on so long after it has stopped: */
#define AFTER_RAIN_S 12.0f
#define NEAR_NODE_M 0.45f
#define AT_SPOT_M 0.07f
#define LOST_SPOT_M 0.35f  /* pushed off so far he goes back to it */
#define SLOWS_M 0.55f
#define DOOR_S 0.8f        /* to slide it open or shut */
#define DOOR_NEAR_M 1.15f  /* from its plane: so near he opens it, */
#define DOOR_WAITS_M 0.55f /* and waits here until it is open */
#define WALL_BEGINS_M 0.24f
#define UP_MPS 0.9f
#define SIT_S 1.3f
#define STUCK_S 5.0f
#define GETS_ON_M 0.10f
#define LIGHTS_FROM 0.10f    /* the sine of the sun's height */
#define LIT_AT_S 1.5f        /* before he goes on: until then he reaches up */
#define NIGHT_FROM (-0.12f)  /* and now all of them burn */
#define INDOORS_S 7.0f /* to put something down and to take something else */

typedef struct {
    float from_h;
    VillagerDuty duty;
    VillagerTool tool;
} DayPart;

#define PARTS 8
/* by what a village did in summer: out at first light, the heat of noon in the shade, in at dusk */
static const DayPart DAYS[VILLAGER_KINDS][PARTS] = {
    [VILLAGER_ELDER] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 6.1f, DUTY_SWEEP, TOOL_BROOM },
                         { 8.8f, DUTY_REST, TOOL_STICK },
                         { 12.0f, DUTY_HOME, TOOL_NONE },
                         { 13.8f, DUTY_REST, TOOL_STICK },
                         { 16.3f, DUTY_SWEEP, TOOL_BROOM },
                         { 18.2f, DUTY_HOME, TOOL_NONE },
                         { 24, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_WOMAN] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 5.9f, DUTY_TEND, TOOL_PACK },
                         { 11.3f, DUTY_HOME, TOOL_NONE },
                         { 12.6f, DUTY_REST, TOOL_NONE },
                         { 14.0f, DUTY_TEND, TOOL_PACK },
                         { 18.4f, DUTY_HOME, TOOL_NONE },
                         { 24, DUTY_HOME, TOOL_NONE },
                         { 24, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_FARMER] = { { 0, DUTY_HOME, TOOL_NONE },
                          { 5.8f, DUTY_WATER, TOOL_POLE },
                          { 9.4f, DUTY_TEND, TOOL_NONE },
                          { 12.2f, DUTY_REST, TOOL_NONE },
                          { 14.2f, DUTY_TEND, TOOL_NONE },
                          { 16.4f, DUTY_WATER, TOOL_POLE },
                          { 18.8f, DUTY_HOME, TOOL_NONE },
                          { 24, DUTY_HOME, TOOL_NONE } },
};

static const DayPart LIGHTING = { 0, DUTY_LAMPS, TOOL_TAPER };

static const DayPart *part_of(const Villagers *all, const Villager *v,
                              const VillagersAround *around);
static void look_at_the_sky(Villager *v, float rain_mm_h, float dt_s);
static void begin_round(const Villagers *all, Villager *v, const VillagersAround *around);
static int32_t spot_for(const Villagers *all, const Villager *v, const VillagersAround *around);
static int32_t dry_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
static int32_t nearest_unlit(const Villagers *all, const Villager *v,
                             const VillagersAround *around);
static void tell_lantern(Villagers *all, const VillagersAround *around, int32_t post, bool burns);
static bool is_taken(const Villagers *all, const Villager *v, int32_t spot);
static void set_out(Villager *v, const VillagersAround *around);
static void follow_way(Villager *v, const VillagersAround *around);
static void do_there(Villagers *all, Villager *v, const VillagersAround *around);
static void step_door(Villager *v, const VillagersAround *around);
static void watch_progress(Villager *v, const VillagersAround *around);
static Vec2 goal_of(const Villager *v, const VillagersAround *around);
static float before_wall_m(const Villager *v, const VillagersAround *around);
static float gap_to(const Villager *v, Vec2 to);
static const VillageSpot *spot_at(const VillagersAround *around, int32_t spot);
static float any(const Villager *v, int32_t salt);

void villager_day_begin(Villagers *all, Villager *v, int32_t house, const VillagersAround *around) {
    v->day = (VillagerDay){ .home = village_spot_of(around->ways, SPOT_HOME, house, 0) };
    if (v->day.home >= 0) {
        v->day.stage = DAY_INSIDE;
        v->day.lights = true; /* unless somebody does it already */
        for (int32_t i = 0; i < all->count; i++) {
            v->day.lights = v->day.lights && (&all->all[i] == v || !all->all[i].day.lights);
        }
        villager_day_place(all, v, around);
    }
}

void villager_day_place(const Villagers *all, Villager *v, const VillagersAround *around) {
    const DayPart *part = part_of(all, v, around);
    VillagerDay *day = &v->day;
    day->shelters = around->rain_mm_h > DAMP_MM_H;
    day->duty = day->shelters ? DUTY_HOME : part->duty;
    day->round = 0;
    day->door = day->sit = 0;
    day->left_s = INDOORS_S * any(v, 1);
    day->spot = day->duty == DUTY_HOME ? day->home : spot_for(all, v, around);
    const VillageSpot *spot = spot_at(around, day->spot);
    day->node = spot->node;
    day->stage = spot->kind == SPOT_HOME ? DAY_INSIDE : DAY_THERE;
    day->sit = spot->kind == SPOT_SEAT && day->stage == DAY_THERE ? 1 : 0;
    v->tool = part->tool;
    v->heading_rad = v->facing_rad = spot->heading_rad;
    v->does = VILLAGER_STANDS;
    v->vel_mps = (Vec2){ 0, 0 };
    const Vec2 at = day->stage == DAY_INSIDE ? spot->in_m : spot->at_m;
    const float up_m = day->stage == DAY_INSIDE
                           ? around->village->houses[spot->of].floor_m
                           : terrain_height(around->ground.terrain, at.x, at.y);
    entity_place(&v->body, (Vec3){ at.x, at.y, up_m });
    v->body.grounded = true;
}

void villager_day_decide(Villagers *all, Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const bool sheltered = day->shelters;
    look_at_the_sky(v, around->rain_mm_h, around->dt_s);
    step_door(v, around);
    day->greet_s = fmaxf(day->greet_s - around->dt_s, 0);
    if (v->does >= VILLAGER_BACKS_OFF || v->answer_s >= 0 || v->bow.depth > 0) {
        return; /* the sword, his balance and manners come first */
    }
    v->does = VILLAGER_STANDS;
    if (day->stage == DAY_INSIDE) {
        day->left_s -= around->dt_s;
        const DayPart *part = part_of(all, v, around);
        if (day->left_s <= 0 && !day->shelters && part->duty != DUTY_HOME) {
            day->round = day->duty == part->duty ? day->round : 0;
            day->duty = part->duty;
            v->tool = part->tool;
            begin_round(all, v, around);
            day->stage = day->spot != day->home ? DAY_OUT : DAY_INSIDE;
            v->heading_rad = v->facing_rad = spot_at(around, day->home)->heading_rad;
            day->left_s = day->spot != day->home ? 0 : 3 * INDOORS_S; /* every place is taken */
        }
        return;
    }
    const DayPart *part = part_of(all, v, around);
    if (day->stage != DAY_IN && day->stage != DAY_OUT) {
        const bool is_dry = spot_at(around, day->spot)->is_dry || day->spot == day->home;
        if (sheltered && !day->shelters && day->spot != day->home) { /* on with what he did */
            begin_round(all, v, around);
            set_out(v, around);
        } else if (day->shelters && !is_dry) {
            day->spot = dry_spot(all, v, around);
            set_out(v, around);
        } else if (!day->shelters && (part->tool != v->tool || part->duty == DUTY_HOME) &&
                   day->spot != day->home) {
            day->spot = day->home;
            set_out(v, around);
        } else if (!day->shelters && part->duty != day->duty && part->duty != DUTY_HOME &&
                   part->tool == v->tool) {
            day->duty = part->duty;
            day->round = 0;
            begin_round(all, v, around);
            set_out(v, around);
        }
    }
    watch_progress(v, around);
    if (day->stage == DAY_THERE) {
        do_there(all, v, around);
        return;
    }
    v->does = day->sit > 0 ? VILLAGER_STANDS : VILLAGER_WALKS;
    day->sit = fmaxf(day->sit - around->dt_s / SIT_S, 0);
    follow_way(v, around);
}

static const DayPart *part_of(const Villagers *all, const Villager *v,
                              const VillagersAround *around) {
    const double calendar_day = around->calendar_day;
    const uint32_t every = (1u << around->village->post_count) - 1;
    const bool is_evening = calendar_day - floor(calendar_day) > 0.5;
    if (v->day.lights && is_evening && around->sun_z < LIGHTS_FROM && all->lit != every) {
        return &LIGHTING;
    }
    const float hour = (float)((calendar_day - floor(calendar_day)) * (double)HOURS) +
                       EARLY_H * (any(v, 0) - 0.5f);
    const DayPart *part = DAYS[v->kind];
    while (part + 1 < DAYS[v->kind] + PARTS && part[1].from_h <= hour) {
        part++;
    }
    return part;
}

static void look_at_the_sky(Villager *v, float rain_mm_h, float dt_s) {
    VillagerDay *day = &v->day;
    if (rain_mm_h > DAMP_MM_H) {
        if (!day->shelters && day->stage == DAY_INSIDE) {
            day->left_s = AFTER_RAIN_S;
        }
        day->shelters = true;
        day->left_s = day->stage == DAY_INSIDE || day->sit > 0 ? AFTER_RAIN_S : day->left_s;
    } else if (day->shelters && rain_mm_h < DRY_MM_H) {
        day->left_s -= day->stage == DAY_INSIDE ? 0 : dt_s;
        day->shelters = day->left_s > 0;
    }
}

/* where the next round of his duty takes him */
static void begin_round(const Villagers *all, Villager *v, const VillagersAround *around) {
    v->day.spot = spot_for(all, v, around);
    v->day.left_s = 0;
}

static int32_t spot_for(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    const VillagerDay *day = &v->day;
    const int32_t me = (int32_t)(v - all->all), house = ways->spot[day->home].of;
    int32_t spot = -1;
    switch (day->duty) {
    case DUTY_SWEEP: spot = village_spot_of(ways, SPOT_YARD, house, day->round % 3); break;
    case DUTY_WATER: /* there and back */
        spot = day->round & 1 ? day->home : village_spot_of(ways, SPOT_WELL, -1, me & 1);
        break;
    case DUTY_TEND: {
        const int32_t plots = around->village->plot_count;
        for (int32_t i = 0; i < plots && spot < 0; i++) {
            spot = village_spot_of(ways, SPOT_PLOT, (me + i) % plots, day->round % 3);
            spot = spot >= 0 && is_taken(all, v, spot) ? -1 : spot;
        }
        break;
    }
    case DUTY_LAMPS: spot = nearest_unlit(all, v, around); break;
    case DUTY_REST: spot = dry_spot(all, v, around); break;
    case DUTY_HOME: break;
    }
    return spot < 0 || (spot != day->home && is_taken(all, v, spot)) ? day->home : spot;
}

/* the nearest seat, or in the rain any place under a roof; his home when that is nearer */
static int32_t dry_spot(const Villagers *all, const Villager *v, const VillagersAround *around) {
    const VillageWays *ways = around->ways;
    int32_t best = v->day.home;
    float best_m = v->day.shelters ? gap_to(v, ways->spot[best].at_m) : INFINITY;
    for (int32_t i = 0; i < ways->spot_count; i++) {
        const VillageSpot *spot = &ways->spot[i];
        const bool serves = v->day.shelters ? spot->is_dry : spot->kind == SPOT_SEAT;
        const bool is_his = spot->of < 0 || spot->of == ways->spot[v->day.home].of;
        /* one rests at home or on the bench; in the rain one does not ask */
        if (!serves || (!v->day.shelters && !is_his) || is_taken(all, v, i) ||
            ways->next[ways->spot[v->day.home].node][spot->node] == WAYS_NOWHERE) {
            continue;
        }
        const float far_m = gap_to(v, spot->at_m);
        if (far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

/* -1 when all of them burn */
static int32_t nearest_unlit(const Villagers *all, const Villager *v,
                             const VillagersAround *around) {
    int32_t best = -1;
    float best_m = INFINITY;
    for (int32_t i = 0; i < around->ways->spot_count; i++) {
        const VillageSpot *spot = spot_at(around, i);
        const float far_m = gap_to(v, spot->at_m);
        if (spot->kind == SPOT_LANTERN && !(all->lit >> spot->of & 1) && far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

static void tell_lantern(Villagers *all, const VillagersAround *around, int32_t post, bool burns) {
    const Vec2 lamp = village_post_lamp_m(&around->village->posts[post]);
    all->lit = burns ? all->lit | 1u << post : all->lit & ~(1u << post);
    if (around->lamps) {
        (void)(burns ? lamp_orders_light(around->lamps, lamp, around->now_s)
                     : lamp_orders_put_out(around->lamps, lamp, around->now_s));
    }
}

/* ponytail: nobody goes round to put them out, it is light by then */
void villagers_keep_lanterns(Villagers *all, const VillagersAround *around, bool jumped) {
    const bool is_morning = around->calendar_day - floor(around->calendar_day) < 0.5;
    const bool rises = is_morning && around->sun_z > 0 && all->lit != 0;
    for (int32_t i = 0; (rises || jumped) && i < around->village->post_count; i++) {
        tell_lantern(all, around, i, jumped && around->sun_z < NIGHT_FROM);
    }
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

/* from where he is; the node he stands at, or the one he was on his way to, sees him */
static void set_out(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const int32_t to = spot_at(around, day->spot)->node;
    if (around->ways->next[day->node][to] == WAYS_NOWHERE) {
        day->node = village_ways_nearest(around->ways, (Vec2){ v->body.pos.x, v->body.pos.y }, to,
                                         WAYS_NOWHERE);
    }
    if (day->node == WAYS_NOWHERE) { /* no way there from here: he stays about the house */
        day->spot = day->home;
        day->node = spot_at(around, day->home)->node;
    }
    day->stage = DAY_WAY;
    day->stuck_s = 0;
    day->gap_m = INFINITY;
}

static void follow_way(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const VillageSpot *spot = spot_at(around, day->spot);
    const float gap_m = gap_to(v, goal_of(v, around));
    if (day->stage == DAY_OUT && gap_m < NEAR_NODE_M) {
        day->node = spot_at(around, day->home)->node;
        set_out(v, around);
    } else if (day->stage == DAY_IN && gap_m < 2 * AT_SPOT_M) {
        day->stage = DAY_INSIDE;
        day->round++;
        day->left_s = INDOORS_S * (0.7f + 0.6f * any(v, day->round));
    } else if (day->stage == DAY_WAY && gap_m < NEAR_NODE_M) {
        if (day->node != spot->node) {
            day->node = around->ways->next[day->node][spot->node];
        } else {
            day->stage = spot->kind == SPOT_HOME ? DAY_IN : DAY_THERE;
            day->left_s = 0;
        }
        day->gap_m = INFINITY;
    }
}

/* the last steps, then he turns, then he does what he came for */
static void do_there(Villagers *all, Villager *v, const VillagersAround *around) {
    static const float LASTS_S[] = { [DUTY_HOME] = 0,   [DUTY_SWEEP] = 17, [DUTY_WATER] = 9,
                                     [DUTY_TEND] = 15, [DUTY_REST] = 1e6f,
                                     [DUTY_LAMPS] = 4 };
    VillagerDay *day = &v->day;
    const VillageSpot *spot = spot_at(around, day->spot);
    const float gap_m = gap_to(v, spot->at_m);
    const bool is_at_it = day->left_s > 0 || day->sit > 0;
    if (gap_m > (is_at_it ? LOST_SPOT_M : AT_SPOT_M)) {
        v->does = day->sit > 0 ? VILLAGER_STANDS : VILLAGER_WALKS;
        day->sit = fmaxf(day->sit - around->dt_s / SIT_S, 0);
        return;
    }
    if (fabsf(remainderf(spot->heading_rad - v->heading_rad, TAU_F)) > 0.15f && !is_at_it) {
        return;
    }
    if (spot->kind == SPOT_SEAT) {
        day->sit = fminf(day->sit + around->dt_s / SIT_S, 1);
        return;
    }
    if (day->shelters || spot->kind == SPOT_EAVES) {
        return;
    }
    if (day->left_s <= 0) {
        day->left_s = LASTS_S[day->duty] * (0.75f + 0.5f * any(v, day->round));
    }
    v->does = VILLAGER_WORKS;
    day->left_s -= around->dt_s;
    if (spot->kind == SPOT_LANTERN && day->left_s < LIT_AT_S && !(all->lit >> spot->of & 1)) {
        tell_lantern(all, around, spot->of, true);
    }
    if (day->left_s <= 0) {
        day->round++;
        begin_round(all, v, around);
        set_out(v, around);
    }
}

static void step_door(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const bool goes_through = day->stage == DAY_OUT || day->stage == DAY_IN;
    const bool opens = goes_through && fabsf(before_wall_m(v, around)) < DOOR_NEAR_M;
    day->door = clampf(day->door + (opens ? around->dt_s : -around->dt_s) / DOOR_S, 0, 1);
}

/* Held up for long he takes the way anew from the nearest place. */
static void watch_progress(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    if (day->stage != DAY_WAY) {
        return;
    }
    const float gap_m = gap_to(v, goal_of(v, around));
    day->stuck_s += around->dt_s;
    if (gap_m < day->gap_m - GETS_ON_M) {
        day->stuck_s = 0;
        day->gap_m = gap_m;
    }
    if (day->stuck_s > STUCK_S) {
        day->node = village_ways_nearest(around->ways, (Vec2){ v->body.pos.x, v->body.pos.y },
                                         spot_at(around, day->spot)->node, day->node);
        set_out(v, around);
    }
}

Vec2 villager_day_way(const Villager *v, const VillagersAround *around) {
    const VillagerDay *day = &v->day;
    if (v->does != VILLAGER_WALKS || day->sit > 0 || v->stoop > 0) {
        return (Vec2){ 0, 0 };
    }
    const float wall_m = before_wall_m(v, around);
    if (day->stage == DAY_IN && day->door < 0.9f && wall_m > 0 && wall_m < DOOR_WAITS_M) {
        return (Vec2){ 0, 0 };
    }
    if (day->stage == DAY_OUT && day->door < 0.9f && wall_m < 0) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 goal = goal_of(v, around);
    const Vec2 miss = vec2_sub(goal, (Vec2){ v->body.pos.x, v->body.pos.y });
    const float gap_m = vec2_len(miss);
    if (gap_m < 1e-3f) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 to = vec2_scale(miss, 1 / gap_m);
    const float ahead = to.x * cosf(v->heading_rad) + to.y * sinf(v->heading_rad);
    float pace = clampf(0.3f + ahead, 0.15f, 1); /* first he turns, then he goes */
    if (day->stage == DAY_THERE) {
        pace = fminf(pace + 0.2f, 0.12f + gap_m / SLOWS_M); /* the last step may go sideways */
    }
    return vec2_scale(to, pace);
}

bool villager_day_heading(const Villager *v, const VillagersAround *around, float *out_rad) {
    if (v->day.stage != DAY_THERE) {
        return false;
    }
    const VillageSpot *spot = spot_at(around, v->day.spot);
    *out_rad = spot->heading_rad;
    return gap_to(v, spot->at_m) < LOST_SPOT_M;
}

bool villager_day_through_door(Villager *v, const VillagersAround *around) {
    const VillagerDay *day = &v->day;
    if (day->stage != DAY_IN && day->stage != DAY_OUT) {
        return false;
    }
    if (before_wall_m(v, around) > WALL_BEGINS_M) {
        return false;
    }
    const float floor_m = around->village->houses[spot_at(around, day->home)->of].floor_m;
    Entity *body = &v->body;
    const float up_m = clampf(floor_m - body->pos.z, -UP_MPS * around->dt_s, UP_MPS * around->dt_s);
    body->prev = body->pos;
    body->pos.x += v->vel_mps.x * around->dt_s;
    body->pos.y += v->vel_mps.y * around->dt_s;
    body->pos.z = day->stage == DAY_OUT && before_wall_m(v, around) < -0.3f ? floor_m
                                                                           : body->pos.z + up_m;
    body->vel = (Vec3){ v->vel_mps.x, v->vel_mps.y, 0 };
    body->grounded = true;
    return true;
}

static Vec2 goal_of(const Villager *v, const VillagersAround *around) {
    const VillagerDay *day = &v->day;
    switch (day->stage) {
    case DAY_OUT: return spot_at(around, day->home)->at_m;
    case DAY_IN: return spot_at(around, day->home)->in_m;
    case DAY_WAY: return around->ways->node[day->node];
    default: return spot_at(around, day->spot)->at_m;
    }
}

/* from the plane of his front wall outwards */
static float before_wall_m(const Villager *v, const VillagersAround *around) {
    const Plot *walls = &around->village->houses[spot_at(around, v->day.home)->of].walls;
    return -walls->half_m.y - plot_to_local(walls, (Vec2){ v->body.pos.x, v->body.pos.y }).y;
}

static float gap_to(const Villager *v, Vec2 to) {
    return vec2_len(vec2_sub(to, (Vec2){ v->body.pos.x, v->body.pos.y }));
}

static const VillageSpot *spot_at(const VillagersAround *around, int32_t spot) {
    return &around->ways->spot[spot];
}

/* 0..1, his own for good */
static float any(const Villager *v, int32_t salt) {
    return hash_unit(v->day.home, salt, SALT);
}
