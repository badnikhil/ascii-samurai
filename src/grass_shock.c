#include "grass_shock.h"

#define PUSH_PER_M \
    9.0f /* rad/s^2 for each m/s: a tuft goes down by 40 degrees where it is strongest */
#define RATE_MAX_RADPS 14.0f

void grass_feel_shock(Grass *grass, const Shock *shock, float dt_s) {
    if (!grass->is_sown || !shock->is_on) {
        return;
    }
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const Vec2 at = { ((float)ix + 0.5f) * GROUND_CELL_M,
                              ((float)iy + 0.5f) * GROUND_CELL_M };
            const Vec2 wind = shock_wind(shock, at);
            const int32_t i = grass_sway_index(grass, (GroundCell){ ix, iy });
            grass->rate_x[i] = clampf(grass->rate_x[i] + PUSH_PER_M * wind.x * dt_s,
                                      -RATE_MAX_RADPS, RATE_MAX_RADPS);
            grass->rate_y[i] = clampf(grass->rate_y[i] + PUSH_PER_M * wind.y * dt_s,
                                      -RATE_MAX_RADPS, RATE_MAX_RADPS);
        }
    }
}
