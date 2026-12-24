#include "surf.h"

#include "physics_constants.h"

/* looking for the shore: steps that grow with the way, then halved */
#define FARTHEST_M 700.0f
#define FIRST_LOOK_M 1.5f
#define LOOK_GROWS 1.06f
#define HALVINGS 5
#define WAYS_A_STEP 1
#define JUMPED_M 5.0f /* she was put elsewhere: look all around at once */

/* A grown sea: the significant height is 0.21 U^2 / g (Pierson and Moskowitz 1964) and the peak
 * period 0.73 s for each m/s; both from memory. An open coast has some swell on a calm day
 * too, and near the shore a wave is no higher than the water is deep. */
#define HEIGHT_PER_U2 (0.21f / GRAVITY_MPS2)
#define PERIOD_PER_MPS 0.73f
#define LOWEST_M 0.35f
#define HIGHEST_M 3.0f
#define SHORTEST_S 5.0f
#define LONGEST_S 10.0f
#define PERIOD_VARIES 0.35f
#define HIGHEST_OF_RMS 1.6f

/* What a long straight shore does to an ear BEACH_M from the water. Bolin and Abom (2010) measured
 * airborne surf against wave height; from memory 60 dB at 0.4 m and 78 dB at 2 m, NOT looked up.
 * TASTE: SEA_DB is 6 dB less, and 4 parts in 10 of the range in dB, or a storm would leave the
 * mixer no room. */
#define BEACH_M 10.0f
#define TABLE_HEIGHT_M 0.4f
#define SEA_DB 54.0f
#define DB_PER_TENFOLD_HEIGHT 25.8f
#define RANGE_POWER 0.4f
#define NEAREST_M 4.0f /* a wave breaks before it is at the water's edge */
/* from about here on nobody can tell one wave from another; TASTE */
#define SINGLE_WAVES_M 45.0f

/* one wave: it topples, then the foam runs up and hisses back. TASTE, but for the spectrum: its
 * peak is near 1000 Hz below 1 m of height and at 250 to 400 Hz above (Bolin and Abom, as quoted in
 * Canadian Acoustics). */
#define TOPPLES_S 1.1f
#define FOAM_SHARE 0.3f  /* of the time between two waves, to 1/e */
#define CREST_POWER 4.2f /* of a wave at its loudest over the mean of all the time */
#define FOAM_LOW_HZ 900.0f
#define FOAM_HIGH_HZ 7500.0f
#define FOAM_GRAINS_PER_S 14000.0f
/* The murmur. The ground takes much more on a long way than the air alone: TASTE, the corner is
 * halved with each MURMUR_HALF_M. */
#define MURMUR_LOW_HZ 110.0f
#define MURMUR_HIGH_HZ 1500.0f
#define MURMUR_LOWEST_CORNER_HZ 320.0f
#define MURMUR_HALF_M 130.0f

typedef struct {
    float period_s, height_m;
    float beach_pa; /* rms at BEACH_M from a long straight shore */
} SeaState;

typedef struct {
    float single, single_left, single_right; /* power against that at BEACH_M */
    float murmur_left, murmur_right;
    float murmur_m; /* how far off it is, in the mean over the power */
} Shore;

static void look_for_shore(Surf *surf, const Terrain *terrain, Vec2 from);
static float shore_that_way(const Terrain *terrain, Vec2 from, Vec2 way);
static Vec2 way_of(int32_t index);
static SeaState sea_under(Vec2 wind_mps);
static Shore shore_around(const Surf *surf, const Ears *ears);
static float single_part(float far_m);
static void next_wave(Surf *surf, const Sim *sim, const Ears *ears, const Shore *shore,
                      const SeaState *sea);
static void hear_breaker(const Breaker *wave, const Ears *ears, float mean_pa, const SeaState *sea,
                         SoundBed *out);
static void hear_murmur(const Shore *shore, const SeaState *sea, SoundBed *out);

void surf_init(Surf *surf, uint32_t seed) {
    *surf = (Surf){ 0 };
    rng_seed(&surf->rng, seed);
}

void surf_hear(Surf *surf, const Sim *sim, const Ears *ears, SoundStep *out) {
    if (!isfinite(sim->terrain.sea_level_m)) {
        return;
    }
    look_for_shore(surf, &sim->terrain, (Vec2){ ears->at.x, ears->at.y });
    const SeaState sea = sea_under(sim->wind.mean_mps);
    const Shore shore = shore_around(surf, ears);
    hear_murmur(&shore, &sea, &out->bed[SOUND_BED_SEA]);
    next_wave(surf, sim, ears, &shore, &sea);
    for (int32_t i = 0; i < SURF_BREAKERS; i++) {
        surf->breakers[i].age_s += SIM_DT_S;
        hear_breaker(&surf->breakers[i], ears, sea.beach_pa * sqrtf(shore.single), &sea,
                     &out->bed[SOUND_BED_BREAKER_1 + i]);
    }
}

static void look_for_shore(Surf *surf, const Terrain *terrain, Vec2 from) {
    const bool jumped = vec2_len(vec2_sub(from, surf->seen_from)) > JUMPED_M;
    const int32_t ways = !surf->is_known || jumped ? SURF_WAYS : WAYS_A_STEP;
    for (int32_t i = 0; i < ways; i++) {
        surf->shore_m[surf->next_way] = shore_that_way(terrain, from, way_of(surf->next_way));
        surf->next_way = (surf->next_way + 1) % SURF_WAYS;
    }
    if (ways == SURF_WAYS || surf->next_way == 0) {
        surf->seen_from = from;
    }
    surf->is_known = true;
}

/* where the ground first goes under the sea, or comes out of it when she stands in the water */
static float shore_that_way(const Terrain *terrain, Vec2 from, Vec2 way) {
    const float sea_m = terrain->sea_level_m;
    const bool is_wet = terrain_height(terrain, from.x, from.y) < sea_m;
    float same_m = 0;
    for (float far_m = FIRST_LOOK_M; far_m < FARTHEST_M; far_m = far_m * LOOK_GROWS + 1) {
        const Vec2 at = vec2_add(from, vec2_scale(way, far_m));
        if ((terrain_height(terrain, at.x, at.y) < sea_m) == is_wet) {
            same_m = far_m;
            continue;
        }
        for (int32_t i = 0; i < HALVINGS; i++) {
            const float middle_m = 0.5f * (same_m + far_m);
            const Vec2 there = vec2_add(from, vec2_scale(way, middle_m));
            const bool same = (terrain_height(terrain, there.x, there.y) < sea_m) == is_wet;
            same_m = same ? middle_m : same_m;
            far_m = same ? far_m : middle_m;
        }
        return far_m;
    }
    return INFINITY;
}

static Vec2 way_of(int32_t index) {
    const float turn = TAU_F * (float)index / SURF_WAYS;
    return (Vec2){ cosf(turn), sinf(turn) };
}

static SeaState sea_under(Vec2 wind_mps) {
    const float wind = vec2_len(wind_mps);
    const float height_m = clampf(HEIGHT_PER_U2 * wind * wind, LOWEST_M, HIGHEST_M);
    const float level_db =
        SEA_DB + RANGE_POWER * DB_PER_TENFOLD_HEIGHT * log10f(height_m / TABLE_HEIGHT_M);
    return (SeaState){ .period_s = clampf(PERIOD_PER_MPS * wind, SHORTEST_S, LONGEST_S),
                       .height_m = height_m,
                       .beach_pa = sound_pascals(level_db) };
}

/* Every metre of shore sounds alike and gets weaker with the square of the way. The part of it that
 * one way stands for is as long as the way itself, so each way adds with 1 / r. A straight shore at
 * d adds up to 2 / d. */
static Shore shore_around(const Surf *surf, const Ears *ears) {
    Shore shore = { 0 };
    float murmur = 0;
    for (int32_t i = 0; i < SURF_WAYS; i++) {
        if (!isfinite(surf->shore_m[i])) {
            continue;
        }
        const Vec2 way = way_of(i);
        const float far_m = fmaxf(surf->shore_m[i], NEAREST_M);
        const float power = 0.5f * BEACH_M * (TAU_F / SURF_WAYS) / far_m;
        const float single = power * single_part(far_m);
        const SoundSides sides = ears_sides(ears, (Vec3){ way.x, way.y, 0 });
        shore.single += single;
        shore.murmur_left += (power - single) * sides.left * sides.left;
        shore.murmur_right += (power - single) * sides.right * sides.right;
        shore.murmur_m += (power - single) * far_m;
        murmur += power - single;
    }
    shore.murmur_m = murmur > 0 ? shore.murmur_m / murmur : 0;
    return shore;
}

static float single_part(float far_m) {
    const float part = far_m / SINGLE_WAVES_M;
    return 1 / (1 + part * part * part);
}

static void next_wave(Surf *surf, const Sim *sim, const Ears *ears, const Shore *shore,
                      const SeaState *sea) {
    surf->next_in_s -= SIM_DT_S;
    if (surf->next_in_s > 0 || shore->single <= 0) {
        return;
    }
    surf->next_in_s = sea->period_s * (1 + rng_range(&surf->rng, -PERIOD_VARIES, PERIOD_VARIES));
    /* somewhere along the shore, there most often from where most is heard */
    float left = rng_unit(&surf->rng) * shore->single;
    int32_t way = 0;
    for (int32_t i = 0; i < SURF_WAYS && left >= 0; i++) {
        if (isfinite(surf->shore_m[i])) {
            const float far_m = fmaxf(surf->shore_m[i], NEAREST_M);
            left -= 0.5f * BEACH_M * (TAU_F / SURF_WAYS) / far_m * single_part(far_m);
            way = i;
        }
    }
    const Vec2 there = vec2_scale(way_of(way), surf->shore_m[way]);
    /* the heights of waves are spread as Rayleigh found: the square of one is an exponential */
    const float height = sqrtf(-logf(1 - rng_unit(&surf->rng)));
    surf->breakers[surf->next_breaker] = (Breaker){
        .at = { ears->at.x + there.x, ears->at.y + there.y, sim->terrain.sea_level_m },
        .height = fminf(height, HIGHEST_OF_RMS),
        .lasts_s = sea->period_s,
    };
    surf->next_breaker = (surf->next_breaker + 1) % SURF_BREAKERS;
}

static void hear_breaker(const Breaker *wave, const Ears *ears, float mean_pa, const SeaState *sea,
                         SoundBed *out) {
    if (wave->lasts_s <= 0) {
        return;
    }
    const Vec3 way = vec3_sub(wave->at, ears->at);
    const SoundSides sides = ears_sides(ears, way);
    const float rises = clampf(wave->age_s / TOPPLES_S, 0, 1);
    const float runs_s = fmaxf(wave->age_s - TOPPLES_S, 0);
    const float shape =
        rises * rises * (3 - 2 * rises) * expf(-runs_s / (FOAM_SHARE * wave->lasts_s));
    const float pa = mean_pa * sqrtf(CREST_POWER) * powf(wave->height, RANGE_POWER) * shape;
    const float big = clampf(sea->height_m * wave->height - 0.5f, 0, 1);
    const float foam = clampf(runs_s / wave->lasts_s, 0, 1);
    const float high_hz = lerpf(lerpf(2600, 1500, big), FOAM_HIGH_HZ, foam);
    out->pa = (SoundSides){ pa * sides.left, pa * sides.right };
    out->noise = (SoundNoise){ lerpf(lerpf(350, 110, big), FOAM_LOW_HZ, foam),
                               fminf(high_hz, ears_air_hz(vec3_len(way))),
                               lerpf(SOUND_HZ, FOAM_GRAINS_PER_S, foam) };
    out->unrest = 0.2f;
    out->unrest_hz = 5;
}

static void hear_murmur(const Shore *shore, const SeaState *sea, SoundBed *out) {
    out->pa = (SoundSides){ sea->beach_pa * sqrtf(shore->murmur_left),
                            sea->beach_pa * sqrtf(shore->murmur_right) };
    out->noise = (SoundNoise){ MURMUR_LOW_HZ,
                               fmaxf(MURMUR_HIGH_HZ * exp2f(-shore->murmur_m / MURMUR_HALF_M),
                                     MURMUR_LOWEST_CORNER_HZ),
                               SOUND_HZ };
    out->unrest = 0.25f; /* the waves of a long shore, all at once */
    out->unrest_hz = 0.12f;
}
