#include "stars.h"

#include <math.h>

#include "celestial.h"
#include "glyphs.h"
#include "hash.h"
#include "noise.h"
#include "rng.h"
#include "sky_view.h"
#include "sun.h"

/* How many stars are brighter than a magnitude, over the whole sphere; between the rows the
 * logarithm of the count grows evenly. The Bright Star Catalogue has 22, 92, 285, 892, 2847 and
 * 8355 (it thins out at the end). */
typedef struct {
    float magnitude, count;
} CountRow;
static const CountRow COUNTS[] = {
    { -1.5f, 0.5f }, { -0.5f, 2 },   { 0.5f, 8 },
    { 1.5f, 22 },    { 2.5f, 93 },   { 3.5f, 283 },
    { 4.5f, 893 },   { 5.5f, 2822 }, { 6.5f, STARS_NAKED_EYE },
};

/* Stars per area against |sin b|, b the angle from the plane of the Milky Way: 2.4 times as many
 * in the plane as at its poles, fitted to the same catalogue to 0.15 of the mean. */
#define PLANE_CROWDING 1.6f
#define PLANE_CROWDING_WIDTH 0.3f

/* The colours of the same catalogue: the deciles of its B-V index, and black bodies of the
 * temperature that belongs to each (Ballesteros 2012), as sRGB with the brightest channel full. */
#define DECILES 11
static const Rgb WHITE = { 255, 255, 255 };
static const Rgb DECILE_COLOURS[DECILES] = {
    { 181, 201, 255 }, { 195, 211, 255 }, { 205, 217, 255 }, { 216, 225, 255 },
    { 235, 237, 255 }, { 255, 248, 251 }, { 255, 231, 209 }, { 255, 225, 194 },
    { 255, 219, 181 }, { 255, 208, 155 }, { 255, 199, 137 },
};
/* the eye sees colour only in the brighter ones: all of it at 1, none from 4.5 on */
#define FULL_TINT_MAGNITUDE 1.0f
#define NO_TINT_MAGNITUDE 4.5f

/* galactic to equatorial axes, J2000 (Hipparcos catalogue, vol. 1, eq. 1.5.11) */
static const float GALACTIC[3][3] = { { -0.0548756f, 0.4941094f, -0.8676661f },
                                      { -0.8734371f, -0.4448296f, -0.1980764f },
                                      { -0.4838350f, 0.7469822f, 0.4559838f } };

/* The Milky Way: light of stars too faint to be seen singly, shown as specks at the edge of sight,
 * so the band is there on moonless nights only. Widths by eye, on stills. */
#define SPECK_BRIGHTEST 5.2f
#define SPECK_FAINTEST 6.3f
#define BAND_WIDTH_RAD 0.11f
#define BAND_REACH_RAD 0.45f
/* A speck has a square of this size to itself, one or two cells of the screen: where more stars
 * crowd together than the cells there can hold, some would blink. */
#define BAND_ROOM_RAD 0.018f
#define BAND_ROOMS_ALONG 350 /* enough for the whole band */
#define BAND_ROOMS_ACROSS 51
#define BAND_CLOUDS_PER_RAD 5.0f
#define BAND_CLOUD_OCTAVES 3
#define BAND_CLOUD_THRESHOLD 0.44f
#define BAND_CLOUD_CONTRAST 6.0f
#define BAND_DARK_LANE 0.2f   /* of the density of its clouds, between them */
#define BAND_CENTRE_GAIN 1.0f /* this much denser towards the centre of the galaxy */
static const Rgb SPECK_COLOUR = { 176, 186, 214 };

/* limiting magnitude overhead against the brightness of the sky, as the maker of the Sky Quality
 * Meter converts it (Unihedron, after Schaefer 1990); an even sky of L cd/m2 has 12.58 - 2.5
 * log10(L) magnitudes per square arcsecond and gives pi L lux */
#define SKY_MAGNITUDE_ZERO 12.58f
#define LIMIT_IN_PERFECT_DARK 7.93f
#define LIMIT_FALL_TERM 4.316f
#define CLOUDS_LET_THROUGH 1e-6f /* at least, so that the loss has a size; no star is left */

/* Loss of light on the way through more air than overhead, per air mass. The air mass of Rozenberg
 * (1966), 1 / (s + 0.025 exp(-11 s)), needs only the sine s of the altitude: 1 overhead, 40 on the
 * horizon. PERF: the exponential as the start of its series, 1 % off at most, keeps calls out of
 * the loop. */
#define EXTINCTION_MAG_PER_AIR_MASS 0.2f
#define AIR_MASS_HORIZON_TERM 0.025f
#define AIR_MASS_SERIES_1 11.0f
#define AIR_MASS_SERIES_2 60.5f

/* Twinkling grows as the air mass to the power 1.75 (Young 1967), here 2, and stops growing. */
#define TWINKLE_OVERHEAD_MAG 0.04f
#define TWINKLE_MAX_MAG 0.5f
#define TWINKLE_HZ 4.0f
#define TWINKLE_BEATS 64 /* neighbours in the arrays start this many ways out of step */

/* On the screen a star this many magnitudes above the limit has half of its full brightness. */
#define HALF_BRIGHTNESS_MAG 2.2f
#define FULL_BRIGHTNESS_GAIN 1.3f

/* Meteors: one in each span of this length, at a time of its own, falling for 0.3 to 0.8 s over 15
 * to 30 degrees. An ordinary dark night has about 6 an hour, a rich one in August 20 and more. */
#define METEOR_EVERY_S 180.0
#define METEOR_MIN_S 0.3f
#define METEOR_MAX_S 0.8f
#define METEOR_MIN_RAD 0.26f
#define METEOR_MAX_RAD 0.52f
#define METEOR_TAIL 0.4f /* of its path, behind the head */
#define METEOR_MAGNITUDE 1.0f
#define METEOR_START_LOW_RAD 0.6f /* where it lights up: this high to so high, */
#define METEOR_START_HIGH_RAD 1.1f
#define METEOR_START_SIDE_RAD 0.9f /* and this far either side of north */
/* It falls at up to this angle from straight down; from 0.8 on, some would climb on the screen. */
#define METEOR_LEAN_RAD 0.7f

#define METEOR_DEPTH_M 1e5f
#define STAR_DEPTH_M 1e9f
#define BLOCK 256 /* stars worked on at once */

typedef struct { /* rows of the turn from the axes of Stars to x east, y north, z up */
    float east[3], north[3], up[3];
} SkyTurn;
typedef struct { /* of the arrays of Stars; end is not in it */
    int32_t begin, end;
} StarRange;
typedef struct { /* what the drawing of every star of a frame needs */
    SkyTurn turn;
    SkyFrame sky;
    float limiting_magnitude;
    uint32_t twinkle_keys[3];   /* what the values of this tick and the next two are hashed with */
    float twinkle_part;         /* 0..1, of the way to the next tick */
    float edge_right, edge_top; /* of the screen, as x / (1 + y) and z / (1 + y) */
} StarFrame;
typedef struct { /* the stars of a block that stand on the screen, packed to the front */
    int32_t count;
    int32_t star[BLOCK + 1]; /* one more: the packing writes before it knows whether to keep */
    float x[BLOCK + 1], y[BLOCK + 1], z[BLOCK + 1];
    float magnitude[BLOCK + 1]; /* above the air */
    float brightness[BLOCK + 1];
} Sighted;

typedef struct {
    Vec3 from, to; /* where its path begins and ends */
    float head; /* how far along the path it is: 0 to 1; its tail follows until 1 + METEOR_TAIL */
} Meteor;

static void add_naked_eye_stars(Stars *stars, Rng *rng);
static void add_specks(Stars *stars, Rng *rng, uint32_t cloud_seed);
static float nth_magnitude(float brighter_stars);
static Vec3 crowded_direction(Rng *rng);
static Vec2 band_place(Rng *rng, uint32_t cloud_seed);
static Vec3 equatorial_of_galactic(float longitude_rad, float sin_latitude);
static void store(Stars *stars, int32_t i, Vec3 toward, Cell look);
static char glyph_of(float magnitude);
static Rgb star_colour(float magnitude, float decile);
static SkyTurn sky_turn_at(double sidereal_angle_rad);
static StarFrame star_frame_of(StarTime time, const ViewFrame *frame);
static void draw_stars(const Stars *stars, const StarFrame *f, StarRange range, Grid *sky);
static inline float edge_fade(const StarFrame *f, ScreenPos at);
static void sight_block(const Stars *stars, const StarFrame *f, StarRange block, Sighted *out);
static void light_block(const StarFrame *f, Sighted *seen);
static inline float brightness_above(float magnitudes);
static void draw_meteor(const Stars *stars, const StarFrame *f, double real_s, Grid *sky);
static Meteor meteor_at(const Stars *stars, double real_s);
static Vec3 at_altitude_azimuth(float altitude_rad, float azimuth_rad);

void stars_init(Stars *stars, uint32_t seed) {
    Rng rng;
    rng_seed(&rng, rng_stream_seed(seed, RNG_STREAM_STARS));
    stars->seed = rng_u32(&rng);
    const uint32_t cloud_seed = rng_u32(&rng);
    add_naked_eye_stars(stars, &rng);
    add_specks(stars, &rng, cloud_seed);
}

StarTime star_time_at(const SimClock *clock, const SkyLight *light) {
    const double longitude = sun_ecliptic_longitude_rad(clock->day_of_year, clock->day_s);
    return (StarTime){ celestial_sidereal_angle_rad(clock_calendar_day(clock), longitude),
                       (double)clock->step / SIM_HZ,
                       stars_limiting_magnitude(light->sky_lux) +
                           2.5f * log10f(fmaxf(sky_light_disc_seen(light), CLOUDS_LET_THROUGH)) };
}

float stars_limiting_magnitude(float sky_lux) {
    const float sky_magnitude = SKY_MAGNITUDE_ZERO - 2.5f * log10f(sky_lux / PI_F);
    return LIMIT_IN_PERFECT_DARK - 5 * log10f(powf(10, LIMIT_FALL_TERM - sky_magnitude / 5) + 1);
}

void stars_draw_side(const Stars *stars, StarTime time, const ViewFrame *frame, ViewOut *out) {
    time.real_s += (double)(frame->alpha * SIM_DT_S);
    const StarFrame f = star_frame_of(time, frame);
    draw_stars(stars, &f, (StarRange){ 0, STARS_NAKED_EYE }, &out->sky);
    draw_stars(stars, &f, (StarRange){ STARS_NAKED_EYE, STARS_TOTAL }, &out->sky);
    draw_meteor(stars, &f, time.real_s, &out->sky);
}

/* the i-th brightest star has the magnitude at which the table counts i and a half */
static void add_naked_eye_stars(Stars *stars, Rng *rng) {
    for (int32_t i = 0; i < STARS_NAKED_EYE; i++) {
        const float magnitude = nth_magnitude((float)i + 0.5f);
        const Rgb colour = star_colour(magnitude, rng_range(rng, 0, DECILES - 1));
        stars->magnitude[i] = magnitude;
        store(stars, i, crowded_direction(rng), cell_of(glyph_of(magnitude), colour));
    }
}

static void add_specks(Stars *stars, Rng *rng, uint32_t cloud_seed) {
    bool taken[BAND_ROOMS_ALONG][BAND_ROOMS_ACROSS] = { { false } };
    for (int32_t i = STARS_NAKED_EYE; i < STARS_TOTAL;) {
        const Vec2 at = band_place(rng, cloud_seed);
        bool *room = &taken[(int32_t)((at.x + PI_F) / BAND_ROOM_RAD)]
                           [(int32_t)((at.y + BAND_REACH_RAD) / BAND_ROOM_RAD)];
        if (*room) {
            continue;
        }
        *room = true;
        const float along = (float)(i - STARS_NAKED_EYE) / STARS_SPECKS;
        stars->magnitude[i] = lerpf(SPECK_BRIGHTEST, SPECK_FAINTEST, along);
        store(stars, i, equatorial_of_galactic(at.x, sinf(at.y)), cell_of('.', SPECK_COLOUR));
        i++;
    }
}

static float nth_magnitude(float brighter_stars) {
    const CountRow *above = &COUNTS[1];
    while (above->count < brighter_stars) {
        above++;
    }
    const CountRow *below = above - 1;
    const float t = logf(brighter_stars / below->count) / logf(above->count / below->count);
    return lerpf(below->magnitude, above->magnitude, t);
}

static Vec3 crowded_direction(Rng *rng) {
    float sin_latitude, density;
    do {
        sin_latitude = rng_range(rng, -1, 1);
        density = 1 + PLANE_CROWDING * expf(-fabsf(sin_latitude) / PLANE_CROWDING_WIDTH);
    } while (rng_range(rng, 0, 1 + PLANE_CROWDING) > density);
    return equatorial_of_galactic(rng_range(rng, -PI_F, PI_F), sin_latitude);
}

/* galactic longitude and latitude, radians */
static Vec2 band_place(Rng *rng, uint32_t cloud_seed) {
    for (;;) {
        const float longitude = rng_range(rng, -PI_F, PI_F);
        const float latitude = rng_range(rng, -BAND_REACH_RAD, BAND_REACH_RAD);
        const float off = latitude / BAND_WIDTH_RAD;
        const float centre = 1 + BAND_CENTRE_GAIN * 0.5f * (1 + cosf(longitude));
        const float smooth = expf(-0.5f * off * off) * centre / (1 + BAND_CENTRE_GAIN);
        const float keep = rng_unit(rng);
        if (keep >= smooth) {
            continue; /* before the clouds, which take the time */
        }
        const float cloud = fbm2(longitude * BAND_CLOUDS_PER_RAD, latitude * BAND_CLOUDS_PER_RAD,
                                 cloud_seed, BAND_CLOUD_OCTAVES);
        const float dense = clampf((cloud - BAND_CLOUD_THRESHOLD) * BAND_CLOUD_CONTRAST, 0, 1);
        if (keep < smooth * lerpf(BAND_DARK_LANE, 1, dense)) {
            return (Vec2){ longitude, latitude };
        }
    }
}

static Vec3 equatorial_of_galactic(float longitude_rad, float sin_latitude) {
    const float cos_latitude = sqrtf(1 - sin_latitude * sin_latitude);
    const float g[3] = { cos_latitude * cosf(longitude_rad), cos_latitude * sinf(longitude_rad),
                         sin_latitude };
    float axis[3];
    for (int32_t i = 0; i < 3; i++) {
        axis[i] = GALACTIC[i][0] * g[0] + GALACTIC[i][1] * g[1] + GALACTIC[i][2] * g[2];
    }
    return (Vec3){ axis[0], axis[1], axis[2] };
}

static void store(Stars *stars, int32_t i, Vec3 toward, Cell look) {
    stars->x[i] = toward.x;
    stars->y[i] = toward.y;
    stars->z[i] = toward.z;
    stars->look[i] = look;
}

/* its own for good: a glyph that changed as the star dims or drifts would flicker */
static char glyph_of(float magnitude) {
    if (magnitude < 1.5f) {
        return '*';
    }
    return magnitude < 3.0f ? '+' : '.';
}

static Rgb star_colour(float magnitude, float decile) {
    const int32_t below = decile < DECILES - 1 ? (int32_t)decile : DECILES - 2;
    const Rgb a = DECILE_COLOURS[below], b = DECILE_COLOURS[below + 1];
    const float t = decile - (float)below;
    const float tint =
        clampf((NO_TINT_MAGNITUDE - magnitude) / (NO_TINT_MAGNITUDE - FULL_TINT_MAGNITUDE), 0, 1);
    return (Rgb){ (uint8_t)lerpf(WHITE.r, lerpf(a.r, b.r, t), tint),
                  (uint8_t)lerpf(WHITE.g, lerpf(a.g, b.g, t), tint),
                  (uint8_t)lerpf(WHITE.b, lerpf(a.b, b.b, t), tint) };
}

/* celestial_direction written as a matrix: the same turn for every star */
static SkyTurn sky_turn_at(double sidereal_angle_rad) {
    const float sin_turn = (float)sin(sidereal_angle_rad),
                cos_turn = (float)cos(sidereal_angle_rad);
    const float sin_site = (float)sin(SITE_LATITUDE_RAD), cos_site = (float)cos(SITE_LATITUDE_RAD);
    return (SkyTurn){ { -sin_turn, cos_turn, 0 },
                      { -sin_site * cos_turn, -sin_site * sin_turn, cos_site },
                      { cos_site * cos_turn, cos_site * sin_turn, sin_site } };
}

static StarFrame star_frame_of(StarTime time, const ViewFrame *frame) {
    const double ticks = time.real_s * (double)TWINKLE_HZ, tick = floor(ticks);
    StarFrame f = { .turn = sky_turn_at(time.sidereal_angle_rad),
                    .sky = sky_frame_of(frame),
                    .limiting_magnitude = time.limiting_magnitude,
                    .twinkle_part = (float)(ticks - tick) };
    for (int32_t i = 0; i < 3; i++) {
        f.twinkle_keys[i] = hash_u32((uint32_t)tick + (uint32_t)i);
    }
    f.edge_right = ((float)frame->cols - f.sky.col) / f.sky.cols_per_unit;
    f.edge_top = f.sky.row * CELL_ASPECT / f.sky.cols_per_unit;
    return f;
}

/* brightest first, so it ends at the first block too faint for the best place in the sky */
static void draw_stars(const Stars *stars, const StarFrame *f, StarRange range, Grid *sky) {
    Sighted seen;
    for (int32_t begin = range.begin; begin < range.end; begin += BLOCK) {
        const int32_t end = begin + BLOCK < range.end ? begin + BLOCK : range.end;
        if (stars->magnitude[begin] > f->limiting_magnitude + TWINKLE_OVERHEAD_MAG) {
            return;
        }
        sight_block(stars, f, (StarRange){ begin, end }, &seen);
        light_block(f, &seen);
        for (int32_t i = 0; i < seen.count; i++) {
            if (seen.brightness[i] > 0) {
                const Vec3 toward = { seen.x[i], seen.y[i], seen.z[i] };
                const ScreenPos at = sky_project(f->sky, toward, STAR_DEPTH_M);
                const float shown = seen.brightness[i] * edge_fade(f, at);
                const Cell look = stars->look[seen.star[i]];
                const Rgb colour = rgb_scaled((Rgb){ look.r, look.g, look.b }, shown);
                sky_put(sky, at, cell_glyph(look.glyph, colour));
            }
        }
    }
}

/* A star fades over the last cell before the edge of the screen: whole glyphs come and go there,
 * and a bright one would pop. */
static inline float edge_fade(const StarFrame *f, ScreenPos at) {
    const float from_side = f->sky.col - fabsf(at.col - f->sky.col);
    const float nearest = from_side < at.row ? from_side : at.row;
    return clampf(nearest, 0, 1);
}

/* PERF: turns a block and keeps the quarter on the screen without a branch or a division, then only
 * those are lit: 90 us for the whole sky against 190 us star by star (make bench, 2026-12-23). */
static void sight_block(const Stars *stars, const StarFrame *f, StarRange block, Sighted *out) {
    const float *restrict x = stars->x + block.begin, *restrict y = stars->y + block.begin;
    const float *restrict z = stars->z + block.begin;
    const float *magnitude = stars->magnitude + block.begin;
    const int32_t count = block.end - block.begin;
    const float *east = f->turn.east, *north = f->turn.north, *up = f->turn.up;
    float ex[BLOCK], ny[BLOCK], uz[BLOCK];
    for (int32_t i = 0; i < count; i++) {
        ex[i] = east[0] * x[i] + east[1] * y[i] + east[2] * z[i];
        ny[i] = north[0] * x[i] + north[1] * y[i] + north[2] * z[i];
        uz[i] = up[0] * x[i] + up[1] * y[i] + up[2] * z[i];
    }
    int32_t kept = 0;
    for (int32_t i = 0; i < count; i++) {
        out->star[kept] = block.begin + i;
        out->x[kept] = ex[i];
        out->y[kept] = ny[i];
        out->z[kept] = uz[i];
        out->magnitude[kept] = magnitude[i];
        kept += (uz[i] > 0) & (uz[i] < (1 + ny[i]) * f->edge_top) &
                (fabsf(ex[i]) < (1 + ny[i]) * f->edge_right);
    }
    out->count = kept;
}

/* How bright each looks through its air. The twinkle runs smoothly from one hashed value to the
 * next, TWINKLE_HZ of them a second. PERF: no branch and no call, so that four are done at once. */
static void light_block(const StarFrame *f, Sighted *seen) {
    for (int32_t i = 0; i < seen->count; i++) {
        const int32_t star = seen->star[i];
        const float up = seen->z[i];
        const float series = 1 + up * (AIR_MASS_SERIES_1 + up * AIR_MASS_SERIES_2);
        const float mass = 1 / (up + AIR_MASS_HORIZON_TERM / series);
        const float beat = f->twinkle_part + (float)(star % TWINKLE_BEATS) / TWINKLE_BEATS;
        const int32_t next = beat >= 1;
        const uint32_t from = next ? f->twinkle_keys[1] : f->twinkle_keys[0];
        const uint32_t to = next ? f->twinkle_keys[2] : f->twinkle_keys[1];
        const float swing =
            lerpf(unit_from_u32(hash_u32((uint32_t)star ^ from)),
                  unit_from_u32(hash_u32((uint32_t)star ^ to)), noise_fade(beat - (float)next));
        const float wanted = TWINKLE_OVERHEAD_MAG * mass * mass;
        const float reach = wanted < TWINKLE_MAX_MAG ? wanted : TWINKLE_MAX_MAG;
        const float magnitude =
            seen->magnitude[i] + reach * (2 * swing - 1) + EXTINCTION_MAG_PER_AIR_MASS * (mass - 1);
        seen->brightness[i] = brightness_above(f->limiting_magnitude - magnitude);
    }
}

/* 0 at the limit of sight, 1 from seven magnitudes above it */
static inline float brightness_above(float magnitudes) {
    const float above = magnitudes > 0 ? magnitudes : 0;
    const float brightness = FULL_BRIGHTNESS_GAIN * above / (above + HALF_BRIGHTNESS_MAG);
    return brightness < 1 ? brightness : 1;
}

/* A line of glyphs, one per cell, from the head back along the path, fading towards the tail. */
static void draw_meteor(const Stars *stars, const StarFrame *f, double real_s, Grid *sky) {
    const Meteor meteor = meteor_at(stars, real_s);
    const float above_limit = f->limiting_magnitude - METEOR_MAGNITUDE;
    if (meteor.head <= 0 || meteor.head >= 1 + METEOR_TAIL || above_limit <= 0) {
        return;
    }
    const ScreenPos from = sky_project(f->sky, meteor.from, METEOR_DEPTH_M);
    const ScreenPos to = sky_project(f->sky, meteor.to, METEOR_DEPTH_M);
    const float cols = to.col - from.col, rows = to.row - from.row;
    const float step = 1 / fmaxf(fabsf(cols), fabsf(rows));
    for (float back = 0; back < METEOR_TAIL; back += step) {
        const float along = meteor.head - back;
        if (along < 0 || along > 1) {
            continue;
        }
        const float glow = brightness_above(above_limit) * (1 - back / METEOR_TAIL);
        const ScreenPos at = { from.col + along * cols, from.row + along * rows, METEOR_DEPTH_M };
        sky_put(sky, at, cell_of(glyph_direction(cols, rows), rgb_scaled(WHITE, glow)));
    }
}

/* Everything about it is hashed from the number of its span, so nothing has to be remembered. */
static Meteor meteor_at(const Stars *stars, double real_s) {
    const double span = floor(real_s / METEOR_EVERY_S);
    const float into_span_s = (float)(real_s - span * METEOR_EVERY_S);
    float chance[6];
    for (int32_t i = 0; i < 6; i++) {
        chance[i] = hash_unit((int32_t)span, i, stars->seed);
    }
    const float begins_s = chance[0] * ((float)METEOR_EVERY_S - 2 * METEOR_MAX_S);
    const float lasts_s = lerpf(METEOR_MIN_S, METEOR_MAX_S, chance[1]);
    const float altitude = lerpf(METEOR_START_LOW_RAD, METEOR_START_HIGH_RAD, chance[2]);
    const float azimuth = lerpf(-METEOR_START_SIDE_RAD, METEOR_START_SIDE_RAD, chance[3]);
    const float length = lerpf(METEOR_MIN_RAD, METEOR_MAX_RAD, chance[4]);
    const float lean = lerpf(-METEOR_LEAN_RAD, METEOR_LEAN_RAD, chance[5]);
    const float down = length * cosf(lean), aside = length * sinf(lean) / cosf(altitude);
    return (Meteor){ at_altitude_azimuth(altitude, azimuth),
                     at_altitude_azimuth(altitude - down, azimuth + aside),
                     (into_span_s - begins_s) / lasts_s };
}

static Vec3 at_altitude_azimuth(float altitude_rad, float azimuth_rad) {
    const float level = cosf(altitude_rad);
    return (Vec3){ level * sinf(azimuth_rad), level * cosf(azimuth_rad), sinf(altitude_rad) };
}
