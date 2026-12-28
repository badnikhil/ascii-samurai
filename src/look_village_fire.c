#include "look_village_fire.h"

#include "look_blow_letters.h"
#include "sim.h"

#define BRAND_SIGNS 14       /* a knot of straw and what it trails */
#define TRAILS_S 0.30f       /* so long ago the last of them was where the brand is now */
#define KNOT_M 0.11f
#define BRAND_LETTER 0.62f   /* of a usual letter */
#define DROPS_OF_LUMP 9
#define LUMP_WIDE_M 0.13f
#define DROPS_LAG_S 0.055f   /* the last drops of a lump come so much later */
#define DROP_LETTER 0.55f

static const char STRAW_SIGNS[] = "*+x%", WATER_SIGNS[] = "o'*.";

typedef struct {
    float half_m, light, kind;
    const char *signs;
} Sign;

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
    const float half_m = 0.5f * BRAND_LETTER * letter_height(look);
    for (int32_t i = 0; i < BRANDS_MAX && brands->thrown > 0; i++) {
        const FireBrand *brand = &brands->all[i];
        if (brand->left_s <= 0) {
            continue;
        }
        const uint32_t seed = hash_u32((uint32_t)i + 77u);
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

static void add_water(LookScene *look, const ThrownWater *water) {
    const float half_m = 0.5f * DROP_LETTER * letter_height(look);
    for (int32_t i = 0; i < WATER_LUMPS_MAX && water->thrown > 0; i++) {
        const WaterLump *lump = &water->all[i];
        for (int32_t k = 0; k < DROPS_OF_LUMP && lump->kg > 0; k++) {
            const float back_s = DROPS_LAG_S * hash_unit(k, 4, (uint32_t)i) + look->back_s;
            Vec3 pos = vec3_sub(lump->at, vec3_scale(lump->vel_mps, back_s));
            pos = vec3_add(pos, vec3_scale(any_way(k, (uint32_t)i), LUMP_WIDE_M));
            add(look, pos, lump->vel_mps, (Sign){ half_m, 1, BLOW_DROP, WATER_SIGNS },
                (uint32_t)(i + k));
        }
    }
}

void look_village_fire(LookScene *look, const Sim *sim) {
    add_brands(look, &sim->fire_brands);
    add_water(look, &sim->thrown_water);
}
