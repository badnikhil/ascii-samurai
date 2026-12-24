#include "ears.h"

#include "physics_constants.h"

#define NEAREST_M 0.3f /* the law for a point holds no closer to things of this size */
/* At 20 C and 70 % humidity air takes 0.077 dB a metre at 8 kHz, and about with the square of the
 * frequency (ISO 9613-1). A gentle corner is 3 dB down. */
#define AIR_DB_PER_M_HZ2 (0.077f / (8000.0f * 8000.0f))
#define CORNER_DB 3.0f
/* The share of the far ear from a sound straight from the side, in power: -10 dB, as a head's
 * shadow at 3 kHz. TASTE: only -6 dB for what is in reach of her, so that a blow of her sword is
 * heard in both. */
#define FAR_EAR 0.1f
#define FAR_EAR_NEAR 0.25f
#define NEAR_M 2.0f
#define AWAY_M 8.0f

SoundSides ears_sides(const Ears *ears, Vec3 way) {
    const float to_right = vec2_dot((Vec2){ way.x, way.y }, ears->right);
    const float far_m = vec3_len(way);
    const float side = to_right / fmaxf(far_m, NEAREST_M); /* -1 .. 1 */
    const float away = clampf((far_m - NEAR_M) / (AWAY_M - NEAR_M), 0, 1);
    const float far_ear = lerpf(FAR_EAR_NEAR, FAR_EAR, away);
    const float tilt = 0.5f * (1 - far_ear) * side, middle = 0.5f * (1 + far_ear);
    /* both together hold the same power wherever it comes from; straight ahead each gets 1 */
    return (SoundSides){ sqrtf((middle - tilt) / middle), sqrtf((middle + tilt) / middle) };
}

float ears_air_hz(float far_m) {
    return sqrtf(CORNER_DB / (AIR_DB_PER_M_HZ2 * far_m));
}

void ears_place(const Ears *ears, Vec3 source, SoundStrike *strike) {
    const Vec3 way = vec3_sub(source, ears->at);
    const float far_m = fmaxf(vec3_len(way), NEAREST_M);
    const SoundSides sides = ears_sides(ears, way);
    strike->gain = (SoundSides){ sides.left / far_m, sides.right / far_m };
    strike->air_hz = ears_air_hz(far_m);
    strike->delay_s += far_m / SOUND_SPEED_MPS;
}
