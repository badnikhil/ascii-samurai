#include "look_wind.h"

#include <math.h>
#include <string.h>

#include "look_scene.h"

#define GUST_CALM_MPS 0.5f
#define GUST_LEAST_WEIGHT 2.0f
#define WAVE_RAD 0.45f /* so far it bends the grass more in a wind of WAVE_MPS */
#define WAVE_MPS 4.0f
#define GUST_ACROSS_M 45.0f /* how far to the sides the lines of the gusts are averaged */

static void collect_gusts(LookScene *look, Vec2 centre_m);
static void move_wave(LookWave *wave, const LookScene *look, const WindField *wind);

void look_wind_collect(LookScene *look, const WindField *wind) {
    look->wind_first_m =
        (Vec2){ (float)wind->first_ix * WIND_CELL_M, (float)wind->first_iy * WIND_CELL_M };
    look->wind_mean_mps = wind->mean_mps;
    for (int32_t iy = 0; iy < WIND_NODES; iy++) {
        float u[WIND_NODES], v[WIND_NODES];
        const WindRow row = { look->wind_first_m.x, look->wind_first_m.y + (float)iy * WIND_CELL_M,
                              WIND_CELL_M, WIND_NODES, 1 };
        wind_row(wind, row, u, v);
        for (int32_t ix = 0; ix < WIND_NODES; ix++) {
            look->wind[ix + iy * WIND_NODES] = (Vec2){ u[ix], v[ix] };
        }
    }
    collect_gusts(look, wind->centre_m);
    move_wave(&look->wave, look, wind);
}

Vec2 look_wind_air_at(const WindField *wind, float back_s) {
    const double again_m = 8 * (double)LOOK_SEED_BOX_M;
    return (Vec2){ (float)fmod(wind->drift_x_m - (double)(back_s * wind->mean_mps.x), again_m),
                   (float)fmod(wind->drift_y_m - (double)(back_s * wind->mean_mps.y), again_m) };
}

static void collect_gusts(LookScene *look, Vec2 centre_m) {
    LookGusts *gusts = &look->gusts;
    const float mean_mps = vec2_len(look->wind_mean_mps);
    memset(gusts, 0, sizeof *gusts);
    if (mean_mps < GUST_CALM_MPS) {
        return;
    }
    const Vec2 to = vec2_scale(look->wind_mean_mps, 1 / mean_mps);
    gusts->heading = to;
    gusts->first_m = vec2_dot(centre_m, to) - LOOK_GUST_BINS / 2.0f * LOOK_GUST_BIN_M;
    float sum[LOOK_GUST_BINS + 1] = { 0 }, weight[LOOK_GUST_BINS + 1] = { 0 };
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        const Vec2 at = { look->wind_first_m.x + (float)(i % WIND_NODES) * WIND_CELL_M - centre_m.x,
                          look->wind_first_m.y + (float)(i / WIND_NODES) * WIND_CELL_M -
                              centre_m.y };
        const float aside = (at.x * to.y - at.y * to.x) / GUST_ACROSS_M;
        const float bin = vec2_dot(at, to) / LOOK_GUST_BIN_M + LOOK_GUST_BINS / 2.0f;
        if (fabsf(aside) >= 1 || bin < 0 || bin >= LOOK_GUST_BINS) {
            continue;
        }
        const float w = (1 - aside * aside) * (1 - aside * aside);
        const float over = vec2_dot(look->wind[i], to) / mean_mps - 1;
        const int32_t b = (int32_t)bin;
        const float part = bin - (float)b; /* shared by two bins, so that nothing jumps */
        sum[b] += w * (1 - part) * over;
        weight[b] += w * (1 - part);
        sum[b + 1] += w * part * over;
        weight[b + 1] += w * part;
    }
    for (int32_t b = 0; b < LOOK_GUST_BINS; b++) {
        gusts->over_mean[b] = sum[b] / (weight[b] + GUST_LEAST_WEIGHT); /* no jump at the ends */
    }
}

/* Only the way since the last picture counts: when the wind turns, the wave turns round her, and
 * nothing jumps. */
static void move_wave(LookWave *wave, const LookScene *look, const WindField *wind) {
    const Vec2 to = look->gusts.heading, her = { look->her.x, look->her.y };
    const Vec2 air = { (float)(wind->drift_x_m - wave->drift_x_m),
                       (float)(wind->drift_y_m - wave->drift_y_m) };
    const Vec2 through = vec2_sub(vec2_sub(her, wave->her_m), air); /* her way in the air */
    const float at_m = wave->at_her_m + vec2_dot(through, to);
    wave->at_her_m = at_m - LOOK_AIR_M * floorf(at_m / LOOK_AIR_M);
    wave->lean_rad = WAVE_RAD * fminf(vec2_len(wind->mean_mps) / WAVE_MPS, 1.5f);
    wave->drift_x_m = wind->drift_x_m;
    wave->drift_y_m = wind->drift_y_m;
    wave->her_m = her;
}
