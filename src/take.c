#include "take.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "sim_fireworks.h"
#include "sim_grass_fire.h"
#include "sim_roof_fire.h"
#include "sim_storm.h"
#include "spring.h"

/* Who walks looks a pace ahead and so rounds a corner. */
#define STEERS_AHEAD_M 0.7f
#define RIDES_AHEAD_S 1.1f /* on the horse: so far ahead of it lies what it is turned to */
#define THROUGH_M 0.05f
#define ROWS_STEADY_S 0.8f /* the boat goes on turning */
#define ROWS_AHEAD_RAD 1.2f
#define ROWS_FULL_RAD 0.5f
/* Coming to rest: v^2 = 2 a s, as gently as people slow down before a door. */
#define ARRIVES_MPS2 0.55f
#define ARRIVES_LEAST_MPS 0.45f /* below it no stride would carry her on */
#define FELT_M 2.6f /* so far before it is lit a lamp begins to glow: two seconds of her way */
#define ARRIVED_M 0.10f
#define GROUND_GLIDES_PER_S 3.0f /* a camera beside her goes softly over bumps */

static void walk(const Take *take, TakeRun *run, const Scene *scene, Input *out_in);
static void press_keys(const Take *take, const TakeRun *run, const Scene *scene, float at_s,
                       Input *out_in);
static void row(const TakeWay *way, Vec2 at, const Boat *boat, Input *out_in);
static Vec2 begin_of_way(const Take *take, int32_t way);
static Vec2 point_ahead(const Take *take, int32_t way, float along_m);
static float speed_on(const TakeWay *way, float left_m);
static void give_cues(const Take *take, TakeRun *run, Scene *scene, float at_s);
static void warm_lamp(const TakeRun *run, LampOrders *lamps, const TakeCue *cue, Vec2 her_m);
static bool is_due(const TakeCue *cue, Vec2 her_m, float at_s);
static void turn_her_head(const TakeRun *run, Sim *sim);
static void begin_to_fill(TakeRun *run, const Snow *snow, float in_s);
static void fill_prints(TakeRun *run, Snow *snow);
static OrbitTripod tripod_at(const Take *take, const TakeRun *run, const Sim *sim, float at_s);
static float setting_at(const TakeSetting *settings, int32_t count, float at_s, float without);
static Vec2 her_place(const TakeRun *run, const Sim *sim);

/* ---- the shot ---- */

void take_begin(const Take *take, TakeRun *run, Scene *scene) {
    Sim *sim = &scene->sim;
    if (take->has_place && !scene_go_to(scene, take->place, take->off_place_m)) {
        fprintf(stderr, "take: the scene %s has no such place\n", take->scene);
    }
    *run = (TakeRun){ .from_m = { sim->world.ents[scene->marker].pos.x,
                                  sim->world.ents[scene->marker].pos.y } };
    sim_place_hero(sim, vec2_add(run->from_m, take->start_m));
    if (take->way_count > 0) { /* she has been on her way before the picture begins */
        const Vec2 way = vec2_sub(take->ways[0].to_m, take->start_m);
        sim->hero.facing_rad = sim->hero.heading_rad = atan2f(way.y, way.x);
        sim_place_hero(sim, vec2_add(run->from_m, take->start_m));
    }
    wind_set_mean(&sim->wind, take->wind_mps);
    if (take->has_own_weather) {
        atmosphere_release(&sim->atmosphere);
    }
    scene_start_at(scene, take->day, (double)take->hour * CLOCK_HOUR_S);
    if (take->has_snow) {
        scene_hold_snow(scene, take->snow_mm_h, take->snow_c);
    } else if (!take->has_own_weather) {
        scene_hold_rain(scene, take->rain_mm_h);
    }
    clock_set_time_scale(&sim->clock, 0);
    scene->leaves->keeps_water_clear = take->is_clear;
    sim->storm.waits_for_orders = true;
    const Vec2 her = vec2_add(run->from_m, take->start_m);
    run->ground_m.at = terrain_height(&sim->terrain, her.x, her.y);
    scene->orbit.tripod = scene->orbit.tripod_prev = tripod_at(take, run, sim, -take->lead_s);
}

void take_step(const Take *take, TakeRun *run, Scene *scene, float at_s, Input *out_in) {
    give_cues(take, run, scene, at_s);
    turn_her_head(run, &scene->sim);
    fill_prints(run, &scene->sim.snow);
    if (run->goes_s > 0) {
        scene->sim.hero_gone = fminf(scene->sim.hero_gone + SIM_DT_S / run->goes_s, 1);
    }
    const Vec2 her = vec2_add(run->from_m, her_place(run, &scene->sim));
    spring_step(&run->ground_m.at, &run->ground_m.rate,
                terrain_height(&scene->sim.terrain, her.x, her.y), GROUND_GLIDES_PER_S, SIM_DT_S);
    scene->orbit.tripod_prev = scene->orbit.tripod;
    scene->orbit.tripod = tripod_at(take, run, &scene->sim, at_s);
    if (run->petal_s > 0) {
        const OrbitTripod *camera = &scene->orbit.tripod;
        leaves_petal_to_lens(scene->leaves, camera->eye, camera->to,
                             fminf((at_s - run->petal_from_s) / run->petal_s, 1));
    }
    *out_in = input_neutral();
    walk(take, run, scene, out_in);
    press_keys(take, run, scene, at_s, out_in);
}

void take_hold_air(const Take *take, Atmosphere *air) {
    if (take->has_mist) {
        air->dew_point_c = air->temp_c - take->over_dew_c;
        air->wind_mean_mps = take->wind_mps;
    }
}

static Vec2 her_place(const TakeRun *run, const Sim *sim) {
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return vec2_sub((Vec2){ at.x, at.y }, run->from_m);
}

bool take_leads_her(const Take *take) {
    bool leads = take->way_count > 0;
    for (int32_t i = 0; i < take->cue_count; i++) {
        leads |= take->cues[i].what == TAKE_KEY || take->cues[i].what == TAKE_STRIKE;
    }
    return leads;
}

/* ---- her way ---- */

static void walk(const Take *take, TakeRun *run, const Scene *scene, Input *out_in) {
    const Vec2 her = her_place(run, &scene->sim);
    if (run->way == take->way_count) {
        return;
    }
    const TakeWay *way = &take->ways[run->way];
    const Vec2 from = begin_of_way(take, run->way), whole = vec2_sub(way->to_m, from);
    const float along_m = vec2_dot(vec2_sub(her, from), vec2_norm(whole));
    const float left_m = vec2_len(whole) - along_m;
    if (way->stands_s > 0 && (run->stood_s > 0 || left_m < ARRIVED_M)) {
        run->stood_s += SIM_DT_S;
        run->way += run->stood_s >= way->stands_s;
        run->stood_s = run->stood_s >= way->stands_s ? 0 : run->stood_s;
        return;
    }
    if (left_m < THROUGH_M) {
        run->way++;
        walk(take, run, scene, out_in);
        return;
    }
    if (aboard_carries(&scene->sim.aboard)) {
        row(way, her, &scene->sim.boat, out_in);
        return;
    }
    const float ahead_m = ride_carries(&scene->sim.ride)
                              ? fmaxf(2, RIDES_AHEAD_S * scene->sim.horse.walker.speed_mps)
                              : STEERS_AHEAD_M;
    const Vec2 to = vec2_sub(point_ahead(take, run->way, along_m + ahead_m), her);
    const float share = speed_on(way, left_m) / scene->sim.hero.pace.walk_mps;
    const Vec2 move = vec2_scale(vec2_norm(to), fminf(share, 1));
    out_in->held[ACT_RUN] = share > 1;
    out_in->move = scene_is_world_view(scene) ? orbit_from_ground(&scene->orbit, move) : move;
}

/* in the boat: keys ahead, and to the side until the bow points there */
static void row(const TakeWay *way, Vec2 at, const Boat *boat, Input *out_in) {
    const Vec2 to = vec2_rot(vec2_sub(way->to_m, at), -boat->pose.heading_rad);
    const float off_rad = atan2f(to.y, to.x) - ROWS_STEADY_S * boat->turns_radps;
    const bool is_ahead = fabsf(off_rad) < ROWS_AHEAD_RAD;
    out_in->move = vec2_scale((Vec2){ clampf(-off_rad / ROWS_FULL_RAD, -1, 1), is_ahead ? 1 : 0 },
                              fminf(way->pace_mps, 1));
}

static Vec2 begin_of_way(const Take *take, int32_t way) {
    return way > 0 ? take->ways[way - 1].to_m : take->start_m;
}

/* so far along the way, and on along the next ones unless she stands before them */
static Vec2 point_ahead(const Take *take, int32_t way, float along_m) {
    for (;; way++) {
        const Vec2 from = begin_of_way(take, way), to = take->ways[way].to_m;
        const float long_m = vec2_len(vec2_sub(to, from));
        const bool is_last = way + 1 == take->way_count || take->ways[way].stands_s > 0;
        if (along_m < long_m || is_last) {
            /* past its end the line goes on: she keeps her course on the last centimetres */
            return vec2_add(from, vec2_scale(vec2_norm(vec2_sub(to, from)), along_m));
        }
        along_m -= long_m;
    }
}

static float speed_on(const TakeWay *way, float left_m) {
    if (way->stands_s == 0) {
        return way->pace_mps;
    }
    const float slows_mps = sqrtf(2 * ARRIVES_MPS2 * left_m);
    return fminf(way->pace_mps, fmaxf(slows_mps, ARRIVES_LEAST_MPS));
}

/* down in the step that reaches its second, up again held_s later */
static void press_keys(const Take *take, const TakeRun *run, const Scene *scene, float at_s,
                       Input *out_in) {
    for (int32_t i = 0; i < take->cue_count; i++) {
        const TakeCue *cue = &take->cues[i];
        const float since_s = at_s - cue->when, was_s = since_s - SIM_DT_S;
        if (cue->what != TAKE_KEY || since_s < 0 || was_s >= cue->held_s) {
            continue;
        }
        const Vec2 her = her_place(run, &scene->sim);
        const Vec2 aim = vec2_norm(vec2_sub((Vec2){ cue->at_m.x, cue->at_m.y }, her));
        out_in->aim = scene_is_world_view(scene) ? orbit_from_ground(&scene->orbit, aim) : aim;
        out_in->held[cue->key] = since_s < cue->held_s;
        out_in->pressed[cue->key] = was_s < 0;
        out_in->released[cue->key] = since_s >= cue->held_s;
    }
}

/* ---- cues ---- */

static void give_cues(const Take *take, TakeRun *run, Scene *scene, float at_s) {
    LampOrders *lamps = &scene->sim.lamp_orders;
    const Vec2 her = her_place(run, &scene->sim);
    const double now_s = sim_time_s(&scene->sim);
    for (int32_t i = 0; i < take->cue_count; i++) {
        const TakeCue *cue = &take->cues[i];
        if (cue->what == TAKE_LIGHT && cue->by_distance) {
            warm_lamp(run, lamps, cue, her);
        }
        if (run->done[i] || !is_due(cue, her, at_s)) {
            continue;
        }
        run->done[i] = true;
        const Vec2 at = vec2_add(run->from_m, (Vec2){ cue->at_m.x, cue->at_m.y });
        switch (cue->what) {
        case TAKE_LIGHT: (void)lamp_orders_light(lamps, at, now_s); break;
        case TAKE_OUT: (void)lamp_orders_put_out(lamps, at, now_s); break;
        case TAKE_LOOK:
            run->looks = true;
            run->looks_at_m = (Vec3){
                at.x, at.y, cue->at_m.z + terrain_height(&scene->sim.terrain, at.x, at.y)
            };
            break;
        case TAKE_STRIKE: sim_storm_strike(&scene->sim, at); break;
        case TAKE_GLOW: storm_glow(&scene->sim.storm, at); break;
        case TAKE_BURN:
            (void)sim_light_grass(&scene->sim, at, false);
            sim_light_roof(&scene->sim, at);
            break;
        case TAKE_AHEAD: run->looks = false; break;
        case TAKE_GONE: run->goes_s = fmaxf(cue->at_m.x, SIM_DT_S); break;
        case TAKE_HOUR: scene_start_at(scene, take->day, (double)cue->at_m.x * CLOCK_HOUR_S); break;
        case TAKE_WITHOUT: run->tricks_off = cue->tricks_off; break;
        case TAKE_GUST: wind_send_front(&scene->sim.wind, cue->at_m.x, WIND_HARD_GUST); break;
        case TAKE_POUR: atmosphere_hold_rain(&scene->sim.atmosphere, cue->at_m.x); break;
        case TAKE_SHELL: {
            const int32_t form = (int32_t)clampf(cue->at_m.x, 0, FIREWORK_FORMS - 1);
            sim_fireworks_shoot(&scene->sim, (FireworkForm)form, cue->at_m.y, cue->at_m.z);
            break;
        }
        case TAKE_PETAL:
            run->petal_from_s = at_s;
            run->petal_s = fmaxf(cue->at_m.x, SIM_DT_S);
            break;
        case TAKE_FILL: begin_to_fill(run, &scene->sim.snow, cue->at_m.x); break;
        case TAKE_KEY: break; /* press_keys */
        }
    }
}

/* It feels her come from some steps away, and grows cold behind her. */
static void warm_lamp(const TakeRun *run, LampOrders *lamps, const TakeCue *cue, Vec2 her_m) {
    const Vec2 place = { cue->at_m.x, cue->at_m.y };
    const float left_m = vec2_len(vec2_sub(place, her_m)) - cue->when;
    lamp_orders_warm(lamps, vec2_add(run->from_m, place), 1 - left_m / FELT_M);
}

static bool is_due(const TakeCue *cue, Vec2 her_m, float at_s) {
    const Vec2 place = { cue->at_m.x, cue->at_m.y };
    return cue->by_distance ? vec2_len(vec2_sub(place, her_m)) <= cue->when : at_s >= cue->when;
}

static void turn_her_head(const TakeRun *run, Sim *sim) {
    HeroGaze *gaze = &sim->gait.gaze;
    *gaze = (HeroGaze){ .is_led = true, .is_cued = run->looks };
    if (run->looks) {
        const Vec3 way = vec3_sub(run->looks_at_m, sim->gait.body.joint[JOINT_HEAD]);
        gaze->left_rad = remainderf(atan2f(way.y, way.x) - sim->gait.heading_rad, TAU_F);
        gaze->up_rad = atan2f(way.z, vec2_len((Vec2){ way.x, way.y }));
    }
}

/* The clock of a take stands, and with it the snowfall: here the hour it would need is played in
 * seconds. The deepest print is level at the end of them. */
static void begin_to_fill(TakeRun *run, const Snow *snow, float in_s) {
    const uint32_t kept = snow->trodden < SNOW_PRINTS ? snow->trodden : SNOW_PRINTS;
    float deepest_m = 0;
    for (uint32_t i = 0; i < kept; i++) {
        deepest_m = fmaxf(deepest_m, snow_print_deep_m(snow, &snow->prints[i]));
    }
    run->fills_s = fmaxf(in_s, SIM_DT_S);
    run->fills_m = deepest_m / run->fills_s;
}

static void fill_prints(TakeRun *run, Snow *snow) {
    if (run->fills_s > 0) {
        snow->filled_m += (double)(run->fills_m * SIM_DT_S);
        run->fills_s -= SIM_DT_S;
    }
}

/* ---- the camera ---- */

static OrbitTripod tripod_at(const Take *take, const TakeRun *run, const Sim *sim, float at_s) {
    int32_t next = 0;
    while (next < take->eye_count && take->eyes[next].at_s <= at_s) {
        next++;
    }
    const TakeEye *to = &take->eyes[next < take->eye_count ? next : take->eye_count - 1];
    const TakeEye *from = &take->eyes[next > 0 ? next - 1 : 0];
    const float share = to == from ? 0 : smoothf(from->at_s, to->at_s, at_s);
    const Vec2 her = her_place(run, sim);
    const Vec2 from_m = take->goes_beside ? vec2_add(run->from_m, her) : run->from_m;
    const float ground_m = take->goes_beside ? run->ground_m.at
                                             : terrain_height(&sim->terrain, from_m.x, from_m.y);
    const Vec3 origin = { from_m.x, from_m.y, ground_m };
    const float lens_deg = setting_at(take->zoom_deg, take->zoom_count, at_s, take->lens_deg);
    return (OrbitTripod){ .stands = true,
                          .half_view = tanf(lens_deg * PI_F / 360),
                          .focus_m = setting_at(take->focus_m, take->focus_count, at_s, 0),
                          .eye = vec3_add(origin, vec3_lerp(from->eye_m, to->eye_m, share)),
                          .to = vec3_add(origin, vec3_lerp(from->to_m, to->to_m, share)) };
}

/* it goes softly from one to the next, and rests before and after */
static float setting_at(const TakeSetting *settings, int32_t count, float at_s, float without) {
    float is = count > 0 ? settings[0].is : without;
    for (int32_t i = 1; i < count; i++) {
        const TakeSetting *from = &settings[i - 1], *to = &settings[i];
        if (at_s > from->at_s) {
            is = lerpf(from->is, to->is, smoothf(from->at_s, to->at_s, at_s));
        }
    }
    return is;
}
