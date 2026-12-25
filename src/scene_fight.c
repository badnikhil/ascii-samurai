/* scene fight: her fight against the three men on a level bank of the river. Nobody plays: it runs
 * by itself, computed as it is seen. */
#include "grass_sow.h"
#include "hash.h"
#include "noise.h"
#include "scene_list.h"

/* 20 cm of rise over the 15 m they need, the water 5.5 m behind her */
#define PLACE_X_M 414.0f
#define PLACE_Y_M 340.0f
#define THEY_COME_FROM_RAD (-0.384f)
#define MIDDLE_AHEAD_M 1.2f /* of the trodden place, from hers */
#define TRODDEN_M 7.5f
#define FRAYS_M 1.8f
#define FRAYS_PER_M 0.7f
#define SHORT_CM 9.0f
/* shares of TRODDEN_M: so far out the earth and the short grass begin to end, and over how much */
#define EARTH_ENDS 0.40f
#define EARTH_FADES 0.35f
#define SHORT_ENDS 0.75f
#define SHORT_FADES 0.45f
#define TUFTS_ON_EARTH 0.10f
#define FRAY_SALT 71
#define TUFT_SALT 73
#define FIGHT_SEED 40 /* without a fault on this ground: 21 of 60 are, by the count */
#define FIGHT_DAY 172
#define FIGHT_HOUR 7.4 /* light from behind them, from the right; by measure */

static void setup(Sim *sim);
static void begin(Sim *sim);
static void tread(Grass *grass);
static void shorten(Grass *grass, int32_t i, float out, float dice);

const SceneDef scene_fight = {
    .name = "fight",
    .summary = "three men come for her at the river; it runs by itself",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = begin,
    .places = { { "the bank", { PLACE_X_M, PLACE_Y_M } } },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, FIGHT_DAY, FIGHT_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, sim_land(sim));
    tread(&sim->grass);
}

static float eased(float x) { /* 0 below 0, 1 above 1 */
    const float s = clampf(x, 0, 1);
    return s * s * (3 - 2 * s);
}

/* People come here for water: the grass is short, and in the middle there is earth. */
static void tread(Grass *grass) {
    const Vec2 middle = { PLACE_X_M + MIDDLE_AHEAD_M * cosf(THEY_COME_FROM_RAD),
                          PLACE_Y_M + MIDDLE_AHEAD_M * sinf(THEY_COME_FROM_RAD) };
    const Vec2 half = { TRODDEN_M + 2 * FRAYS_M, TRODDEN_M + 2 * FRAYS_M };
    const GroundRect rect = ground_prepare_write(
        grass->grid, ground_rect_covering(vec2_sub(middle, half), vec2_add(middle, half)));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const int32_t i = ground_index(grass->grid, ix, iy);
            const Vec2 at = { ((float)ix + 0.5f) * GROUND_CELL_M,
                              ((float)iy + 0.5f) * GROUND_CELL_M };
            const float frays_m =
                FRAYS_M * noise2(at.x * FRAYS_PER_M, at.y * FRAYS_PER_M, FRAY_SALT);
            const float out = (vec2_len(vec2_sub(at, middle)) + frays_m) / TRODDEN_M;
            shorten(grass, i, out, hash_unit(ix, iy, TUFT_SALT));
        }
    }
    grass_fields_changed(grass);
}

/* the cell `out` of the way from the middle to the edge; dice: 0 .. 1 */
static void shorten(Grass *grass, int32_t i, float out, float dice) {
    if (dice > lerpf(TUFTS_ON_EARTH, 1, eased((out - EARTH_ENDS) / EARTH_FADES))) {
        grass_make_bare(grass, i);
        return;
    }
    const float most_cm = lerpf(SHORT_CM, UINT8_MAX, eased((out - SHORT_ENDS) / SHORT_FADES));
    grass->length_cm[i] = (uint8_t)fminf(grass->length_cm[i], most_cm);
    grass->max_length_cm[i] = (uint8_t)fminf(grass->max_length_cm[i], most_cm);
}

static void begin(Sim *sim) {
    sim->hero_has_hat = true;
    const Vec2 way = { cosf(THEY_COME_FROM_RAD), sinf(THEY_COME_FROM_RAD) };
    const Vec3 seat = { PLACE_X_M, PLACE_Y_M, terrain_height(&sim->terrain, PLACE_X_M, PLACE_Y_M) };
    sim_begin_duel(sim, FIGHT_SEED, (Vec2){ PLACE_X_M, PLACE_Y_M }, way);
    sim_seat_hero(sim, seat, duel_opening_heading(way));
    duel_opening_begin(&sim->duel.opening, &sim->sit);
}
