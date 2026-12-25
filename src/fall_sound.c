#include "fall_sound.h"

#include "physics_constants.h"

/* The power of the falling water is rho g Q H; a small, fixed share of it becomes sound. TASTE: the
 * share, set so that at the pool's shore it is some 70 dB; no measured level of a fall of this size
 * was looked up. */
#define HEARD_SHARE 1.2e-8f
#define AIR_RAYL 413.0f /* Pa s/m: density of air times the speed of sound */
#define FOOT_M 2.2f     /* the source is as broad as that: nearer than this it gets no louder */
#define ROAR_LOW_HZ 45.0f
#define ROAR_HIGH_HZ 620.0f
#define ROAR_FAR_HZ 260.0f
#define HISS_PART 0.42f /* of the pressure, at the foot */
#define HISS_LOW_HZ 900.0f
#define HISS_HIGH_HZ 7000.0f
#define HISS_FAR_HZ 2200.0f
#define HISS_GOES_M 22.0f /* spray and leaves take it over so many metres */
#define FAR_M 60.0f
#define MUFFLED_HZ 480.0f
#define MUFFLED_PART 0.28f /* of the hiss, behind the sheet */
#define ON_HER_PA 0.19f    /* the water that breaks on her own head, at a full load */
#define FULL_LOAD_N 500.0f
#define PULSE_HZ 1.3f

static float behind_the_sheet(const FallWater *water, Vec3 at);

void fall_sound_hear(const FallWater *water, const Ears *ears, SoundBed *out_roar,
                     SoundBed *out_hiss) {
    const Waterfall *fall = water->fall;
    *out_roar = (SoundBed){ .noise = { ROAR_LOW_HZ, ROAR_HIGH_HZ, SOUND_HZ } };
    *out_hiss = (SoundBed){ .noise = { HISS_LOW_HZ, HISS_HIGH_HZ, SOUND_HZ } };
    if (!fall->is_there) {
        return;
    }
    const Vec3 foot = vec3_add(fall->lip, water->flow->foot);
    const Vec3 way = vec3_sub(foot, ears->at);
    const float far_m = vec3_len(way);
    const float watt =
        HEARD_SHARE * 1000 * GRAVITY_MPS2 * fall->flow_m3s * fall->fullness * fall->high_m;
    /* over the ground: half a sphere */
    const float pa = sqrtf(watt * AIR_RAYL / (TAU_F * (far_m * far_m + FOOT_M * FOOT_M)));
    const float behind = behind_the_sheet(water, ears->at);
    const Vec3 feet = { ears->at.x, ears->at.y, ears->at.z - HERO_HEIGHT_M };
    const float load =
        clampf(fall_weight_n(water, feet, HERO_RADIUS_M, HERO_HEIGHT_M) / FULL_LOAD_N, 0, 1);
    const SoundSides side = ears_sides(ears, way);
    /* close by it is all round her */
    const float round_her = clampf(1.4f - far_m / 9, 0, 0.85f);
    const SoundSides heard = { lerpf(side.left, 1, round_her), lerpf(side.right, 1, round_her) };
    const float far = clampf(far_m / FAR_M, 0, 1);
    const float hiss_pa =
        pa * HISS_PART * expf(-far_m / HISS_GOES_M) * lerpf(1, MUFFLED_PART, behind) +
        ON_HER_PA * load;
    out_roar->pa = (SoundSides){ pa * heard.left, pa * heard.right };
    out_roar->noise.high_hz =
        lerpf(lerpf(ROAR_HIGH_HZ, ROAR_FAR_HZ, far), MUFFLED_HZ, behind * (1 - far));
    out_roar->unrest = 0.16f;
    out_roar->unrest_hz = PULSE_HZ;
    out_hiss->pa = (SoundSides){ hiss_pa * heard.left, hiss_pa * heard.right };
    out_hiss->noise.high_hz = lerpf(lerpf(HISS_HIGH_HZ, HISS_FAR_HZ, far), HISS_FAR_HZ, behind);
    out_hiss->unrest = 0.22f;
    out_hiss->unrest_hz = 2 * PULSE_HZ;
}

/* 1 between the rock and the falling water, 0 a step before it */
static float behind_the_sheet(const FallWater *water, Vec3 at) {
    const Vec2 local = waterfall_local(water->fall, (Vec2){ at.x, at.y });
    const Vec3 foot = water->flow->foot;
    const float sheet_m = waterfall_local(water->fall, (Vec2){ water->fall->lip.x + foot.x,
                                                               water->fall->lip.y + foot.y })
                              .x;
    const float in_width = clampf((FALL_LIP_HALF_M + 0.5f - fabsf(local.y)) / 0.8f, 0, 1);
    const bool is_under = at.z < water->fall->lip.z - 1;
    return is_under ? in_width * clampf((sheet_m - 0.1f - local.x) / 0.6f, 0, 1) : 0;
}
