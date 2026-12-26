/* deer_head: what each of the herd does with its head, ears and tail in its mood. A part of
 * deer.c. */
#include "deer_parts.h"

DeerBearing deer_bearing_of(const DeerHerd *herd, const Deer *deer, int32_t self) {
    const Vec2 to = vec2_sub(deer->feared_m, at_of(deer));
    const float there =
        clampf(remainderf(atan2f(to.y, to.x) - deer->walker.heading_rad, TAU_F), -1.9f, 1.9f);
    /* a flick of one ear, a few seconds apart */
    const float t = deer->mood_s + (float)self * 1.31f;
    const float flick = fmodf(t, 3.7f) < 0.12f ? -0.9f : 0,
                other = fmodf(t, 5.3f) < 0.12f ? -0.9f : 0;
    DeerBearing out = { .neck_rad = 0.45f, .nose_rad = -0.55f, .quick = 1 };
    switch (deer->mood) {
    case DEER_GRAZES:
        out.grazes = true;
        out.look_rad = 0.30f * sinf(0.7f * t);
        /* it takes a tuft and tears it off with a jerk of the head, two or three in a row */
        out.nose_rad = fmodf(t, 4.1f) < 2.4f ? 0.16f * powf(fmaxf(sinf(7.8f * t), 0), 6) : 0;
        out.ear[0] = 0.1f + flick;
        out.ear[1] = 0.1f + other;
        break;
    case DEER_PARADES:
        out.neck_rad = herd->parade_mps > 5 ? 0.5f : herd->parade_mps > 0 ? 0.7f : 0.95f;
        out.ear[0] = out.ear[1] = 0.6f;
        break;
    case DEER_WALKS:
        out.ear[0] = 0.4f + flick;
        out.ear[1] = 0.4f + other;
        break;
    case DEER_LISTENS:
        out.neck_rad = 0.95f;
        out.nose_rad = -0.35f;
        out.look_rad = deer->look_rad * (fmodf(t, 5) < 2.5f ? 1 : -0.4f);
        out.ear[0] = sinf(1.3f * t); /* each by itself, wherever something might be */
        out.ear[1] = sinf(1.7f * t + 1);
        break;
    case DEER_WATCHES:
    case DEER_LOOKS_BACK:
        out = (DeerBearing){ .neck_rad = 1.15f,
                             .nose_rad = -0.28f,
                             .look_rad = there,
                             .ear = { 1, 1 },
                             .tail = 0.35f,
                             .quick = 1.8f };
        break;
    case DEER_LEAVES:
        out = (DeerBearing){ .neck_rad = 0.75f,
                             .nose_rad = -0.4f,
                             .look_rad = 0.25f * there,
                             .ear = { -0.5f, -0.5f },
                             .tail = 0.75f,
                             .quick = 1.6f };
        break;
    case DEER_DRINKS:
        out.grazes = fabsf(remainderf(deer->faces_rad - deer->walker.heading_rad, TAU_F)) < 0.2f &&
                     deer->walker.speed_mps < 0.05f;
        out.nose_rad = out.grazes ? 0 : out.nose_rad;
        out.lips_least_m = herd->water_m - 0.03f; /* they dip in */
        out.ear[0] = 0.3f + flick;
        out.ear[1] = 0.3f + other;
        out.quick = 0.7f;
        break;
    case DEER_LIES: /* head up, chewing */
        out.lies = true;
        out.neck_rad = 0.80f + 0.05f * sinf(0.4f * t);
        out.nose_rad = -0.42f + 0.035f * sinf(8.5f * t) * (fmodf(t, 7) < 5.5f);
        out.look_rad = 0.5f * sinf(0.23f * t);
        out.ear[0] = 0.2f + flick;
        out.ear[1] = 0.2f + other;
        break;
    case DEER_ATTENDS:
        out.neck_rad = 1.05f;
        out.nose_rad = -0.42f;
        out.look_rad = clampf(there, -1.0f, 1.0f);
        out.ear[0] = 0.9f + flick;
        out.ear[1] = 0.9f + other;
        out.quick = 1.2f;
        break;
    case DEER_BOWS: { /* down, a moment below, and up again */
        const bool is_down = deer->mood_s < DEER_BOW_DOWN_S;
        out.neck_rad = is_down ? -0.78f : 1.05f;
        out.nose_rad = is_down ? -1.48f : -0.42f;
        out.kneels = is_down ? 1 : 0;
        out.ear[0] = out.ear[1] = is_down ? -0.2f : 0.7f;
        out.quick = is_down ? 0.85f : 0.75f;
        break;
    }
    case DEER_FLEES:
        out = (DeerBearing){
            .neck_rad = 0.50f, .nose_rad = -0.30f, .ear = { -0.9f, -0.9f }, .tail = 1, .quick = 2.4f
        };
        break;
    }
    return out;
}
