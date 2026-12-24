#include "look_life.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "sim.h"

#define GLOWS 0.02f /* less than this is not seen */
#define LIGHT_REACH_M 1.5f
#define LIGHT_NEAR_M2 0.09f /* so that a tip of grass beside it is not white */
#define LEAF_UP_M 0.25f     /* what is lit stands so high */

static void collect_koi(LookLife *life, const Koi *koi, Vec3 origin, float alpha);
static void collect_rings(LookLife *life, const Koi *koi, Vec3 origin);
static void collect_flies(LookLife *life, const Sim *sim, Vec3 origin, float alpha);
static void add_light(LookLife *life, Vec4 fly, float ground_m);

void look_life_collect(LookLife *life, const Sim *sim, Vec3 origin, float alpha) {
    collect_koi(life, &sim->koi, origin, alpha);
    collect_rings(life, &sim->koi, origin);
    collect_flies(life, sim, origin, alpha);
}

/* the first ones are as different as they can be, so that every pond has all the colours */
KoiVariety koi_variety(const Koi *koi, int32_t index) {
    static const KoiVariety FIRST[KOI_MAX] = { KOI_KOHAKU, KOI_OGON,   KOI_SANKE,
                                               KOI_SHOWA,  KOI_KOHAKU, KOI_UTSURI,
                                               KOI_KOHAKU, KOI_OGON,   KOI_SANKE };
    (void)koi;
    return FIRST[index];
}

static void collect_koi(LookLife *life, const Koi *koi, Vec3 origin, float alpha) {
    life->koi_count = koi->count;
    for (int32_t i = 0; i < koi->count; i++) {
        const KoiFish *fish = &koi->fish[i];
        const KoiPose pose = koi_pose_at(fish, alpha);
        const LookKoi one = {
            { pose.at_m.x - origin.x, pose.at_m.y - origin.y, -pose.under_m, pose.heading_rad },
            { fish->length_m, pose.bend_rad, pose.beat_rad, pose.beat_share },
            { (float)koi_variety(koi, i), unit_from_u32(hash_u32(fish->looks ^ 0x6b6f69u)), 0, 0 }
        };
        int32_t to = i;
        while (to > 0 && life->koi[to - 1].at.z > one.at.z) {
            life->koi[to] = life->koi[to - 1];
            to--;
        }
        life->koi[to] = one;
    }
}

static void collect_rings(LookLife *life, const Koi *koi, Vec3 origin) {
    life->ring_count = 0;
    for (int32_t i = 0; i < KOI_RINGS && koi->count > 0; i++) {
        const KoiRing *ring = &koi->rings[i];
        if (ring->age_s < KOI_RING_LASTS_S) {
            life->rings[life->ring_count++] = (Vec4){ ring->at_m.x - origin.x,
                                                      ring->at_m.y - origin.y, ring->age_s,
                                                      ring->strength };
        }
    }
}

static void collect_flies(LookLife *life, const Sim *sim, Vec3 origin, float alpha) {
    const Fireflies *flies = &sim->fireflies;
    life->fly_count = 0;
    if (flies->out_count == 0) {
        return;
    }
    const float half_m = LOOK_FLY_LIGHT_COLS / 2 * LOOK_FLY_LIGHT_CELL_M;
    life->light_first_m = (Vec2){ -half_m, -half_m }; /* the origin is within a metre of her */
    memset(life->light, 0, sizeof life->light);
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        const Firefly *fly = &flies->fly[i];
        const float glow = lerpf(fly->prev_glow, fly->glow, alpha);
        if (glow < GLOWS) {
            continue;
        }
        const Vec3 at = vec3_lerp(fly->prev, fly->now, alpha);
        const Vec4 seen = { at.x - origin.x, at.y - origin.y, at.z - origin.z, glow };
        life->flies[life->fly_count++] = seen;
        add_light(life, seen, terrain_height(&sim->terrain, at.x, at.y) - origin.z);
    }
}

static void add_light(LookLife *life, Vec4 fly, float ground_m) {
    const float up = fly.z - ground_m - LEAF_UP_M;
    const float col = (fly.x - life->light_first_m.x) / LOOK_FLY_LIGHT_CELL_M - 0.5f;
    const float row = (fly.y - life->light_first_m.y) / LOOK_FLY_LIGHT_CELL_M - 0.5f;
    const float reach = LIGHT_REACH_M / LOOK_FLY_LIGHT_CELL_M;
    const int32_t col0 = floor_to_i32(col - reach) + 1, row0 = floor_to_i32(row - reach) + 1;
    const int32_t col1 = floor_to_i32(col + reach), row1 = floor_to_i32(row + reach);
    if (col0 < 0 || row0 < 0 || col1 >= LOOK_FLY_LIGHT_COLS || row1 >= LOOK_FLY_LIGHT_COLS) {
        return; /* far outside the picture */
    }
    for (int32_t y = row0; y <= row1; y++) {
        for (int32_t x = col0; x <= col1; x++) {
            const float dx = (float)x - col, dy = (float)y - row;
            const float off2 = (dx * dx + dy * dy) / (reach * reach);
            const float edge = off2 < 1 ? (1 - off2) * (1 - off2) : 0;
            const float far2 = off2 * LIGHT_REACH_M * LIGHT_REACH_M + up * up;
            life->light[x + y * LOOK_FLY_LIGHT_COLS] +=
                fly.w * edge * LIGHT_NEAR_M2 / (LIGHT_NEAR_M2 + far2);
        }
    }
}
