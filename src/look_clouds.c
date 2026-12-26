#include "look_clouds.h"

#include <math.h>
#include <stdlib.h>

#include "hash.h"

#define CLOUD_HEIGHT_M 1000.0f /* the base of fair-weather cumulus: 500 to 1500 m */
/* the sine of 20 degrees: a lower light would drive the shadows over the land at the pace of our
 * short days, faster than any wind */
#define LOWEST_THROW 0.35f
#define COUNT (CLOUD_TEXELS * CLOUD_TEXELS)
#define SALT 0xc10dU

typedef struct {
    float height;
    int32_t texel;
} Spot;

static float corner_on_map(double drift_m, float from_m, float round_m);
static float heap_at(int32_t x, int32_t y);
static float bumps_at(float x, float y, int32_t cells);
static float eased(float t);
static int by_height(const void *a, const void *b);

LookClouds look_clouds_at(const WindField *wind, float cloud_cover, uint32_t seed, float back_s) {
    const double aloft = (double)wind_height_factor(CLOUD_HEIGHT_M, WIND_ROUGHNESS_TALL_GRASS_M);
    const double x_m = aloft * (wind->drift_x_m - (double)(back_s * wind->mean_mps.x));
    const double y_m = aloft * (wind->drift_y_m - (double)(back_s * wind->mean_mps.y));
    const Vec2 from = { hash_unit(0, 1, seed ^ SALT), hash_unit(1, 0, seed ^ SALT) };
    const Vec2 from_m = vec2_scale(from, CLOUD_ROUND_M);
    return (LookClouds){ .corner_m = { corner_on_map(x_m, from_m.x, CLOUD_ROUND_M),
                                       corner_on_map(y_m, from_m.y, CLOUD_ROUND_M) },
                         .sky_m = { corner_on_map(x_m, from_m.x, CLOUD_SKY_ROUND_M),
                                    corner_on_map(y_m, from_m.y, CLOUD_SKY_ROUND_M) },
                         .mps = vec2_scale(wind->mean_mps, (float)aloft),
                         .share = clampf(cloud_cover, 0, 1) };
}

LookClouds look_clouds_thrown(LookClouds clouds, Vec3 to_light) {
    const float aside = CLOUD_BASE_M / fmaxf(to_light.z, LOWEST_THROW);
    const Vec2 from = clouds.corner_m;
    clouds.corner_m.x = corner_on_map(-(double)(to_light.x * aside), from.x, CLOUD_ROUND_M);
    clouds.corner_m.y = corner_on_map(-(double)(to_light.y * aside), from.y, CLOUD_ROUND_M);
    return clouds;
}

/* what has drifted here lay upwind before */
static float corner_on_map(double drift_m, float from_m, float round_m) {
    const double at_m = fmod((double)from_m - drift_m, (double)round_m);
    return (float)(at_m < 0 ? at_m + (double)round_m : at_m);
}

uint8_t *look_clouds_map(void) {
    uint8_t *map = malloc(COUNT);
    Spot *spots = malloc(COUNT * sizeof *spots);
    if (map && spots) {
        for (int32_t i = 0; i < COUNT; i++) {
            spots[i] = (Spot){ heap_at(i % CLOUD_TEXELS, i / CLOUD_TEXELS), i };
        }
        qsort(spots, COUNT, sizeof *spots, by_height);
        for (int32_t rank = 0; rank < COUNT; rank++) {
            map[spots[rank].texel] = (uint8_t)(rank * 256 / COUNT);
        }
    } else {
        free(map);
        map = NULL;
    }
    free(spots);
    return map;
}

/* bumps of 43 m run together into clouds of 30 to 80 m; finer ones fray their edges */
static float heap_at(int32_t x, int32_t y) {
    const float u = ((float)x + 0.5f) / CLOUD_TEXELS, v = ((float)y + 0.5f) / CLOUD_TEXELS;
    return bumps_at(u, v, 12) + 0.35f * bumps_at(u, v, 25);
}

/* u, v: 0..1 over the map, which holds so many cells to a side and joins its own other edge */
static float bumps_at(float u, float v, int32_t cells) {
    const float x = u * (float)cells, y = v * (float)cells;
    const int32_t ix = (int32_t)x, iy = (int32_t)y;
    const float ease_x = eased(x - (float)ix), ease_y = eased(y - (float)iy);
    const int32_t jx = (ix + 1) % cells, jy = (iy + 1) % cells;
    const uint32_t salt = SALT + (uint32_t)cells;
    const float low = lerpf(hash_unit(ix, iy, salt), hash_unit(jx, iy, salt), ease_x);
    const float high = lerpf(hash_unit(ix, jy, salt), hash_unit(jx, jy, salt), ease_x);
    return lerpf(low, high, ease_y);
}

static float eased(float t) {
    return t * t * (3 - 2 * t);
}

static int by_height(const void *a, const void *b) {
    const Spot *first = a, *second = b;
    if (first->height != second->height) {
        return first->height < second->height ? -1 : 1;
    }
    return first->texel - second->texel;
}
