#include "banner_fire.h"

/* as in hanging_burn.c */
#define CATCHES_S 1.0f
#define COOLS_S 3.0f
#define WET_STOPS 0.3f
#define BURNS_S 5.0f
/* its lower end, as hanging.c cuts it */
#define HANGS_M 3.3f    /* below the top of the pole */
#define FROM_POLE_M 0.3f /* the middle of its breadth, blown that way */

static bool is_in_flames(const Hanging *banner, const BannerFireAround *around);

void banner_fires_step(BannerFires *fires, const BannerFireAround *around, float dt_s) {
    if (!flames_any(&around->flames)) { /* burning banners count too */
        return;
    }
    const bool is_wet = around->flames.grass->soaked > WET_STOPS;
    fires->burning = 0;
    for (int32_t i = 0; i < around->village->hanging_count; i++) {
        const Hanging *banner = &around->village->hangings[i];
        if (banner->kind != HANGING_BANNER || fires->is_burnt[i]) {
            continue;
        }
        if (fires->left_s[i] <= 0) {
            const bool heats = !is_wet && is_in_flames(banner, around);
            const float warmer_s = heats ? dt_s : -dt_s * CATCHES_S / COOLS_S;
            fires->heat_s[i] = fmaxf(fires->heat_s[i] + warmer_s, 0);
            fires->left_s[i] = fires->heat_s[i] >= CATCHES_S ? BURNS_S : 0;
        } else {
            fires->left_s[i] = is_wet ? 0 : fmaxf(fires->left_s[i] - dt_s, 0);
            fires->heat_s[i] = 0;
            fires->is_burnt[i] = !is_wet && fires->left_s[i] == 0;
        }
        if (fires->left_s[i] > 0) {
            fires->at_m[fires->burning++] = (Vec2){ banner->at.x, banner->at.y };
        }
    }
}

/* where the middle of its breadth hangs over the ground */
static Vec2 cloth_at(const Hanging *banner, Vec2 wind_mps) {
    const Vec2 blown = vec2_scale(vec2_norm(wind_mps), FROM_POLE_M);
    return (Vec2){ banner->at.x + blown.x, banner->at.y + blown.y };
}

void banner_fires_shot(BannerFires *fires, const BannerFireAround *around, Vec3 from, Vec3 to) {
    const Vec2 way = { to.x - from.x, to.y - from.y };
    for (int32_t i = 0; i < around->village->hanging_count; i++) {
        const Hanging *banner = &around->village->hangings[i];
        const Vec2 cloth = cloth_at(banner, around->flames.wind_mps);
        const Vec2 off = { cloth.x - from.x, cloth.y - from.y };
        const float share = clampf(vec2_dot(off, way) / fmaxf(vec2_dot(way, way), 1e-9f), 0, 1);
        const float under_m = banner->at.z + banner->tall_m - lerpf(from.z, to.z, share);
        if (banner->kind == HANGING_BANNER && !fires->is_burnt[i] && fires->left_s[i] <= 0 &&
            vec2_len(vec2_sub(off, vec2_scale(way, share))) < FROM_POLE_M && under_m > 0 &&
            under_m < HANGS_M) {
            fires->left_s[i] = BURNS_S;
            fires->at_m[fires->burning++] = cloth;
        }
    }
}

static bool is_in_flames(const Hanging *banner, const BannerFireAround *around) {
    const Vec2 at = cloth_at(banner, around->flames.wind_mps);
    const Vec3 end = { at.x, at.y,
                       banner->at.z + banner->tall_m - HANGS_M };
    return flames_touch(&around->flames, around->terrain, end);
}
