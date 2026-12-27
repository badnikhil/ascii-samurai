#include "fireflies.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"

/* When. The genji firefly flashes from the end of May to the middle or end of June, most from
 * 20:15 to 21:30, few after 22:00, less in the cold, in wind and under a full moon (Weathernews,
 * firefly calendar 2026). The slopes between are by eye. */
#define FIRST_DAY 145.0f /* 25 May */
#define FULL_FROM_DAY 155.0f
#define FULL_TO_DAY 178.0f
#define LAST_DAY 192.0f
#define NONE_BELOW_C 13.0f
#define ALL_ABOVE_C 18.0f
#define DARK_LUX 0.06f
#define DUSK_LUX 1.5f
#define FEWER_FROM_S (21.5 * 3600)
#define FEW_FROM_S (23.5 * 3600)
#define LATE_SHARE 0.22f
#define MORNING_S (3.0 * 3600)
#define DRY_AIR 0.30f /* relative humidity; by eye, a clear June night here has 0.5 */
#define DAMP_AIR 0.55f
#define DRY_KEEPS 0.4f
#define FULL_MOON_LUX 0.25f
#define FULL_MOON_KEEPS 0.5f
#define CALM_MPS 1.2f /* at the height they fly at */
#define WINDY_MPS 2.8f
#define FLIGHT_HEIGHT_M 1.0f

/* The flash: every 2 s in the west of Japan and 4 s in the east (Ohba; sci. rep. 10, 1533, 2020),
 * faster in the warmth. How much faster and its shape are by eye. */
#define PERIOD_S 2.0f
#define PERIOD_AT_C 21.0f
#define FASTER_PER_C 0.025f
#define UNEVEN 0.035f
#define RISES_FOR_S 0.28f
#define FALLS_FROM_S 0.38f
#define DARK_AFTER_S 1.15f
#define FEMALE_PART 0.18f /* they sit and flash by themselves */
#define FEMALE_SLOWER 1.9f
#define FEMALE_GLOW 0.55f
/* Pulses that hurry the neighbours, the more the nearer they are to their own flash, bring all of
 * them into step (Mirollo and Strogatz 1990). */
#define HURRY 0.010f
#define MOST_SEEN 4.0f
#define SIGHT_CELL_M (FIREFLIES_BOX_M / FIREFLIES_SIGHT_CELLS)

/* The flight; by eye. */
#define SPEED_MPS 0.38f
#define STEERS_PER_S 1.6f
#define TURNS_RAD_PER_SQRT_S 0.9f
#define HOME_PULL_PER_S 0.25f /* m/s for each metre beyond ROAM_M */
#define MOST_PULL_MPS 1.5f    /* against any wind they still fly in */
#define ROAM_M 2.0f
#define CARRIED 0.45f /* the part of the wind that they do not fly against */
#define LOWEST_M 0.35f
#define HIGHEST_M 2.3f
#define BOBS_M 0.22f
#define FLIES_FOR_S 26.0f
#define SITS_FOR_S 14.0f
#define COMES_OUT_PER_S 0.7f
#define LANDS_PER_S 1.8f
#define LANDS_MPS 0.4f /* and no faster than it flies */
#define WALL_ROOM_M 0.15f
#define WALLS_MAX 4

#define RUNS_MPS 2.2f
#define RUN_REACH_M 2.0f
#define KEEPS_OFF_M 1.1f /* of her as she stands: none on her hat */
#define FIRE_REACH_M 3.0f
#define STARTLED_S 2.2f
#define GOES_DARK_PER_S 6.0f
#define DARK_FOR_S 0.8f /* the last part of it: then the light comes back */
#define FLEES_MPS 1.7f

#define WATER_REACH_M 6.0f
#define FIELD_LIKING 0.75f /* of tall grass far from water and trees */

typedef struct { /* the same for all of them in a step */
    float calm, period_s, dt_s;
    float height_factor;
    bool she_runs;
} Evening;

static Evening evening_of(const FirefliesAround *around, float dt_s);
static void find_home(Firefly *fly, const Fireflies *flies, int32_t index,
                      const FirefliesAround *around);
static int32_t square_of(float centre_m, float in_square_m);
static float liking_of(Vec2 at_m, const FirefliesAround *around);
static bool is_near_water_or_wood(Vec2 at_m, const FirefliesAround *around);
static bool is_over_pond(const KoiPond *pond, Vec2 at_m);
static Vec3 grass_tip(Vec2 at_m, const FirefliesAround *around);
static void live(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                 const Evening *evening);
static void startle(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                    const Evening *evening);
static void land_or_take_off(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                             const Evening *evening);
static void fly_on(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                   const Evening *evening);
static void go_round(Firefly *fly, const Colliders *colliders);
static void sit(Firefly *fly, const FirefliesAround *around, float dt_s);
static bool flash_on(Fireflies *flies, Firefly *fly, const Evening *evening);
static float seen_from(const Fireflies *flies, int32_t cell);
static int32_t sight_cell(Vec3 at);
static float glow_after(float s);

void fireflies_init(Fireflies *flies, uint32_t seed) {
    memset(flies, 0, sizeof *flies);
    flies->seed = seed;
    rng_seed(&flies->rng, seed);
}

void fireflies_step(Fireflies *flies, const FirefliesAround *around, float dt_s) {
    flies->share = fireflies_share(around->clock, around->sky, around->air);
    if (flies->share <= 0 && flies->out_count == 0) {
        flies->is_placed = false;
        return;
    }
    const Evening evening = evening_of(around, dt_s);
    float begun[FIREFLIES_SIGHT_CELLS * FIREFLIES_SIGHT_CELLS] = { 0 };
    flies->out_count = 0;
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        Firefly *fly = &flies->fly[i];
        find_home(fly, flies, i, around);
        fly->prev = fly->now;
        fly->prev_glow = fly->glow;
        const bool wants_out = fly->luck < flies->share * fly->liking;
        fly->out += (wants_out ? 1 : -1) * COMES_OUT_PER_S * dt_s;
        fly->out = clampf(fly->out, 0, 1);
        if (fly->out <= 0) {
            fly->glow = 0;
            fly->flies = false;
            continue;
        }
        flies->out_count++;
        live(flies, fly, around, &evening);
        if (flash_on(flies, fly, &evening) && !fly->is_female) {
            begun[sight_cell(fly->now)] += 1;
        }
    }
    flies->is_placed = true;
    memcpy(flies->flashes, begun, sizeof begun);
}

static Evening evening_of(const FirefliesAround *around, float dt_s) {
    const float speed = around->has_her ? vec2_len(around->her_mps) : 0;
    const float warmer = around->air->temp_c - PERIOD_AT_C;
    return (Evening){
        .calm = fireflies_calm(around->wind->mean_mps),
        .period_s = PERIOD_S * clampf(1 - FASTER_PER_C * warmer, 0.8f, 1.4f),
        .dt_s = dt_s,
        .height_factor = wind_height_factor(FLIGHT_HEIGHT_M, WIND_ROUGHNESS_SHORT_GRASS_M),
        .she_runs = speed > RUNS_MPS,
    };
}

float fireflies_share(const SimClock *clock, const SkyLight *sky, const Atmosphere *air) {
    const float day = (float)clock->day_of_year;
    const float season =
        smoothf(FIRST_DAY, FULL_FROM_DAY, day) * (1 - smoothf(FULL_TO_DAY, LAST_DAY, day));
    if (season <= 0 || air->rain_rate_mm_h > 0) { /* none in the rain */
        return 0;
    }
    const float dusk = 1 - smoothf(logf(DARK_LUX), logf(DUSK_LUX), logf(sky->sky_lux + 1e-6f));
    float hour = LATE_SHARE;
    if (clock->day_s > CLOCK_NOON_S) {
        const float late = smoothf((float)FEWER_FROM_S, (float)FEW_FROM_S, (float)clock->day_s);
        hour = lerpf(1, LATE_SHARE, late);
    } else {
        hour *= 1 - smoothf((float)MORNING_S - 3600, (float)MORNING_S, (float)clock->day_s);
    }
    const float moon = clampf(sky->moon_lux * fmaxf(sky->moon_dir.z, 0) / FULL_MOON_LUX, 0, 1);
    const float damp = smoothf(DRY_AIR, DAMP_AIR, atmosphere_relative_humidity(air));
    return season * dusk * hour * smoothf(NONE_BELOW_C, ALL_ABOVE_C, air->temp_c) *
           lerpf(DRY_KEEPS, 1, damp) * lerpf(1, FULL_MOON_KEEPS, moon);
}

float fireflies_calm(Vec2 wind_10m_mps) {
    const float mps =
        vec2_len(wind_10m_mps) * wind_height_factor(FLIGHT_HEIGHT_M, WIND_ROUGHNESS_SHORT_GRASS_M);
    return 1 - smoothf(CALM_MPS, WINDY_MPS, mps);
}

/* The square repeats: of all its homes the one nearest to her. */
static void find_home(Firefly *fly, const Fireflies *flies, int32_t index,
                      const FirefliesAround *around) {
    const Vec2 in_square = { hash_unit(index, 0, flies->seed) * FIREFLIES_BOX_M,
                             hash_unit(index, 1, flies->seed) * FIREFLIES_BOX_M };
    const int32_t ix = square_of(around->centre_m.x, in_square.x);
    const int32_t iy = square_of(around->centre_m.y, in_square.y);
    if (flies->is_placed && ix == fly->home_ix && iy == fly->home_iy) {
        return;
    }
    const uint32_t own = hash2_u32(ix, iy, flies->seed ^ hash_u32((uint32_t)index + 1));
    const uint32_t more = hash_u32(own ^ 0x5bd1u), most = hash_u32(more);
    *fly = (Firefly){ .home_m = { (float)ix * FIREFLIES_BOX_M + in_square.x,
                                  (float)iy * FIREFLIES_BOX_M + in_square.y },
                      .home_ix = ix,
                      .home_iy = iy,
                      .luck = unit_from_u32(own),
                      .is_female = unit_from_u32(hash_u32(most)) < FEMALE_PART,
                      .phase = unit_from_u32(more),
                      .period_s = PERIOD_S,
                      .turn_rad = 2 * PI_F * unit_from_u32(most),
                      .up_m = lerpf(LOWEST_M, HIGHEST_M, unit_from_u32(hash_u32(own ^ 7u))),
                      .left_s = SITS_FOR_S * unit_from_u32(hash_u32(own ^ 9u)) };
    fly->liking = liking_of(fly->home_m, around);
    fly->now = fly->prev = grass_tip(fly->home_m, around);
}

static int32_t square_of(float centre_m, float in_square_m) {
    return floor_to_i32((centre_m - in_square_m) / FIREFLIES_BOX_M + 0.5f);
}

static float liking_of(Vec2 at_m, const FirefliesAround *around) {
    const Grass *grass = around->grass;
    if (!grass->is_sown || at_m.x < 0 || at_m.y < 0 || at_m.x > around->land.terrain->last_x_m ||
        at_m.y > around->land.terrain->last_y_m) {
        return 0;
    }
    if (is_over_pond(around->pond, at_m)) { /* the map of the grass does not know of it */
        return 0;
    }
    const int32_t cell = ground_index_at(grass->grid, at_m);
    const float cover = (float)grass->cover[cell] / UINT8_MAX;
    const float tall_m = (float)grass->length_cm[cell] * GRASS_M_PER_CM;
    const float stand = smoothf(0.2f, 0.6f, cover) * smoothf(0.08f, 0.30f, tall_m);
    return stand * (is_near_water_or_wood(at_m, around) ? 1 : FIELD_LIKING);
}

static bool is_near_water_or_wood(Vec2 at_m, const FirefliesAround *around) {
    const KoiPond *pond = around->pond;
    if (pond->half_m.x > 0 && vec2_len(vec2_sub(at_m, pond->middle_m)) <
                                  fmaxf(pond->half_m.x, pond->half_m.y) + WATER_REACH_M) {
        return true;
    }
    const Biomes *map = around->land.biomes;
    for (int32_t i = 0; i < 9; i++) {
        const float x = at_m.x + (float)(i % 3 - 1) * WATER_REACH_M;
        const float y = at_m.y + (float)(i / 3 - 1) * WATER_REACH_M;
        const Biome there = biomes_at(map, x, y);
        if (there == BIOME_RIVER || there == BIOME_POND || there == BIOME_WETLAND ||
            there == BIOME_BROOK || there == BIOME_FOREST || there == BIOME_BAMBOO) {
            return true;
        }
    }
    return false;
}

static bool is_over_pond(const KoiPond *pond, Vec2 at_m) {
    return pond->half_m.x > 0 && koi_shore(pond, at_m) < 1.05f;
}

/* where a shoot ends as it sways */
static Vec3 grass_tip(Vec2 at_m, const FirefliesAround *around) {
    const Grass *grass = around->grass;
    const float ground_m = terrain_height(around->land.terrain, at_m.x, at_m.y);
    if (!grass->is_sown) {
        return (Vec3){ at_m.x, at_m.y, ground_m };
    }
    const float long_m =
        0.8f * (float)grass->length_cm[ground_index_at(grass->grid, at_m)] * GRASS_M_PER_CM;
    const Vec2 lean = grass_sway_at(grass, ground_cell_of(at_m)).lean_rad;
    const float off = vec2_len(lean), aside_m = sinf(fminf(off, PI_F / 2)) * long_m;
    const Vec2 way = off > 1e-4f ? vec2_scale(lean, aside_m / off) : (Vec2){ 0, 0 };
    return (Vec3){ at_m.x + way.x, at_m.y + way.y,
                   ground_m + long_m * cosf(fminf(off, PI_F / 2)) + 0.01f };
}

static void live(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                 const Evening *evening) {
    startle(flies, fly, around, evening);
    land_or_take_off(flies, fly, around, evening);
    if (fly->flies) {
        fly_on(flies, fly, around, evening);
    } else {
        sit(fly, around, evening->dt_s);
    }
}

static void startle(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                    const Evening *evening) {
    fly->startled_s = fmaxf(fly->startled_s - evening->dt_s, 0);
    if (fly->startled_s > 0) {
        return;
    }
    const Vec2 at = { fly->now.x, fly->now.y };
    Vec2 away = around->fire ? grass_fire_way_off(around->fire, at, FIRE_REACH_M) : (Vec2){ 0, 0 };
    if (vec2_len(away) == 0) {
        const float reach_m = evening->she_runs ? RUN_REACH_M : KEEPS_OFF_M;
        away = vec2_sub(at, around->centre_m);
        if (!around->has_her || vec2_len(away) > reach_m) {
            return;
        }
    }
    fly->startled_s = STARTLED_S * rng_range(&flies->rng, 0.7f, 1.3f);
    fly->flies = true;
    fly->left_s = FLIES_FOR_S;
    fly->turn_rad = atan2f(away.y, away.x) + rng_range(&flies->rng, -0.7f, 0.7f);
    fly->up_m = rng_range(&flies->rng, 1.2f, HIGHEST_M);
    fly->phase = rng_unit(&flies->rng); /* and out of step */
}

static void land_or_take_off(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                             const Evening *evening) {
    fly->left_s -= evening->dt_s;
    if (fly->startled_s > 0 || fly->left_s > 0) {
        return;
    }
    if (fly->flies && is_over_pond(around->pond, (Vec2){ fly->now.x, fly->now.y })) {
        return; /* nothing to sit on yet */
    }
    const bool will_fly = !fly->is_female && rng_unit(&flies->rng) < evening->calm &&
                          (!fly->flies || rng_unit(&flies->rng) < 0.3f);
    if (will_fly && !fly->flies) {
        fly->up_m = rng_range(&flies->rng, LOWEST_M, HIGHEST_M);
    }
    fly->flies = will_fly;
    fly->left_s = (will_fly ? FLIES_FOR_S : SITS_FOR_S) * rng_range(&flies->rng, 0.4f, 1.6f);
}

static void fly_on(Fireflies *flies, Firefly *fly, const FirefliesAround *around,
                   const Evening *evening) {
    const float dt_s = evening->dt_s;
    fly->turn_rad += rng_range(&flies->rng, -1, 1) * TURNS_RAD_PER_SQRT_S * sqrtf(3 * dt_s);
    const float speed = fly->startled_s > 0 ? FLEES_MPS : SPEED_MPS;
    Vec2 wanted = { speed * cosf(fly->turn_rad), speed * sinf(fly->turn_rad) };
    const Vec2 to_home = vec2_sub(fly->home_m, (Vec2){ fly->now.x, fly->now.y });
    const float far = vec2_len(to_home);
    if (far > ROAM_M && fly->startled_s <= 0) {
        const float pull = fminf(HOME_PULL_PER_S * (far - ROAM_M), MOST_PULL_MPS);
        wanted = vec2_add(wanted, vec2_scale(to_home, pull / far));
    }
    const Vec2 wind = wind_at_ref(around->wind, fly->now.x, fly->now.y);
    wanted = vec2_add(wanted, vec2_scale(wind, CARRIED * evening->height_factor));
    const float ground_m = terrain_height(around->land.terrain, fly->now.x, fly->now.y);
    const float bob = BOBS_M * sinf(fly->turn_rad * 1.7f + 6.0f * fly->luck);
    const float climb = clampf(ground_m + fly->up_m + bob - fly->now.z, -0.5f, 0.5f) *
                        (fly->startled_s > 0 ? 2.5f : 0.7f);
    const float part = fminf(STEERS_PER_S * (fly->startled_s > 0 ? 4 : 1) * dt_s, 1);
    fly->mps = vec3_lerp(fly->mps, (Vec3){ wanted.x, wanted.y, climb }, part);
    fly->now = vec3_add(fly->now, vec3_scale(fly->mps, dt_s));
    fly->now.z = fmaxf(fly->now.z, ground_m + 0.05f);
    if (around->colliders) {
        go_round(fly, around->colliders);
    }
}

/* it turns off a wall as it comes near, and is never in it */
static void go_round(Firefly *fly, const Colliders *colliders) {
    ColliderId near[WALLS_MAX];
    const int32_t count = colliders_query_circle(colliders, (Vec2){ fly->now.x, fly->now.y },
                                                 WALL_ROOM_M, near, WALLS_MAX);
    for (int32_t i = 0; i < count; i++) {
        const ShapeGap gap = shape_gap(&colliders_get(colliders, near[i])->shape, fly->now);
        if (gap.gap_m >= WALL_ROOM_M) {
            continue;
        }
        const float against = fminf(vec3_dot(fly->mps, gap.normal), 0);
        fly->mps = vec3_sub(fly->mps, vec3_scale(gap.normal, against));
        fly->now = vec3_sub(fly->now, vec3_scale(gap.normal, fminf(gap.gap_m, 0)));
        if (fabsf(gap.normal.z) < 0.5f) {
            fly->turn_rad = atan2f(gap.normal.y, gap.normal.x) + fly->luck - 0.5f;
        }
    }
}

/* on the tip of the shoot under it, down to which it glides */
static void sit(Firefly *fly, const FirefliesAround *around, float dt_s) {
    const Vec3 to = vec3_sub(grass_tip((Vec2){ fly->now.x, fly->now.y }, around), fly->now);
    fly->mps = (Vec3){ 0, 0, 0 };
    const float most_m = LANDS_MPS * dt_s; /* the tip it sits on may sway faster than that */
    const float moves_m = to.z * fminf(LANDS_PER_S * dt_s, 1);
    fly->now.z += to.z < 0 ? fmaxf(moves_m, -most_m) : moves_m;
}

/* true when a flash begins */
static bool flash_on(Fireflies *flies, Firefly *fly, const Evening *evening) {
    fly->phase += evening->dt_s / fly->period_s;
    if (!fly->is_female) {
        const float seen = fminf(seen_from(flies, sight_cell(fly->now)), MOST_SEEN);
        fly->phase += HURRY * seen * fly->phase;
    }
    const bool begins = fly->phase >= 1;
    if (begins) {
        const float own = 1 + UNEVEN * rng_range(&flies->rng, -1, 1);
        fly->phase = 0; /* also for those that were hurried past it: they are in step from now on */
        fly->period_s = evening->period_s * own * (fly->is_female ? FEMALE_SLOWER : 1);
    }
    const float bright = (fly->is_female ? FEMALE_GLOW : 1) * fly->out;
    const float calm = 1 - smoothf(0, DARK_FOR_S, fly->startled_s);
    const float wanted = bright * calm * glow_after(fly->phase * fly->period_s);
    fly->glow = fmaxf(wanted, fly->glow - GOES_DARK_PER_S * evening->dt_s);
    return begins && fly->startled_s <= 0;
}

static float seen_from(const Fireflies *flies, int32_t cell) {
    const int32_t n = FIREFLIES_SIGHT_CELLS, col = cell % n, row = cell / n;
    float sum = 0;
    for (int32_t i = 0; i < 9; i++) {
        const int32_t x = (col + i % 3 - 1 + n) % n, y = (row + i / 3 - 1 + n) % n;
        sum += flies->flashes[x + y * n];
    }
    return sum;
}

static int32_t sight_cell(Vec3 at) {
    const int32_t n = FIREFLIES_SIGHT_CELLS;
    const int32_t col = floor_to_i32(at.x / SIGHT_CELL_M) % n;
    const int32_t row = floor_to_i32(at.y / SIGHT_CELL_M) % n;
    return (col + n) % n + (row + n) % n * n;
}

static float glow_after(float s) {
    return smoothf(0, RISES_FOR_S, s) * (1 - smoothf(FALLS_FROM_S, DARK_AFTER_S, s));
}

float fireflies_order(const Fireflies *flies) {
    Vec2 sum = { 0, 0 };
    float count = 0;
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        const Firefly *fly = &flies->fly[i];
        if (fly->out > 0 && !fly->is_female) {
            const float turn = 2 * PI_F * fly->phase;
            sum = vec2_add(sum, (Vec2){ cosf(turn), sinf(turn) });
            count += 1;
        }
    }
    return count > 0 ? vec2_len(sum) / count : 0;
}

uint32_t fireflies_hash(const Fireflies *flies) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &flies->rng.state, sizeof flies->rng.state);
    hash = fnv1a_bytes(hash, &flies->seed, sizeof flies->seed);
    if (flies->out_count == 0) {
        return hash;
    }
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        const Firefly *fly = &flies->fly[i];
        const float state[] = { fly->now.x,    fly->now.y,    fly->now.z,  fly->mps.x,
                                fly->mps.y,    fly->mps.z,    fly->out,    fly->phase,
                                fly->period_s, fly->turn_rad, fly->left_s, fly->startled_s,
                                fly->up_m,     fly->glow };
        const int32_t home[] = { fly->home_ix, fly->home_iy, fly->flies };
        hash = fnv1a_bytes(hash, state, sizeof state);
        hash = fnv1a_bytes(hash, home, sizeof home);
    }
    return fnv1a_bytes(hash, flies->flashes, sizeof flies->flashes);
}
