#include "grass_place.h"

#include "hash.h"
#include "noise.h"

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

static void shorten(Grass *grass, int32_t i, float out, float dice);

static float eased(float x) { /* 0 below 0, 1 above 1 */
    const float s = clampf(x, 0, 1);
    return s * s * (3 - 2 * s);
}

/* People come here for water: the grass is short, and in the middle there is earth. */
void grass_tread_place(Grass *grass, Vec2 middle) {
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
