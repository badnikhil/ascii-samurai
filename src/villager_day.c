#include "villager_day.h"

#include <math.h>

#include "hero.h"
#include "roof_fire.h"
#include "villager_lanterns.h"
#include "villager_pails.h"
#include "villager_plan.h"
#include "villager_rounds.h"

#define DAMP_MM_H 0.15f    /* from here on one looks for a roof, */
#define DRY_MM_H 0.05f     /* and goes on so long after it has stopped: */
#define DRESSES_S 5.0f
#define AFTER_RAIN_S 12.0f
#define NEAR_NODE_M 0.45f
#define HER_PLACE_M 0.9f /* so near a place she stands on it, */
#define PAST_HER_M 1.5f  /* and from so far it counts as reached */
#define AT_SPOT_M 0.07f
#define LOST_SPOT_M 0.35f  /* pushed off so far he goes back to it */
#define STRAYED_M 2.0f     /* and from there he takes the way there anew */
#define SLOWS_M 0.55f
#define DOOR_S 0.8f        /* to slide it open or shut */
#define DOOR_NEAR_M 1.15f  /* from its plane: so near he opens it, */
#define DOOR_WAITS_M 0.55f /* and waits here until it is open */
#define WALL_BEGINS_M 0.24f
#define UP_MPS 0.9f
#define SIT_S 1.3f
#define COVERS_S 0.7f /* to swing the basket from the back over the head */
#define HAND_S 0.25f  /* to the door */
#define HANDLE_UP_M 0.95f
#define STUCK_S 5.0f
#define GETS_ON_M 0.10f
#define LIT_AT_S 1.5f        /* before he goes on: until then he reaches up */
#define CALLS_S 3.0f
#define HEARS_FIRE_M 18.0f /* from the foot of his steps; nearer than */
#define HELPS_WITHIN_M 40.0f /* who can help hears of it from farther off */
#define TOO_NEAR_M 4.5f   /* he does not come out */
#define SEES_GONE_M 2.2f /* from where he would stand: near enough to see that nothing is left */
#define LOOKS_AT_GONE_S 3.5f
#define INDOORS_S 7.0f /* to put something down and to take something else */

static void look_at_the_sky(Villager *v, float rain_mm_h, float dt_s);
static void begin_round(const Villagers *all, Villager *v, const VillagersAround *around);
static float fire_from_steps_m(const Villager *v, const VillagersAround *around);
static bool own_house_burns(const Villager *v, const VillagersAround *around);
static bool own_house_burnt(const Villager *v, const VillagersAround *around);
static void keep_out(Villager *v, const VillagersAround *around);
static bool comes_to_look(Villager *v, const VillagersAround *around);
static void set_out(Villager *v, const VillagersAround *around);
static void follow_way(Villager *v, const VillagersAround *around);
static void do_there(Villagers *all, Villager *v, const VillagersAround *around);
static void step_door(Villager *v, const VillagersAround *around);
static void step_basket(Villager *v, float dt_s);
static void watch_progress(Villager *v, const VillagersAround *around);
static bool finds_it_gone(const Villagers *all, Villager *v, const VillagersAround *around);
static Vec2 goal_of(const Villager *v, const VillagersAround *around);
static float before_wall_m(const Villager *v, const VillagersAround *around);
static float gap_to(const Villager *v, Vec2 to);
static bool she_stands_on(const VillagersAround *around, Vec2 place);
static const VillageSpot *spot_at(const VillagersAround *around, int32_t spot);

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
    const DayPart *part = villager_plan_at(all, v, around);
    VillagerDay *day = &v->day;
    const bool rains = around->rain_mm_h > DAMP_MM_H;
    day->cape = rains && villager_works_in_rain(v);
    day->shelters = rains && !day->cape;
    day->duty = day->shelters ? DUTY_HOME : part->duty;
    day->round = villager_first_round(all, v);
    day->door = day->sit = 0;
    day->left_s = INDOORS_S * villager_any(v, 1);
    day->spot = day->duty == DUTY_HOME ? day->home : villager_round_spot(all, v, around);
    if (villagers_miss(around, spot_at(around, day->spot)->needs_prop)) { /* he has heard of it */
        day->spot = day->home;
    }
    const VillageSpot *spot = spot_at(around, day->spot);
    day->node = spot->node;
    day->stage = spot->kind == SPOT_HOME ? DAY_INSIDE : DAY_THERE;
    day->sit = spot->kind == SPOT_SEAT && day->stage == DAY_THERE ? 1 : 0;
    v->tool = part->tool;
    v->pail = (VillagerPail){ 0 };
    v->heading_rad = v->facing_rad = spot->heading_rad;
    v->does = VILLAGER_STANDS;
    v->vel_mps = (Vec2){ 0, 0 };
    const Vec2 at = day->stage == DAY_INSIDE ? spot->in_m : spot->at_m;
    const float up_m = day->stage == DAY_INSIDE
                           ? around->village->houses[spot->of].floor_m
                           : terrain_height(around->ground.terrain, at.x, at.y);
    entity_place(&v->body, (Vec3){ at.x, at.y, up_m });
    v->body.grounded = true;
    villager_put_on_way(all, v, around);
}

void villager_day_decide(Villagers *all, Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const bool sheltered = day->shelters;
    look_at_the_sky(v, around->rain_mm_h, around->dt_s);
    step_door(v, around);
    step_basket(v, around->dt_s);
    day->runs = day->shelters ||
                (day->duty == DUTY_PLAY && villager_any(v, 200 + day->round) < 0.75f);
    day->greet_s = fmaxf(day->greet_s - around->dt_s, 0);
    /* he gets up when he backs away from her sword or from fire, or when his seat is gone */
    if (v->does == VILLAGER_BACKS_OFF || v->does == VILLAGER_FEARS_FIRE ||
        villagers_miss(around, spot_at(around, day->spot)->needs_prop)) {
        day->sit = fmaxf(day->sit - around->dt_s / SIT_S, 0);
    }
    const bool only_watches =
        v->does == VILLAGER_FEARS_FIRE && !v->fright.runs && v->fright.startles_s <= 0;
    if ((v->does < VILLAGER_BACKS_OFF || only_watches) && villager_pails_decide(all, v, around)) {
        return;
    }
    if (v->does >= VILLAGER_BACKS_OFF || v->answer_s >= 0 || v->bow.depth > 0 ||
        v->hears.heeds_s > 0) {
        return; /* the sword, his balance and manners come first */
    }
    v->does = VILLAGER_STANDS;
    if (day->stage == DAY_INSIDE) {
        if (comes_to_look(v, around)) {
            return;
        }
        day->left_s -= around->dt_s;
        const DayPart *part = villager_plan_at(all, v, around);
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
    if (day->stage == DAY_THERE && gap_to(v, spot_at(around, day->spot)->at_m) > STRAYED_M) {
        set_out(v, around); /* fire or her sword has driven him off */
    }
    if (day->stage == DAY_OUT && !own_house_burns(v, around) &&
        fire_from_steps_m(v, around) < TOO_NEAR_M) {
        day->stage = DAY_IN; /* back again */
    }
    const DayPart *part = villager_plan_at(all, v, around);
    if (own_house_burnt(v, around)) {
        keep_out(v, around);
    } else if (day->stage != DAY_IN && day->stage != DAY_OUT) {
        const bool is_dry = spot_at(around, day->spot)->is_dry || day->spot == day->home;
        if (sheltered && !day->shelters && day->spot != day->home) { /* on with what he did */
            begin_round(all, v, around);
            set_out(v, around);
        } else if (day->shelters && !is_dry) {
            day->spot = villager_dry_spot(all, v, around);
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
    if (finds_it_gone(all, v, around)) {
        return;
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

static void look_at_the_sky(Villager *v, float rain_mm_h, float dt_s) {
    VillagerDay *day = &v->day;
    const bool is_in = day->stage == DAY_INSIDE, rains = rain_mm_h > DAMP_MM_H;
    if (is_in) { /* there he takes his cape, or hangs it up */
        const bool dresses = rains && villager_works_in_rain(v);
        if (dresses && !day->cape) {
            day->left_s = fminf(day->left_s, DRESSES_S);
        }
        day->cape = dresses;
    }
    if (day->cape) {
        day->shelters = false;
    } else if (rains) {
        day->shelters = true;
        day->left_s = is_in || day->sit > 0 ? AFTER_RAIN_S : day->left_s;
    } else if (day->shelters && rain_mm_h < DRY_MM_H) {
        day->left_s -= is_in ? 0 : dt_s;
        day->shelters = day->left_s > 0;
    }
}

/* where the next round of his duty takes him */
static void begin_round(const Villagers *all, Villager *v, const VillagersAround *around) {
    v->day.spot = villager_round_spot(all, v, around);
    v->day.left_s = 0;
}

/* INFINITY: nothing burns where he hears of it */
static float fire_from_steps_m(const Villager *v, const VillagersAround *around) {
    if (!around->flames.grass || !flames_any(&around->flames)) {
        return INFINITY;
    }
    const Vec2 steps = spot_at(around, v->day.home)->at_m;
    const float hears_m = villager_can_help(v) ? HELPS_WITHIN_M : HEARS_FIRE_M;
    const float far_m = vec2_len(flames_way_off(&around->flames, steps, hears_m));
    return far_m > 0 ? far_m : INFINITY;
}

static bool own_house_burns(const Villager *v, const VillagersAround *around) {
    return around->flames.roofs &&
           around->flames.roofs->all[spot_at(around, v->day.home)->of].burning > 0;
}

static bool own_house_burnt(const Villager *v, const VillagersAround *around) {
    return around->flames.roofs && /* or it burns now */
           around->flames.roofs->all[spot_at(around, v->day.home)->of].has_burnt;
}

/* Whoever was on his way home turns back at the door, and stays in the yard. */
static void keep_out(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const int32_t house = spot_at(around, day->home)->of;
    const int32_t yard = village_spot_of(around->ways, SPOT_YARD, house, 1);
    if (day->spot != day->home || yard < 0) {
        return;
    }
    day->spot = yard;
    if (day->stage == DAY_IN) {
        day->stage = DAY_OUT;
    } else if (day->stage != DAY_OUT) {
        set_out(v, around);
    }
}

/* Something burns before his house, or the house itself: out of the door and into the yard. There
 * he minds it (villager_fire.h), and goes home when the hour has it so. */
static bool comes_to_look(Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const VillageSpot *home = spot_at(around, day->home);
    const int32_t yard = village_spot_of(around->ways, SPOT_YARD, home->of, 1);
    const float far_m = fire_from_steps_m(v, around);
    const bool is_told = far_m > TOO_NEAR_M && far_m < INFINITY && !day->shelters;
    if ((!is_told && !own_house_burns(v, around)) || yard < 0) {
        return false;
    }
    day->spot = yard;
    day->stage = DAY_OUT;
    v->heading_rad = v->facing_rad = home->heading_rad;
    return true;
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
    const Vec2 goal = goal_of(v, around);
    const float gap_m = gap_to(v, goal);
    const float near_m = she_stands_on(around, goal) ? PAST_HER_M : NEAR_NODE_M;
    if (day->stage == DAY_OUT && gap_m < near_m) {
        day->node = spot_at(around, day->home)->node;
        set_out(v, around);
    } else if (day->stage == DAY_IN && gap_m < 2 * AT_SPOT_M) {
        day->stage = DAY_INSIDE;
        day->round++;
        day->left_s = INDOORS_S * (0.7f + 0.6f * villager_any(v, day->round));
    } else if (day->stage == DAY_WAY && gap_m < near_m) {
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
                                     [DUTY_LAMPS] = 4,    [DUTY_PLAY] = 2.5f,
                                     [DUTY_BELL] = 1e6f,  [DUTY_TALK] = 24 };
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
        const bool calls = spot->kind != SPOT_TALK && day->duty == DUTY_TALK;
        day->left_s = (calls ? CALLS_S : LASTS_S[day->duty]) * (0.75f + 0.5f * villager_any(v, day->round));
    }
    const bool is_work = day->duty != DUTY_PLAY && day->duty != DUTY_TALK &&
                         day->duty != DUTY_BELL;
    v->does = is_work ? VILLAGER_WORKS : VILLAGER_STANDS;
    day->left_s -= around->dt_s;
    if (spot->kind == SPOT_LANTERN && day->left_s < LIT_AT_S) {
        villager_lantern_tell(all, around, spot->of, v->tool == TOOL_TAPER);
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
    if (!goes_through) {
        day->hand = 0;
        return;
    }
    const bool slides = opens && day->door < 1 && day->stage == DAY_IN;
    day->hand = clampf(day->hand + (slides ? around->dt_s : -around->dt_s) / HAND_S, 0, 1);
    const House *house = &around->village->houses[spot_at(around, day->home)->of];
    const Vec2 way = house_doorway(house);
    const float slid_m = house_door_slid_m(house, day->door);
    const Vec2 at =
        plot_to_world(&house->walls, (Vec2){ way.x + slid_m, -house->walls.half_m.y - 0.08f });
    day->grip = (Vec3){ at.x, at.y, house->floor_m + HANDLE_UP_M };
}

/* an empty one keeps the rain off who runs */
static void step_basket(Villager *v, float dt_s) {
    VillagerDay *day = &v->day;
    const bool covers = v->tool == TOOL_PACK && day->shelters && day->duty == DUTY_TEND &&
                        day->round < VILLAGER_BASKET_FILLS && day->stage == DAY_WAY;
    day->cover = clampf(day->cover + (covers ? dt_s : -dt_s) / COVERS_S, 0, 1);
}

/* What he comes for was cut down: he stops before it, looks, and does something else. */
static bool finds_it_gone(const Villagers *all, Villager *v, const VillagersAround *around) {
    VillagerDay *day = &v->day;
    const VillageSpot *spot = spot_at(around, day->spot);
    const bool comes = day->stage == DAY_WAY || day->stage == DAY_THERE;
    if (!comes || !villagers_miss(around, spot->needs_prop) ||
        gap_to(v, spot->at_m) > SEES_GONE_M) {
        day->gone_s = 0;
        return false;
    }
    day->gone_s += around->dt_s;
    if (day->gone_s > LOOKS_AT_GONE_S) {
        day->gone_s = 0;
        day->found_gone = spot->needs_prop;
        begin_round(all, v, around);
        set_out(v, around);
    }
    return true;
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
    if (v->pail.helps) {
        return villager_pails_way(v, around);
    }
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
    const bool waits = gap_m < PAST_HER_M && she_stands_on(around, goal); /* until she goes */
    if (gap_m < 1e-3f || waits) {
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
    const VillageSpot *spot = spot_at(around, v->day.spot);
    if (v->pail.helps) {
        *out_rad = villager_pails_heading(v, around);
        return true;
    }
    if (v->day.gone_s > 0) { /* towards what is left of it */
        const Vec2 thing = around->village->props[spot->needs_prop - 1].plot.at_m;
        *out_rad = atan2f(thing.y - v->body.pos.y, thing.x - v->body.pos.x);
        return true;
    }
    if (v->day.stage != DAY_THERE) {
        return false;
    }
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

static bool she_stands_on(const VillagersAround *around, Vec2 place) {
    const Vec2 off = { around->her.pos.x - place.x, around->her.pos.y - place.y };
    return around->her.is_there && vec2_len(off) < HER_PLACE_M;
}

static const VillageSpot *spot_at(const VillagersAround *around, int32_t spot) {
    return &around->ways->spot[spot];
}
