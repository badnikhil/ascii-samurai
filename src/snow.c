#include "snow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "snow_moved.h"
#include "snow_shelter.h"

#define HOURS_PER_DAY ((double)CLOCK_HOURS_PER_DAY)
#define LEAP_H 0.75      /* a longer step is worked out hour by hour */
#define LOOK_BACK_DAYS 21 /* in this climate no older snow is left */
#define MILD_C 13.0f     /* a month this warm has no snow, and nobody needs to look back */
/* a snowfall that is held at the start has lasted a night */
#define HELD_MM 15.0f
#define TRACE_MM 0.02f /* the last of it goes at once */

/* New snow by the temperature: Hedstrom and Pomeroy 1998, 67.9 + 51.3 exp(T / 2.6) kg/m3. It
 * settles by about a hundredth of the way to old snow in an hour (Verseghy 1991: 0.24 a day),
 * wet snow faster; the last is an estimate. */
#define NEW_KG_M3 67.9f
#define NEW_WARM_KG_M3 51.3f
#define NEW_PER_C 2.6f
#define OLD_KG_M3 300.0f
#define SETTLES_PER_H 0.01f
#define SETTLES_WET_PER_H 0.05f

/* Thaw: 4 mm a day for each degree over 0, the usual degree-day factor; and what the light melts:
 * lux to W/m2 by 120 lm/W, of which old snow keeps 0.3, against 334 kJ/kg. */
#define THAW_MM_H_C (4.0f / 24)
#define LIGHT_MM_H_LUX (0.3f / 120 * 3600 / 334e3f)
/* in frost the light only warms it: from so cold on none of it melts */
#define TOO_COLD_C -4.0f

#define DRIFTS_FROM_MPS 5.0f /* at 10 m; dry new snow */
#define DRIFTS_PER_H 0.25f   /* at twice that */
#define DRIFTED_LEAST 0.25f  /* no snow comes down quite evenly */
#define EVENED_PER_MM 0.05f  /* by new snow that falls in still air */
#define FILLS_M_H 0.02f      /* a hole, in the drift of twice that wind */

#define ON_HER_MOST_MM 3.0f
#define ON_HER_HELD_MM 1.4f /* when a held snowfall begins */
#define SHAKES_OFF_PER_M 0.12f /* of it, by each metre faster than a walk */
#define SHAKES_FROM_MPS 1.8f
/* she sets out: a shrug and a toss of the head; estimated, as the two above */
#define STANDS_BELOW_MPS 0.05f
#define SETS_OUT_MPS 0.35f
#define STOOD_LEAST_S 2.0f
#define SHAKES_FOR_S 0.9f
#define SHAKES_OFF_PER_S 3.0f
#define HORSE_SHAKES_PER_M 0.5f
#define ON_GROUND_M 0.05f /* higher she stands on a step or a stone */
#define PRINT_LEAST_M 0.006f /* thinner snow keeps no print */
#define SAME_PLACE_M 0.03f   /* a foot set down so near stands in its old print */
#define COMES_DOWN_SWING 0.5f /* the second half of its way through the air */

/* where it lies less by itself */
#define WASHED_M 0.35f /* so near the level of the sea */
#define STEEP_FROM 0.9f
#define STEEP_TO 1.5f /* metres up for each metre: from here none stays */
#define DRIFT_SPREAD 0.75f

static void look_back(Snow *snow, const SnowAround *around, double from_day, double to_day);
static void advance(Snow *snow, const Atmosphere *air, const SkyLight *sky, float hours);
static void fall(Snow *snow, const Atmosphere *air, float hours);
static void thaw(Snow *snow, const Atmosphere *air, const SkyLight *sky, float hours);
static void drift(Snow *snow, const Atmosphere *air, float hours);
static float new_kg_per_m3(float temp_c);
static float drifts_at(Vec2 at_m);
static void tread_foot(Snow *snow, const Terrain *terrain, const HeroGait *gait, int32_t side);
static float lowest_of_foot(const BodyBuild *build, const Foot *foot);
static void print_press(Snow *snow, const Foot *foot, int32_t side, Vec3 ground, float sunk_m);
static void print_draw_out(Snow *snow, const BodyBuild *build, const Foot *foot, int32_t side);
static void print_end(Snow *snow, int32_t side);
static SnowPrint *print_of(Snow *snow, int32_t side);
static float along_print(const SnowPrint *print, Vec3 at);

bool snow_init(Snow *snow) {
    memset(snow, 0, sizeof *snow);
    snow->drifted = DRIFTED_LEAST;
    snow->kg_per_m3 = new_kg_per_m3(0);
    snow->shelter = calloc(SNOW_SHELTER_CELLS * SNOW_SHELTER_CELLS, sizeof *snow->shelter);
    snow->moved = calloc(SNOW_SHELTER_CELLS * SNOW_SHELTER_CELLS, sizeof *snow->moved);
    if (!snow->shelter || !snow->moved) {
        fprintf(stderr, "snow: out of memory\n");
        snow_shutdown(snow);
        return false;
    }
    return true;
}

void snow_shutdown(Snow *snow) {
    free(snow->shelter);
    free(snow->moved);
    memset(snow, 0, sizeof *snow);
}

void snow_settle(Snow *snow) {
    snow->has_begun = false;
}

void snow_step(Snow *snow, const SnowAround *around) {
    const double now = clock_calendar_day(around->clock);
    const double hours = (now - snow->calendar_day) * HOURS_PER_DAY;
    snow_shelter_follow(snow, around);
    if (!snow->has_begun || hours < 0) {
        memset(snow->lying_mm, 0, sizeof snow->lying_mm);
        snow->drifted = DRIFTED_LEAST;
        snow->has_begun = true;
        snow->begins++;
        snow_moved_forget(snow);
        if (around->air->holds_cold) {
            for (int32_t i = 0; i < SNOW_SUNS; i++) {
                snow->lying_mm[i] = HELD_MM;
            }
            snow->kg_per_m3 = new_kg_per_m3(around->air->temp_c);
            snow->on_her_mm = around->air->rain_rate_mm_h > 0 ? ON_HER_HELD_MM : 0;
            snow->on_horse_mm = snow->on_her_mm;
        } else if (!around->air->is_held) {
            look_back(snow, around, now - LOOK_BACK_DAYS, now);
        }
    } else if (hours > LEAP_H) {
        look_back(snow, around, fmax(snow->calendar_day, now - LOOK_BACK_DAYS), now);
    }
    const bool has_leapt = !(hours >= 0 && hours <= LEAP_H);
    advance(snow, around->air, around->sky, has_leapt ? 0 : (float)hours);
    const float gathers_mm = snow->rate_mm_h * snow_hours(around->clock);
    snow->on_her_mm = fminf(snow->on_her_mm + gathers_mm, ON_HER_MOST_MM);
    snow->calendar_day = now;
}

/* the weather and the light of each hour once more; 2 ms for all of the days */
static void look_back(Snow *snow, const SnowAround *around, double from_day, double to_day) {
    const float mean_c = climate_on(1 + 0.5 * (from_day + to_day)).temp_c;
    if (around->air->config.rain_share <= 0 || (!snow_lies(snow) && mean_c > MILD_C)) {
        return;
    }
    Atmosphere air = *around->air;
    SimClock clock = *around->clock;
    const int32_t steps = (int32_t)ceil((to_day - from_day) * HOURS_PER_DAY);
    const double step_day = (to_day - from_day) / steps;
    atmosphere_settle(&air, from_day);
    for (int32_t i = 0; i < steps; i++) { /* the middle of each stands for it */
        const double day = from_day + (i + 0.5) * step_day;
        atmosphere_step(&air, day, 0);
        clock.year = CLOCK_START_YEAR;
        clock_set_calendar(&clock, 1, day * CLOCK_DAY_S);
        const SkyLight clear = sky_light_at(&clock);
        const SkyLight sky = sky_light_under_clouds(&clear, air.cloud_cover);
        advance(snow, &air, &sky, (float)(step_day * HOURS_PER_DAY));
    }
}

static void advance(Snow *snow, const Atmosphere *air, const SkyLight *sky, float hours) {
    const float frozen = 1 - atmosphere_melted(air);
    snow->rate_mm_h = air->rain_rate_mm_h * frozen;
    snow->wetness = clampf(1 + air->temp_c / 5, 0, 1);
    if (snow->rate_mm_h <= 0 && !snow_lies(snow)) {
        snow->on_her_mm = 0;
        return;
    }
    fall(snow, air, hours);
    thaw(snow, air, sky, hours);
    drift(snow, air, hours);
}

static void fall(Snow *snow, const Atmosphere *air, float hours) {
    const float new_mm = snow->rate_mm_h * hours, was_mm = snow->lying_mm[0];
    if (new_mm <= 0) {
        return;
    }
    const float new_kg_m3 = new_kg_per_m3(air->temp_c);
    /* the depths of the two add up */
    snow->kg_per_m3 = (was_mm + new_mm) / (was_mm / snow->kg_per_m3 + new_mm / new_kg_m3);
    for (int32_t i = 0; i < SNOW_SUNS; i++) {
        snow->lying_mm[i] += new_mm;
    }
    snow->filled_m += (double)(new_mm / new_kg_m3);
}

static void thaw(Snow *snow, const Atmosphere *air, const SkyLight *sky, float hours) {
    const float over_c = fmaxf(air->temp_c, 0);
    const float ready = clampf(1 - air->temp_c / TOO_COLD_C, 0, 1);
    const float sun_lux = sky->sun_lux * fmaxf(sky->sun_dir.z, 0);
    const float wet = clampf(over_c, 0, 1);
    for (int32_t i = 0; i < SNOW_SUNS; i++) {
        const float lux = sky->sky_lux + (float)i * SNOW_SUN_STEP * sun_lux;
        const float gone_mm = hours * (THAW_MM_H_C * over_c + LIGHT_MM_H_LUX * lux * ready);
        const float left_mm = snow->lying_mm[i] - gone_mm;
        snow->lying_mm[i] = left_mm > TRACE_MM || snow->rate_mm_h > 0 ? fmaxf(left_mm, 0) : 0;
    }
    snow->on_her_mm = fmaxf(snow->on_her_mm - hours * THAW_MM_H_C * over_c, 0);
    const float settles = 1 - expf(-hours * lerpf(SETTLES_PER_H, SETTLES_WET_PER_H, wet));
    snow->kg_per_m3 += (OLD_KG_M3 - snow->kg_per_m3) * settles;
}

static void drift(Snow *snow, const Atmosphere *air, float hours) {
    const float dry = 1 - snow->wetness;
    const float blows =
        fmaxf(vec2_len(air->wind_mean_mps) / DRIFTS_FROM_MPS - 1, 0) * (0.3f + 0.7f * dry);
    snow->filled_m += (double)(hours * FILLS_M_H * blows);
    snow->drifted += (1 - snow->drifted) * (1 - expf(-hours * DRIFTS_PER_H * blows));
    if (blows <= 0) {
        const float evened = expf(-hours * EVENED_PER_MM * snow->rate_mm_h);
        snow->drifted = lerpf(DRIFTED_LEAST, snow->drifted, evened);
    }
}

float snow_hours(const SimClock *clock) {
    const float step_s = clock_calendar_dt_s(clock);
    return (step_s > 0 ? step_s : SIM_DT_S * CLOCK_TIME_SCALE_DEFAULT) / (float)CLOCK_HOUR_S;
}

static float new_kg_per_m3(float temp_c) {
    return NEW_KG_M3 + NEW_WARM_KG_M3 * expf(fminf(temp_c, 0) / NEW_PER_C);
}

float snow_open_depth_m(const Snow *snow, float sun) {
    const float at = clampf(sun / SNOW_SUN_STEP, 0, SNOW_SUNS - 1);
    const int32_t i = at < SNOW_SUNS - 2 ? (int32_t)at : SNOW_SUNS - 2;
    return lerpf(snow->lying_mm[i], snow->lying_mm[i + 1], at - (float)i) / snow->kg_per_m3;
}

/* snow_depth in snow.glsl does the same */
float snow_depth_m(const Snow *snow, const Terrain *terrain, Vec2 at) {
    const TerrainSample ground = terrain_sample(terrain, at.x, at.y);
    const float above_sea_m = (float)ground.height_m - terrain->sea_level_m;
    if (!snow_lies(snow) || above_sea_m < WASHED_M) {
        return 0;
    }
    const Vec3 up = vec3_norm((Vec3){ -ground.slope_x, -ground.slope_y, 1 });
    const float faces = fmaxf(up.z * SNOW_SUN_UP - up.y * SNOW_SUN_NORTH, 0) / SNOW_SUN_UP;
    const Vec3 shelter = snow_shelter_at(snow, at);
    const float steep = vec2_len((Vec2){ ground.slope_x, ground.slope_y });
    const float holds = 1 - clampf((steep - STEEP_FROM) / (STEEP_TO - STEEP_FROM), 0, 1);
    const float piled = 1 + 2 * DRIFT_SPREAD * snow->drifted * (drifts_at(at) - 0.5f);
    return snow_open_depth_m(snow, faces * shelter.y) * shelter.x * holds * piled *
               (1 + fminf(shelter.z, 0)) +
           fmaxf(shelter.z, 0) * SNOW_PILE_MOST_M;
}

/* 0..1: long low drifts across the winter's wind from the west */
static float drifts_at(Vec2 at) {
    const float broad = sinf(at.x * 0.47f + 1.7f * sinf(at.y * 0.19f + 0.8f));
    const float fine = sinf(at.x * 1.21f + at.y * 0.35f + 1.4f * sinf(at.y * 0.53f));
    return 0.5f + 0.32f * broad + 0.18f * fine;
}

void snow_tread(Snow *snow, const Terrain *terrain, const HeroGait *gait, float goes_mps) {
    const float over_mps = fmaxf(goes_mps - SHAKES_FROM_MPS, 0);
    if (goes_mps < STANDS_BELOW_MPS) {
        snow->stood_s += SIM_DT_S;
    } else if (goes_mps > SETS_OUT_MPS) {
        snow->shaken_s = snow->stood_s > STOOD_LEAST_S ? SHAKES_FOR_S : snow->shaken_s;
        snow->stood_s = 0;
    }
    snow->shaken_s = fmaxf(snow->shaken_s - SIM_DT_S, 0);
    const float shakes_per_s =
        SHAKES_OFF_PER_M * over_mps + (snow->shaken_s > 0 ? SHAKES_OFF_PER_S : 0);
    snow->shakes_mm_s = snow->on_her_mm * shakes_per_s;
    snow->on_her_mm -= snow->shakes_mm_s * SIM_DT_S;
    snow->treads++;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        tread_foot(snow, terrain, gait, side);
    }
}

void snow_on_horse(Snow *snow, float goes_mps, const SimClock *clock) {
    const float gathers_mm = snow->rate_mm_h * snow_hours(clock);
    const float shakes_per_s = HORSE_SHAKES_PER_M * fmaxf(goes_mps - SHAKES_FROM_MPS, 0);
    snow->on_horse_mm = snow_lies(snow) ? fminf(snow->on_horse_mm + gathers_mm, ON_HER_MOST_MM) : 0;
    snow->on_horse_mm *= expf(-shakes_per_s * SIM_DT_S);
}

void snow_tread_hoof(Snow *snow, const Terrain *terrain, Vec2 at_m, float heading_rad) {
    snow->prints[snow->trodden++ % SNOW_PRINTS] =
        (SnowPrint){ .at = { at_m.x, at_m.y, terrain_height(terrain, at_m.x, at_m.y) },
                     .heading_rad = heading_rad,
                     .deep_m = snow_depth_m(snow, terrain, at_m),
                     .filled_m = snow->filled_m,
                     .came = snow->treads,
                     .left = snow->treads };
}

/* A print begins where the foot breaks the surface, lies where the foot stands, and is drawn out
 * ahead until the foot has left it: in deep snow one runs into the next, a furrow. */
static void tread_foot(Snow *snow, const Terrain *terrain, const HeroGait *gait, int32_t side) {
    const Foot *foot = &gait->foot[side];
    const Vec3 on = foot->planted ? foot->sole : foot->ankle;
    const Vec3 ground = { on.x, on.y, terrain_height(terrain, on.x, on.y) };
    const float snow_m = snow_depth_m(snow, terrain, (Vec2){ on.x, on.y });
    const float sunk_m = ground.z + snow_m - lowest_of_foot(gait->build, foot);
    const bool is_on_thing = foot->planted && foot->sole.z >= ground.z + ON_GROUND_M;
    if (snow_m < PRINT_LEAST_M || sunk_m <= 0 || is_on_thing) {
        print_end(snow, side);
    } else if (foot->planted || foot->swing > COMES_DOWN_SWING) {
        print_press(snow, foot, side, ground, sunk_m);
    } else {
        print_draw_out(snow, gait->build, foot, side);
    }
}

static float lowest_of_foot(const BodyBuild *build, const Foot *foot) {
    if (foot->planted) {
        return foot->sole.z;
    }
    const float toes_up = sinf(foot->pitch_rad);
    const float end_m = toes_up > 0 ? -build->heel_back_m : build->ball_ahead_m;
    return foot->ankle.z - build->ankle_m * cosf(foot->pitch_rad) + end_m * toes_up;
}

/* the foot comes down through the snow, or stands in it */
static void print_press(Snow *snow, const Foot *foot, int32_t side, Vec3 ground, float sunk_m) {
    SnowPrint *print = print_of(snow, side);
    const bool has_stood = print && print->came != 0;
    if (!print || (has_stood && (snow->foot_lifts[side] ||
                                 fabsf(along_print(print, ground)) > SAME_PLACE_M))) {
        print_end(snow, side);
        snow->foot_in[side] = ++snow->trodden;
        print = print_of(snow, side);
        *print = (SnowPrint){ .at = ground,
                              .heading_rad = foot->heading_rad,
                              .filled_m = snow->filled_m };
    } else if (has_stood) {
        return;
    }
    print->back_m += fmaxf(along_print(print, ground), 0);
    print->at = ground;
    print->heading_rad = foot->heading_rad;
    print->deep_m = fmaxf(print->deep_m, sunk_m);
    print->came = foot->planted ? snow->treads : 0;
}

/* the foot goes up and forward, its ball last */
static void print_draw_out(Snow *snow, const BodyBuild *build, const Foot *foot, int32_t side) {
    SnowPrint *print = print_of(snow, side);
    if (!print) {
        return;
    }
    snow->foot_lifts[side] = true;
    const float ball_m =
        cosf(foot->pitch_rad) * build->ball_ahead_m + sinf(foot->pitch_rad) * build->ankle_m;
    const float out_m = along_print(print, foot->ankle) + ball_m - build->ball_ahead_m;
    print->front_m = fmaxf(print->front_m, out_m);
}

static void print_end(Snow *snow, int32_t side) {
    SnowPrint *print = print_of(snow, side);
    if (print) {
        print->left = snow->treads;
    }
    snow->foot_in[side] = 0;
    snow->foot_lifts[side] = false;
}

/* the one her foot is in, or NULL */
static SnowPrint *print_of(Snow *snow, int32_t side) {
    const uint32_t number = snow->foot_in[side];
    return number ? &snow->prints[(number - 1) % SNOW_PRINTS] : NULL;
}

static float along_print(const SnowPrint *print, Vec3 at) {
    return (at.x - print->at.x) * cosf(print->heading_rad) +
           (at.y - print->at.y) * sinf(print->heading_rad);
}

float snow_print_deep_m(const Snow *snow, const SnowPrint *print) {
    return fmaxf(print->deep_m - (float)(snow->filled_m - print->filled_m), 0);
}

uint32_t snow_hash(const Snow *snow) {
    const uint32_t kept = snow->trodden < SNOW_PRINTS ? snow->trodden : SNOW_PRINTS;
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, snow->lying_mm, sizeof snow->lying_mm);
    hash = fnv1a_bytes(hash, &snow->kg_per_m3, sizeof snow->kg_per_m3);
    hash = fnv1a_bytes(hash, &snow->drifted, sizeof snow->drifted);
    hash = fnv1a_bytes(hash, &snow->filled_m, sizeof snow->filled_m);
    hash = fnv1a_bytes(hash, &snow->trodden, sizeof snow->trodden);
    for (uint32_t i = 0; i < kept; i++) {
        const SnowPrint *print = &snow->prints[i];
        const float values[] = { print->at.x, print->at.y, print->at.z, print->heading_rad,
                                 print->deep_m, print->back_m, print->front_m };
        hash = fnv1a_bytes(hash, values, sizeof values);
        hash = fnv1a_bytes(hash, &print->filled_m, sizeof print->filled_m);
    }
    hash = fnv1a_bytes(hash, snow->foot_lifts, sizeof snow->foot_lifts);
    return fnv1a_bytes(hash, snow->foot_in, sizeof snow->foot_in);
}
