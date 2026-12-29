#include "sim_fireworks.h"

#include <math.h>

#include "physics_constants.h"

#define FROM_WATER_M 8.0f
#define PEOPLE_FROM_WATER_M 1.6f
#define SHORE_STEP_M 0.2f
#define LEANS_AWAY 0.40f /* 22 degrees: a tangent */
#define SHORE_AT_MOST_M 60.0f /* from the middle of the lake */
#define UP_M 72.0f            /* a shell of 60 mm; the lean takes a tenth of it */
#define UP_THERE_M 60.0f      /* the wind that carries stars and smoke is that of this height */

#define NEAR_M 1.5f /* so far from the battery she can light one */
#define REACHES_S 0.45f
#define FUSE_S 1.1f
#define FUSE_UP_M 0.62f /* over the ground, at the foot of the muzzle */
#define LEANS 0.42f     /* TASTE: she keeps her face away */
#define SINKS_M 0.10f
#define BEFORE_HER 0.2f /* the cosine: else she lights it without a look */

#define SHOW_DAY CLOCK_DAYS_PER_YEAR
#define SHOW_HOUR 23.0f /* an hour of the calendar is a minute of play: it ends at midnight */
#define SHOW_LASTS_H 0.2f /* whoever comes later than this has missed its beginning */
#define PEOPLE_FROM_HOUR 21.0f /* that evening they are out, */
#define PEOPLE_TO_HOUR 0.6f    /* and until so late in the new year */
#define WATCHED_S 120.0f    /* after a shell on any other night: the shore is a minute's walk */
#define WAITS_S 12.0f       /* so long after a shot they still look up, for the next one */
#define STILL_SEEN 0.3f /* of its light */
#define DARK_SUN_Z (-0.05f)
#define RAINS_MM_H 0.15f

typedef struct {
    float bursts_s; /* since the show began */
    FireworkForm form;
    float up_m, aside_deg;
} ShowShell;
static const ShowShell SHOW[] = {
    { 5.0f, FIREWORK_CHRYSANTHEMUM, 74, 0 }, { 9.0f, FIREWORK_PEONY, 68, 9 },
    { 12.5f, FIREWORK_RING, 72, -8 },        { 16.0f, FIREWORK_CHANGE, 76, 3 },
    { 19.0f, FIREWORK_WILLOW, 79, -4 },      { 24.0f, FIREWORK_PEONY, 67, -13 },
    { 24.7f, FIREWORK_PEONY, 67, 13 },       { 28.0f, FIREWORK_RING, 77, 0 },
    { 31.0f, FIREWORK_CHRYSANTHEMUM, 72, -9 }, { 34.0f, FIREWORK_CHANGE, 72, 9 },
    { 37.5f, FIREWORK_WILLOW, 77, -11 },     { 38.4f, FIREWORK_WILLOW, 77, 11 },
    { 43.0f, FIREWORK_RING, 70, -10 },       { 43.8f, FIREWORK_CHANGE, 76, 0 },
    { 46.5f, FIREWORK_PEONY, 68, 10 },       { 50.0f, FIREWORK_CHRYSANTHEMUM, 81, 0 },
    /* the last five */
    { 57.0f, FIREWORK_WILLOW, 83, 0 },       { 58.0f, FIREWORK_PEONY, 65, -15 },
    { 58.5f, FIREWORK_CHANGE, 65, 15 },      { 59.2f, FIREWORK_RING, 76, -6 },
    { 60.0f, FIREWORK_CHRYSANTHEMUM, 74, 5 },
};
enum { SHOW_SHELLS = sizeof SHOW / sizeof SHOW[0] };
#define SHELL_FLIES_S 3.4f /* each a little less or more, by its height */
#define SHOW_S 62.0f

static bool is_dark(const Sim *sim) {
    return sim->sky.sun_dir.z < DARK_SUN_Z;
}

static bool is_last_night(const Sim *sim) {
    const float hour = clock_hour(&sim->clock);
    return (sim->clock.day_of_year == SHOW_DAY && hour >= PEOPLE_FROM_HOUR) ||
           (sim->clock.day_of_year == 1 && hour < PEOPLE_TO_HOUR);
}

/* from the middle of the lake that way, until so much dry ground lies behind; false: too far */
static bool goes_ashore(const Sim *sim, Vec2 way, float behind_m, Vec2 *out_at) {
    float dry_m = 0;
    for (float out_m = 0; out_m < SHORE_AT_MOST_M && dry_m < behind_m; out_m += SHORE_STEP_M) {
        *out_at = vec2_add(sim->biomes.places[PLACE_POND].at_m, vec2_scale(way, out_m));
        const bool is_dry =
            terrain_height(&sim->terrain, out_at->x, out_at->y) > sim->biomes.pond_level_m;
        dry_m = is_dry ? dry_m + SHORE_STEP_M : 0;
    }
    return dry_m >= behind_m;
}

/* The lake lies between the shells and the people, as at a real show. */
void sim_fireworks_lay(Sim *sim) {
    Fireworks *all = &sim->fireworks;
    const Vec2 middle = sim->biomes.places[PLACE_POND].at_m;
    const Vec2 way = vec2_norm(vec2_sub(middle, sim->village.middle_m));
    Vec2 at;
    if (!sim->village.is_there || !goes_ashore(sim, way, FROM_WATER_M, &at) ||
        !goes_ashore(sim, vec2_scale(way, -1), PEOPLE_FROM_WATER_M, &all->people_m)) {
        return;
    }
    all->has_battery = true;
    all->battery = (Vec3){ at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
    all->along = (Vec2){ -way.y, way.x };
    all->leans = vec2_scale(way, LEANS_AWAY);
    for (int32_t i = 0; i < FIREWORK_TUBES; i++) {
        const Vec3 top = firework_tube(all, i);
        const Shape tube = shape_post((Vec3){ top.x, top.y, all->battery.z },
                                      FIREWORK_TUBE_HALF_M, FIREWORK_TUBE_M);
        colliders_add(&sim->colliders, &tube, &SURFACE_WOOD);
    }
}

void sim_fireworks_shoot(Sim *sim, FireworkForm form, float up_m, float aside_deg) {
    Fireworks *all = &sim->fireworks;
    if (!all->has_battery) {
        return;
    }
    const float higher = wind_height_factor(UP_THERE_M, WIND_ROUGHNESS_SHORT_GRASS_M);
    fireworks_shoot(all, form, up_m, aside_deg, vec2_scale(sim->wind.mean_mps, higher));
    if (is_dark(sim)) {
        all->watched_s = WATCHED_S;
    }
}

Vec2 sim_fireworks_seen_at(const Sim *sim) {
    const Fireworks *all = &sim->fireworks;
    return vec2_add((Vec2){ all->battery.x, all->battery.y }, vec2_scale(all->leans, UP_M));
}

static Vec3 fuse_at(const Sim *sim) {
    const Fireworks *all = &sim->fireworks;
    const Vec3 top = firework_tube(all, (int32_t)(all->count % FIREWORK_TUBES));
    return (Vec3){ top.x, top.y, all->battery.z + FUSE_UP_M };
}

static void light_by_hand(Sim *sim, const Input *in) {
    Fireworks *all = &sim->fireworks;
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const float far_m = vec2_len((Vec2){ all->battery.x - her.x, all->battery.y - her.y });
    const bool may = far_m < NEAR_M && sim->sword.move == MOVE_SHEATHED &&
                     !ride_carries(&sim->ride) && all->fuse_s <= 0;
    if (in->pressed[ACT_FIREWORK] && may) {
        all->lights = true;
    }
    all->lights = all->lights && far_m < NEAR_M;
    all->hand = clampf(all->hand + (all->lights ? SIM_DT_S : -SIM_DT_S) / REACHES_S, 0, 1);
    if (all->hand >= 1) {
        all->lights = false;
        all->fuse_s = FUSE_S;
    }
}

/* the shells that leave the tubes in this step, so that they burst on their seconds */
static void run_show(Sim *sim) {
    Fireworks *all = &sim->fireworks;
    const float late_h = clock_hour(&sim->clock) - SHOW_HOUR;
    const bool begins = all->show_s <= 0 && sim->clock.day_of_year == SHOW_DAY && late_h >= 0 &&
                        late_h < SHOW_LASTS_H && all->shown_year != sim->clock.year && sim->rain.rate_mm_h < RAINS_MM_H &&
                        sim->clock.time_scale > 0; /* a take has its own */
    if (all->show_s <= 0 && !begins) {
        return;
    }
    all->shown_year = sim->clock.year;
    const float was_s = all->show_s;
    all->show_s += SIM_DT_S;
    for (int32_t i = 0; i < SHOW_SHELLS; i++) {
        const float at_s = SHOW[i].bursts_s - SHELL_FLIES_S;
        if (at_s > was_s && at_s <= all->show_s) {
            sim_fireworks_shoot(sim, SHOW[i].form, SHOW[i].up_m, SHOW[i].aside_deg);
        }
    }
    all->show_s = all->show_s < SHOW_S ? all->show_s : 0;
}

/* Only the first bang after a quiet time: later they are gone already. */
static void scare_animals(Sim *sim) {
    const Fireworks *all = &sim->fireworks;
    if (all->count == 0) {
        return;
    }
    const uint32_t first = all->count > FIREWORKS_KEPT ? all->count - FIREWORKS_KEPT : 0;
    for (uint32_t i = first; i < all->count; i++) {
        const Firework *one = &all->all[i % FIREWORKS_KEPT];
        const Firework *before = i > first ? &all->all[(i - 1) % FIREWORKS_KEPT] : NULL;
        if (before && before->age_s - one->age_s < FIREWORK_SMOKE_S) {
            continue;
        }
        const Vec2 from = { one->burst_at.x, one->burst_at.y };
        if (sim->deer.count > 0 &&
            firework_is_heard(one, one->flies_s,
                              vec3_len(vec3_sub(one->burst_at, sim->deer.deer[0].body.pos)),
                              SIM_DT_S)) {
            deer_frighten(&sim->deer, from);
        }
        if (firework_is_heard(one, one->flies_s,
                              vec3_len(vec3_sub(one->burst_at, sim->horse.body.pos)), SIM_DT_S)) {
            horse_frighten(&sim->horse, from);
        }
    }
}

void sim_fireworks_step(Sim *sim, const Input *in) {
    Fireworks *all = &sim->fireworks;
    if (!all->has_battery) {
        return;
    }
    fireworks_step(all, SIM_DT_S);
    all->watched_s = fmaxf(all->watched_s - SIM_DT_S, 0);
    if (all->fuse_s > 0) {
        all->fuse_s -= SIM_DT_S;
        if (all->fuse_s <= 0) {
            all->fuse_s = 0;
            sim_fireworks_shoot(sim, (FireworkForm)(all->lit++ % FIREWORK_FORMS), UP_M, 0);
        }
    }
    if (sim->hero_entity != SIM_NO_HERO) {
        light_by_hand(sim, in);
    }
    run_show(sim);
    scare_animals(sim);
}

/* What people look at: the newest burst while its stars burn, else the shell that comes next. */
static const Firework *watched(const Fireworks *all) {
    const Firework *last = fireworks_last(all);
    for (uint32_t back = 1; back <= FIREWORKS_KEPT && back <= all->count; back++) {
        const Firework *one = &all->all[(all->count - back) % FIREWORKS_KEPT];
        if (firework_shines(one, one->age_s - one->flies_s) > STILL_SEEN) {
            return one;
        }
    }
    return last;
}

Festival sim_festival(const Sim *sim) {
    const Fireworks *all = &sim->fireworks;
    const Firework *one = watched(all);
    Festival festival = { .is_on = all->has_battery && (all->watched_s > 0 || is_last_night(sim)),
                          .is_in_sky = one && all->watched_s > WATCHED_S - WAITS_S };
    if (festival.is_in_sky) {
        const float burst_s = one->age_s - one->flies_s;
        festival.at = burst_s < 0 ? firework_shell_at(one, one->age_s)
                                 : firework_middle(one, burst_s);
    }
    return festival;
}

void sim_fireworks_stance(const Sim *sim, HeroStance *stance) {
    const float share = smoothf(0, 1, sim->fireworks.hand);
    stance->lean += LEANS * share;
    stance->sink_m += SINKS_M * share;
}

void sim_fireworks_reach(Sim *sim) {
    if (sim->fireworks.hand <= 0) {
        return;
    }
    Skeleton *body = &sim->gait.body;
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 to = vec3_sub(fuse_at(sim), shoulder), way = vec3_norm(to);
    if (vec3_dot(way, body->pelvis.fwd) < BEFORE_HER) {
        return;
    }
    const ArmGoal goal = { .wrist = vec3_sub(fuse_at(sim), vec3_scale(way, HAND_M)),
                           .fingers = way,
                           .pole = body_axes_vector(&body->chest, (Vec3){ -0.5f, -0.7f, -0.4f }),
                           .share = smoothf(0, 1, sim->fireworks.hand),
                           .palm = { 0, 0, -1 } };
    skeleton_reach(body, SIDE_RIGHT, &goal);
}
