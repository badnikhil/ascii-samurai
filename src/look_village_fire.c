#include "look_village_fire.h"

#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

#define BRAND_SIGNS 18       /* a knot of straw and what it trails */
#define TRAILS_S 0.42f       /* so long ago the last of them was where the brand is now */
#define KNOT_M 0.11f
#define BRAND_LETTER 1.15f   /* of a usual letter */
#define DROPS_OF_LUMP 20
#define LUMP_WIDE_M 0.19f
#define DROPS_LAG_S 0.075f   /* the last drops of a lump come so much later */
#define DROP_LETTER 0.9f
#define SPLASH_DROPS 10 /* of a lump that comes down */
#define SPLASH_MPS 2.4f
#define SPLASH_S 0.45f
#define PUFFS_OF_LUMP 34
#define PUFF_RISES_MPS 1.6f
#define PUFF_WIDENS_M 0.45f /* so far to every side in the end */
#define PUFF_LETTER 2.3f

static const char STRAW_SIGNS[] = "*+x%", WATER_SIGNS[] = "o'*.",
                  STEAM_SIGNS[] = "%8@(";

typedef struct {
    float half_m, light, kind;
    const char *signs;
} Sign;

/* as letter_height, by how far the thing itself is, not she */
static float letter_at(const LookScene *look, Vec3 at) {
    const float far_m = fmaxf(vec3_len(vec3_sub(look->camera.eye, at)), 1);
    const float lens = fminf(look->camera.half_view / ORBIT_HALF_VIEW, 1);
    return lens * LETTER_M * powf(far_m / LETTER_USUAL_M, LETTER_POWER);
}

/* upright to the eye, along the way it flies */
static void add(LookScene *look, Vec3 pos, Vec3 vel, Sign sign, uint32_t pick) {
    const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
    const bool rests = vec3_len(vel) < 0.1f;
    const Vec3 along = rests ? look->camera.right : vec3_norm(vel);
    add_letter(look, (BlowLetter){
                         .pos = pos,
                         .along = vec3_scale(along, sign.half_m),
                         .over = vec3_scale(vec3_norm(vec3_cross(to_eye, along)), sign.half_m),
                         .light = sign.light,
                         .white = sign.kind,
                         .glyph = sign_of(sign.signs, pick) });
}

static Vec3 any_way(int32_t i, uint32_t seed) {
    return (Vec3){ 2 * hash_unit(i, 1, seed) - 1, 2 * hash_unit(i, 2, seed) - 1,
                   2 * hash_unit(i, 3, seed) - 1 };
}

static void add_brands(LookScene *look, const FireBrands *brands) {
    for (int32_t i = 0; i < BRANDS_MAX && brands->thrown > 0; i++) {
        const FireBrand *brand = &brands->all[i];
        if (brand->left_s <= 0) {
            continue;
        }
        const uint32_t seed = hash_u32((uint32_t)i + 77u);
        const float half_m = 0.5f * BRAND_LETTER * letter_at(look, brand->at);
        const float burns = fminf(brand->left_s / 1.5f, 1);
        const Vec3 vel = brand->lies ? (Vec3){ 0, 0, 0 } : brand->vel_mps;
        for (int32_t k = 0; k < BRAND_SIGNS; k++) {
            const float ago = (float)k / BRAND_SIGNS, back_s = TRAILS_S * ago * ago + look->back_s;
            Vec3 pos = vec3_sub(brand->at, vec3_scale(vel, back_s));
            pos = vec3_add(pos, vec3_scale(any_way(k, seed), KNOT_M * (0.5f + ago)));
            const float light = burns * (1 - 0.75f * ago) * (0.75f + 0.25f * hash_unit(k, i, 5));
            add(look, pos, vel, (Sign){ half_m, light, BLOW_SPARK, STRAW_SIGNS },
                (uint32_t)k + seed);
        }
    }
}

static void add_flying(LookScene *look, const WaterLump *lump, uint32_t own) {
    const float half_m = 0.5f * DROP_LETTER * letter_at(look, lump->at);
    for (int32_t k = 0; k < DROPS_OF_LUMP; k++) {
        const float back_s = DROPS_LAG_S * hash_unit(k, 4, own) + look->back_s;
        const Vec3 aside = vec3_scale(any_way(k, own), LUMP_WIDE_M);
        const Vec3 pos = vec3_add(vec3_sub(lump->at, vec3_scale(lump->vel_mps, back_s)), aside);
        add(look, pos, lump->vel_mps, (Sign){ half_m, 1, BLOW_LIT_DROP, WATER_SIGNS },
            own + (uint32_t)k);
    }
}

/* it bursts on the straw, and where that burns it goes up as steam */
static void add_landed(LookScene *look, const WaterLump *lump, Vec2 wind_mps, uint32_t own) {
    const float t = fmaxf(lump->landed_s - look->back_s, 0), letter_m = letter_at(look, lump->at);
    for (int32_t k = 0; k < SPLASH_DROPS && t < SPLASH_S; k++) {
        Vec3 vel = vec3_scale(any_way(k, own), SPLASH_MPS);
        vel.z = fabsf(vel.z);
        Vec3 pos = vec3_add(lump->at, vec3_scale(vel, t));
        pos.z -= 0.5f * GRAVITY_MPS2 * t * t;
        vel.z -= GRAVITY_MPS2 * t;
        add(look, pos, vel,
            (Sign){ 0.4f * DROP_LETTER * letter_m, 1, BLOW_LIT_DROP, WATER_SIGNS },
            own + (uint32_t)k);
    }
    const int32_t puffs = (int32_t)(PUFFS_OF_LUMP * lump->steams);
    for (int32_t k = 0; k < puffs; k++) {
        const float lives_s = WATER_STEAMS_S * (0.5f + 0.5f * hash_unit(k, 5, own));
        const float age = t / lives_s;
        if (age >= 1) {
            continue;
        }
        const float rises_m = PUFF_RISES_MPS * t * (0.6f + 0.8f * hash_unit(k, 6, own));
        const Vec3 goes = { 0.5f * wind_mps.x * t, 0.5f * wind_mps.y * t, 0.1f + rises_m };
        const Vec3 aside = vec3_scale(any_way(k + SPLASH_DROPS, own),
                                      0.12f + PUFF_WIDENS_M * sqrtf(age));
        const float light = smoothf(0, 0.1f, age) * (1 - age);
        add(look, vec3_add(vec3_add(lump->at, goes), aside), (Vec3){ 0, 0, 0 },
            (Sign){ 0.5f * PUFF_LETTER * letter_m * (0.7f + 0.6f * age), light, BLOW_STEAM,
                    STEAM_SIGNS },
            own + (uint32_t)k);
    }
}

static void add_water(LookScene *look, const ThrownWater *water, Vec2 wind_mps) {
    for (int32_t i = 0; i < WATER_LUMPS_MAX && water->thrown > 0; i++) {
        const WaterLump *lump = &water->all[i];
        if (lump->kg > 0) {
            add_flying(look, lump, (uint32_t)i);
        } else if (lump->landed_s > 0) {
            add_landed(look, lump, wind_mps, (uint32_t)i);
        }
    }
}

void look_village_fire(LookScene *look, const Sim *sim) {
    add_brands(look, &sim->fire_brands);
    add_water(look, &sim->thrown_water, sim->wind.mean_mps);
}
