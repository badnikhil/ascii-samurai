/* deer_head: what each of the herd does with its head, ears and tail in its mood. A part of
 * deer.c. */
#include "deer_parts.h"
#include "hash.h"

#define EAR_SALT 0x0dee7ea5u
#define EAR_HOLDS_S 1.9f

/* An ear turns by itself to this and that and stays there a while: 0.2 more or less forward, or
 * back. */
static float ear_turns(int32_t self, int32_t ear, float t) {
    const float at = t / EAR_HOLDS_S + 0.43f * (float)ear;
    const float pick = hash_unit((int32_t)floorf(at), 2 * self + ear, EAR_SALT);
    return pick < 0.35f ? -0.45f : pick < 0.6f ? 0.2f : 0.9f;
}

/* two or three quick strokes of the tail, now and then */
static float tail_flicks(int32_t self, float t) {
    const float at = fmodf(t + 2.3f * (float)self, 6.1f);
    return at < 0.75f ? 0.55f * fabsf(sinf(12.5f * at)) : 0;
}

DeerBearing deer_bearing_of(const DeerHerd *herd, const Deer *deer, int32_t self) {
    const Vec2 to = vec2_sub(deer->feared_m, at_of(deer));
    const float there =
        clampf(remainderf(atan2f(to.y, to.x) - deer->walker.heading_rad, TAU_F), -1.9f, 1.9f);
    /* a flick of one ear, a few seconds apart */
    const float t = deer->mood_s + (float)self * 1.31f;
    const float flick = fmodf(t, 3.7f) < 0.12f ? -0.9f : 0,
                other = fmodf(t, 5.3f) < 0.12f ? -0.9f : 0;
    DeerBearing out = { .neck_rad = 0.45f,
                        .nose_rad = -0.55f,
                        .quick = 1,
                        .tail = tail_flicks(self, t),
                        .shifts = sinf(0.55f * t) > 0 ? 1.0f : -1.0f };
    switch (deer->mood) {
    case DEER_GRAZES:
        out.grazes = true;
        out.look_rad = 0.30f * sinf(0.7f * t);
        /* it takes a tuft and tears it off with a jerk of the head, two or three in a row */
        out.nose_rad = fmodf(t, 4.1f) < 2.4f ? 0.16f * powf(fmaxf(sinf(7.8f * t), 0), 6) : 0;
        out.ear[0] = 0.5f * ear_turns(self, 0, t) + flick;
        out.ear[1] = 0.5f * ear_turns(self, 1, t) + other;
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
        out.ear[0] = ear_turns(self, 0, t); /* each by itself, wherever something might be */
        out.ear[1] = ear_turns(self, 1, t);
        break;
    case DEER_WATCHES:
    case DEER_LOOKS_BACK:
        out = (DeerBearing){ .neck_rad = 1.15f,
                             .nose_rad = -0.28f,
                             .look_rad = there,
                             .ear = { 1, 1 },
                             .tail = 0.35f,
                             .quick = 1.8f,
                             /* it stamps at what it cannot make out */
                             .stamps = fmodf(deer->mood_s, 2.7f) > 1.4f &&
                                       fmodf(deer->mood_s, 2.7f) < 1.45f };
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
        out.ear[0] = 0.7f * ear_turns(self, 0, t) + flick;
        out.ear[1] = 0.7f * ear_turns(self, 1, t) + other;
        break;
    case DEER_ATTENDS: {
        /* once she has bowed it stands tall and all ears, for the breath before it answers */
        const bool is_asked = deer->answers_s > 0 || herd->she_is_down;
        out.neck_rad = is_asked ? 1.24f : 1.02f + 0.05f * sinf(0.8f * t);
        out.nose_rad = is_asked ? -0.30f : -0.42f + 0.05f * sinf(1.1f * t);
        out.look_rad = clampf(there, -1.0f, 1.0f);
        out.ear[0] = is_asked ? 1 : fmaxf(ear_turns(self, 0, t), 0) + flick;
        out.ear[1] = is_asked ? 1 : fmaxf(ear_turns(self, 1, t), 0) + other;
        out.tail = is_asked ? 0 : out.tail;
        out.quick = is_asked ? 1.1f : 0.8f;
        /* one stamp, a while after it has come */
        out.stamps = !is_asked && deer->mood_s > 5.5f && deer->mood_s < 5.55f;
        break;
    }
    case DEER_BOWS: { /* slowly down, a moment below, up again, and it shakes an ear */
        const bool is_down = deer->mood_s < DEER_BOW_DOWN_S;
        const float up_s = deer->mood_s - DEER_BOW_DOWN_S;
        out.neck_rad = is_down ? -0.72f : 1.10f;
        out.nose_rad = is_down ? -1.72f : -0.38f;
        out.curls = is_down ? 0.42f : 0;
        out.kneels = is_down ? 1 : 0;
        out.shifts = 0;
        out.tail = 0;
        out.ear[0] = is_down ? -0.35f : 0.9f;
        out.ear[1] = is_down ? -0.35f : 0.9f;
        if (up_s > 1.15f && up_s < 1.65f) {
            out.ear[0] = sinf(38 * up_s) > 0 ? -0.9f : 0.9f;
        }
        out.quick = is_down ? 0.62f : 0.70f;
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
