/* The wind's statistics against the theory of the surface layer: mean, intensity, spectrum, and
 * that they are the same wherever in a cell of the grid one stands. */
#include "check.h"

#include <math.h>
#include <stdio.h>

#include "stats.h"
#include "wind_fixture.h"

#define TEN_MINUTES_S 600
#define LOG_LAW_INTENSITY 0.17214 /* 1 / ln(10 / 0.03) */
#define WARM_UP_S 60.0f           /* the first fronts have to reach the probes */

typedef struct {
    Moments along, across;
    Correlation both;
} Gusts;

static void add_probes(const WindField *wind, Gusts *gusts);

/* A 10-minute mean of real wind itself scatters by 2 % at 8 m/s, so several are averaged. */
TEST(time_mean_and_intensity_are_what_was_asked_for) {
    const Vec2 mean_mps = { -6.4f, 4.8f }; /* 8 m/s */
    Gusts gusts = { 0 };
    for (uint32_t seed = 1; seed <= 3; seed++) {
        WindField wind;
        start_held(&wind, seed, mean_mps);
        step_for(&wind, WARM_UP_S, 1);
        for (int32_t second = 0; second < TEN_MINUTES_S; second++) {
            wind_step(&wind, CENTRE_M, HELD, 1);
            add_probes(&wind, &gusts);
        }
    }
    CHECK_REL(moments_mean(&gusts.along), 8.0, 0.03);
    CHECK_NEAR(moments_mean(&gusts.across), 0.0, 0.03 * 8);
    CHECK_REL(sqrt(moments_variance(&gusts.along)) / 8, LOG_LAW_INTENSITY, 0.15);
    CHECK_REL(sqrt(moments_variance(&gusts.across)) / 8, LOG_LAW_INTENSITY * 1.9 / 2.4, 0.15);
    CHECK_NEAR(correlation_r(&gusts.both), 0.0, 0.1); /* they are independent */
}

/* Where in a cell of the grid a point lies must not matter: these are fractions of a cell from a
 * node (east, north). */
#define PLACES 4
static const Vec2 PLACE[PLACES] = { { 0, 0 }, { 0.5f, 0 }, { 0.5f, 0.5f }, { 0.25f, 0.25f } };

static Vec2 wind_at_place(const WindField *wind, int32_t place, int32_t probe) {
    float cells_x = (float)(wind->first_ix + 28 + 12 * probe) + PLACE[place].x;
    float cells_y = (float)(wind->first_iy + 52 - 12 * probe) + PLACE[place].y;
    return wind_at_ref(wind, cells_x * WIND_CELL_M, cells_y * WIND_CELL_M);
}

/* how hard it shakes: a thing with a natural frequency feels the change of the wind */
TEST(wind_shakes_as_hard_everywhere_in_a_cell) {
    double change_squared[PLACES] = { 0 };
    for (uint32_t seed = 1; seed <= 4; seed++) {
        WindField wind;
        Vec2 last[PLACES][3];
        start_held(&wind, seed, (Vec2){ 5.6f, 5.7f });
        for (int32_t step = 0; step < 300; step++) {
            wind_step(&wind, CENTRE_M, HELD, 0.05f);
            for (int32_t i = 0; i < PLACES * 3; i++) {
                Vec2 now = wind_at_place(&wind, i / 3, i % 3), *before = &last[i / 3][i % 3];
                Vec2 change = vec2_sub(now, *before);
                change_squared[i / 3] += step > 0 ? (double)vec2_dot(change, change) : 0;
                *before = now;
            }
        }
    }
    double least = change_squared[0], most = change_squared[0];
    for (int32_t place = 1; place < PLACES; place++) {
        least = fmin(least, change_squared[place]);
        most = fmax(most, change_squared[place]);
    }
    printf("    hardest against softest place in a cell: %.3f\n", sqrt(most / least));
    CHECK(sqrt(most / least) < 1.1);
}

/* Kaimal et al. (1972), f S(f) / u*^2 with n = f z / U, in bands of an octave. Along the wind the
 * fronts put more than that around 0.15 Hz, so only the slope is held to theory there. */
#define SPECTRUM_DT_S 0.2f
#define SPECTRUM_SAMPLES 512
#define SPECTRUM_PIECES 2
#define SPECTRUM_SEEDS 3
#define SPECTRUM_PROBES 3
#define SPECTRUM_BANDS 4       /* 0.1 .. 0.2 .. 0.4 .. 0.8 .. 1.6 Hz */
#define SPECTRUM_FREQUENCIES 8 /* in each band */

typedef struct {
    double along[SPECTRUM_BANDS], across[SPECTRUM_BANDS]; /* f S(f), (m/s)^2 */
} Spectrum;

typedef struct { /* what one probe saw */
    float along[SPECTRUM_SAMPLES], across[SPECTRUM_SAMPLES];
} Series;

static double power_at(const float *series, double hz) {
    double re = 0, im = 0;
    for (int32_t i = 0; i < SPECTRUM_SAMPLES; i++) {
        double window = 0.5 - 0.5 * cos((double)TAU_F * i / SPECTRUM_SAMPLES);
        double angle = (double)TAU_F * hz * i * (double)SPECTRUM_DT_S;
        re += window * (double)series[i] * cos(angle);
        im += window * (double)series[i] * sin(angle);
    }
    double hann_power = 0.375 * SPECTRUM_SAMPLES;
    return 2 * (re * re + im * im) * (double)SPECTRUM_DT_S / hann_power;
}

static void add_spectrum(Spectrum *sum, const Series *series) {
    const double weight =
        1.0 / (SPECTRUM_FREQUENCIES * SPECTRUM_SEEDS * SPECTRUM_PIECES * SPECTRUM_PROBES);
    for (int32_t i = 0; i < SPECTRUM_BANDS * SPECTRUM_FREQUENCIES; i++) {
        double hz = 0.1 * pow(2, (i + 0.5) / SPECTRUM_FREQUENCIES);
        sum->along[i / SPECTRUM_FREQUENCIES] += weight * hz * power_at(series->along, hz);
        sum->across[i / SPECTRUM_FREQUENCIES] += weight * hz * power_at(series->across, hz);
    }
}

/* at 10 m/s, aslant: along the noise's own lattice a probe would see one lane of it */
static void measure_spectra(Spectrum sum[PLACES]) {
    static Series series[PLACES][SPECTRUM_PROBES];
    const Vec2 heading = { 0.6f, 0.8f };
    for (uint32_t seed = 1; seed <= SPECTRUM_SEEDS; seed++) {
        WindField wind;
        start_held(&wind, seed, vec2_scale(heading, 10));
        step_for(&wind, 30, 1);
        for (int32_t i = 0; i < SPECTRUM_PIECES * SPECTRUM_SAMPLES; i++) {
            const int32_t sample = i % SPECTRUM_SAMPLES;
            wind_step(&wind, CENTRE_M, HELD, SPECTRUM_DT_S);
            for (int32_t k = 0; k < PLACES * SPECTRUM_PROBES; k++) {
                int32_t place = k / SPECTRUM_PROBES, probe = k % SPECTRUM_PROBES;
                Vec2 v = wind_at_place(&wind, place, probe);
                Series *seen = &series[place][probe];
                seen->along[sample] = vec2_dot(v, heading) - 10;
                seen->across[sample] = v.y * heading.x - v.x * heading.y;
                if (sample == SPECTRUM_SAMPLES - 1) {
                    add_spectrum(&sum[place], seen);
                }
            }
        }
    }
}

TEST(spectrum_falls_like_real_wind_everywhere_in_a_cell) {
    const double friction_mps = 0.41 * 10 / log(10 / 0.03), u2 = friction_mps * friction_mps;
    Spectrum spectra[PLACES] = { 0 };
    measure_spectra(spectra);
    for (int32_t place = 0; place < PLACES; place++) {
        const Spectrum *s = &spectra[place];
        for (int32_t band = 0; band < SPECTRUM_BANDS; band++) {
            double n = 0.1 * pow(2, band + 0.5); /* n = f z / U, with z = U = 10 */
            CHECK_REL(s->across[band] / u2, 17 * n / pow(1 + 9.5 * n, 5.0 / 3), 0.3);
        }
        /* from the 0.14 Hz band to the 1.13 Hz band: S ~ f^slope, so f S ~ f^(slope + 1) */
        double slope = log(s->along[3] / s->along[0]) / log(8) - 1;
        printf("    place (%.2f, %.2f): slope along the wind %.2f (theory -1.67)\n",
               (double)PLACE[place].x, (double)PLACE[place].y, slope);
        CHECK_NEAR(slope, -5.0 / 3, 0.3);
    }
}

/* nine points 38 m apart, turned to along and across the mean */
static void add_probes(const WindField *wind, Gusts *gusts) {
    Vec2 heading = vec2_norm(wind->mean_mps);
    for (int32_t i = 0; i < 9; i++) {
        float x_m = CENTRE_M.x + 38.3f * (float)(i % 3 - 1),
              y_m = CENTRE_M.y + 38.3f * (float)(i / 3 - 1);
        Vec2 v = wind_at_ref(wind, x_m, y_m);
        float along_mps = vec2_dot(v, heading), across_mps = v.y * heading.x - v.x * heading.y;
        moments_add(&gusts->along, along_mps);
        moments_add(&gusts->across, across_mps);
        correlation_add(&gusts->both, along_mps, across_mps);
    }
}
