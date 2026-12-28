#include "fire_brands.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

/* The air over a fire rises in the middle at 1.1 * (kW)^(1/3) * (m)^(-1/3) m/s (McCaffrey 1979,
 * from memory); brands are taken up anywhere in it, where it is some half as fast. */
#define RISES_MPS 1.1f
#define TAKEN_ALONG 0.5f
#define CELL_KW 40.0f     /* TASTE: a quarter of a square metre of thatch in full flames */
#define COLUMN_WIDENS 0.13f /* so much wider with each metre up */
#define LEAST_UP_M 0.8f

/* The straw. All TASTE, about what is told of thatch fires. */
#define PER_CELL_PER_S 0.06f /* thrown up by a cell in full flames, */
#define PER_S_MOST 14.0f     /* and by a house */
#define FALLS_LEAST_MPS 2.2f
#define FALLS_MOST_MPS 4.6f
#define BURNS_LEAST_S 4.0f
#define BURNS_MOST_S 9.0f
#define TOUCHES 0.35f /* as hot as the flame of an arrow, against its time to light thatch */
#define ROUGH_M 0.3f /* of a village, for the wind over it */

static void throw_up(FireBrands *brands, const RoofFire *roof, int32_t house, uint32_t step,
                     float dt_s);
static float rises_mps(const RoofFires *fires, Vec2 wind_mps, Vec3 at);
static void fly(FireBrand *brand, const RoofFires *fires, const RoofFireAround *around,
                const Terrain *terrain, float dt_s);

void fire_brands_step(FireBrands *brands, RoofFires *fires, const RoofFireAround *around,
                      const Terrain *terrain, float dt_s) {
    brands->fell = false;
    for (int32_t i = 0; i < around->village->house_count && fires->burning > 0; i++) {
        throw_up(brands, &fires->all[i], i, fires->steps + (uint32_t)i * 7919u, dt_s);
    }
    for (int32_t i = 0; i < BRANDS_MAX && brands->thrown > 0; i++) {
        FireBrand *brand = &brands->all[i];
        if (brand->left_s <= 0) {
            continue;
        }
        brand->left_s -= dt_s * (1 + 6 * around->grass->soaked);
        if (brand->lies) {
            roof_fires_touch(fires, around, brand->at, TOUCHES * dt_s);
            continue;
        }
        const float was_m = brand->at.z;
        fly(brand, fires, around, terrain, dt_s);
        const Vec2 at = { brand->at.x, brand->at.y };
        const float roof_m = roof_fires_cover_m(fires, around->village, at);
        if (brand->vel_mps.z < 0 && brand->at.z < roof_m && was_m > roof_m - 1) {
            brand->at.z = roof_m;
            brand->lies = true;
            brands->landed += roof_fires_house_at(around->village, at) != brand->from;
        } else if (brand->at.z < terrain_height(terrain, at.x, at.y)) {
            brands->fell = true;
            brands->fell_at = at;
            brand->left_s = 0;
        }
    }
}

static void throw_up(FireBrands *brands, const RoofFire *roof, int32_t house, uint32_t step,
                     float dt_s) {
    const float per_s = fminf(PER_CELL_PER_S * roof->flames, PER_S_MOST);
    if (hash_unit((int32_t)step, 20, roof->house.seed) >= per_s * dt_s) {
        return;
    }
    /* any cell; one that does not burn throws nothing */
    int32_t cell = -1;
    for (int32_t i = 0; i < 12 && cell < 0; i++) {
        const int32_t col = (int32_t)(hash_unit(i, 21, step) * (float)roof->cols);
        const int32_t row = (int32_t)(hash_unit(i, 22, step) * (float)roof->rows);
        cell = roof->cells[row * ROOF_COLS + col].flames > 0.3f ? row * ROOF_COLS + col : -1;
    }
    if (cell < 0) {
        return;
    }
    Vec3 at = roof_place(&roof->house, roof_cell_middle(roof, cell));
    at.z += LEAST_UP_M;
    const float heavy = hash_unit(1, 23, step);
    const float long_one = 0.5f * (heavy + hash_unit(2, 23, step));
    const float burns_s = lerpf(BURNS_LEAST_S, BURNS_MOST_S, long_one);
    brands->all[brands->thrown++ % BRANDS_MAX] =
        (FireBrand){ .at = at,
                     .vel_mps = { 0, 0, 1 },
                     .from = house,
                     .left_s = burns_s,
                     .falls_mps = lerpf(FALLS_LEAST_MPS, FALLS_MOST_MPS, heavy) };
}

/* the air over whichever fire lifts most there; the wind lays its column over */
static float rises_mps(const RoofFires *fires, Vec2 wind_mps, Vec3 at) {
    float most = 0;
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX; i++) {
        const RoofFire *roof = &fires->all[i];
        const float up_m = at.z - roof->middle_m.z;
        if (roof->flames <= 0 || up_m <= -LEAST_UP_M) {
            continue;
        }
        const float high_m = fmaxf(up_m, LEAST_UP_M);
        const float mps =
            RISES_MPS * TAKEN_ALONG * cbrtf(CELL_KW * roof->flames) / cbrtf(high_m);
        const Vec2 over = vec2_scale(wind_mps, high_m / fmaxf(2 * mps, 1));
        const Vec2 off = { at.x - roof->middle_m.x - over.x, at.y - roof->middle_m.y - over.y };
        const float wide_m = 0.6f * ROOF_CELL_M * sqrtf(roof->flames) + COLUMN_WIDENS * high_m;
        most = fmaxf(most, mps * expf(-vec2_dot(off, off) / (wide_m * wide_m)));
    }
    return most;
}

/* The air drags it along; in still air it comes to falls_mps. */
static void fly(FireBrand *brand, const RoofFires *fires, const RoofFireAround *around,
                const Terrain *terrain, float dt_s) {
    const Vec3 at = brand->at;
    const float up_m = at.z - terrain_height(terrain, at.x, at.y);
    const Vec2 wind = vec2_scale(wind_at_ref(around->wind, at.x, at.y),
                                 wind_height_factor(up_m, ROUGH_M));
    const Vec3 air = { wind.x, wind.y, rises_mps(fires, wind, at) - brand->falls_mps };
    const float yields = fminf(GRAVITY_MPS2 / brand->falls_mps * dt_s, 1);
    brand->vel_mps = vec3_lerp(brand->vel_mps, air, yields);
    brand->at = vec3_add(at, vec3_scale(brand->vel_mps, dt_s));
}

uint32_t fire_brands_hash(uint32_t hash, const FireBrands *brands) {
    return brands->thrown > 0 ? fnv1a_bytes(hash, &brands->thrown, sizeof brands->thrown) : hash;
}
