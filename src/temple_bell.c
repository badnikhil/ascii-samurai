#include "temple_bell.h"

#include "fnv.h"
#include "physics_constants.h"

/* From memory: bronze for bells 8700 kg/m3 and 100 GPa; pine that has dried for years 660 kg/m3 */
#define BRONZE_KGM3 8700.0f
#define BRONZE_PA 1.0e11f
#define TIMBER_KGM3 660.0f
#define BEAM_KG (TIMBER_KGM3 * PI_F * BEAM_HALF_M * BEAM_HALF_M * BEAM_LONG_M)
#define SPRINGS_BACK 0.35f /* wood on bronze; estimated */
/* 1/s, estimated: the beam goes on for a minute, the bell on its iron hook rocks for some ten seconds */
#define BEAM_DAMPS 0.05f
#define BELL_DAMPS 0.35f
#define BEATS_HZ 0.45f /* the two tones of a bell that is not quite round: it swells every 2.2 s */
#define PARTS 4        /* of a step */
#define SLICES 31

#define HAULS_MPS 0.50f
#define HAULS_LEAST_M 0.30f
#define HAULS_MOST_M 0.80f
/* Leaning back on snowy ground she can pull with half her weight, some 260 N; estimated */
#define HANDS_N 260.0f
#define HAND_SPRING_NPM 2600.0f
#define HAND_DAMPER_NSPM 420.0f
#define GRIPS_S 0.30f
#define OPENS_S 0.10f
#define SETTLED_M 0.03f
#define SETTLED_MPS 0.06f

typedef struct {
    float up, half;
} BellSlice;
static const BellSlice OUTSIDE[] = { { 0, 0.575f },     { 0.06f, 0.585f }, { 0.14f, 0.562f },
                                     { 0.42f, 0.545f }, { 0.80f, 0.520f }, { 1.12f, 0.492f },
                                     { 1.34f, 0.455f }, { 1.46f, 0.380f }, { 1.53f, 0.230f },
                                     { BELL_HIGH_M, 0 } };

float bell_half_m(float up_m) {
    const int32_t last = (int32_t)(sizeof OUTSIDE / sizeof OUTSIDE[0]) - 1;
    int32_t i = 0;
    while (i < last - 1 && OUTSIDE[i + 1].up < up_m) {
        i++;
    }
    const BellSlice a = OUTSIDE[i], b = OUTSIDE[i + 1];
    return lerpf(a.half, b.half, clampf((up_m - a.up) / (b.up - a.up), 0, 1));
}

/* thick where it is struck, thinner above */
float bell_thick_m(float up_m) {
    return lerpf(BELL_LIP_THICK_M, 0.045f, smoothf(0.10f, 0.80f, up_m));
}

/* its weight from its own form, slice by slice */
static void weigh(TempleBell *bell) {
    float kg = 0, moment = 0, inertia = 0;
    for (int32_t i = 0; i < SLICES; i++) {
        const float high_m = BELL_HIGH_M / SLICES, up_m = ((float)i + 0.5f) * high_m;
        const float half_m = bell_half_m(up_m), inside_m = fmaxf(half_m - bell_thick_m(up_m), 0);
        const float slants = hypotf(1, (bell_half_m(up_m + 0.5f * high_m) -
                                        bell_half_m(up_m - 0.5f * high_m)) / high_m);
        const float slice_kg = BRONZE_KGM3 * PI_F * high_m * fminf(slants, 3) *
                               (half_m * half_m - inside_m * inside_m);
        const float under_m = BELL_HOOK_UP_M - up_m;
        kg += slice_kg;
        moment += slice_kg * under_m;
        inertia += slice_kg * (under_m * under_m + 0.25f * (half_m * half_m + inside_m * inside_m));
    }
    bell->kg = kg;
    bell->hangs_m = moment / kg;
    bell->inertia = inertia;
}

/* A ring bends into n waves at n (n^2 - 1) / sqrt(n^2 + 1) times c t / R^2 / sqrt(12) / 2 pi. The lip
 * is such a ring; n = 2 is the deep tone and 3 the one over it. Of the deep one there are two,
 * across and along, for no bell is quite round. */
static void tune(TempleBell *bell) {
    const float speed = sqrtf(BRONZE_PA / BRONZE_KGM3 / 12);
    const float ring_hz = speed * BELL_LIP_THICK_M / (BELL_LIP_M * BELL_LIP_M) / TAU_F;
    for (int32_t i = 0; i < BELL_TONES; i++) {
        const float n = i < 2 ? 2 : (float)(i + 1);
        bell->tones_hz[i] = ring_hz * n * (n * n - 1) / sqrtf(n * n + 1);
    }
    bell->tones_hz[1] += BEATS_HZ;
}

void bell_hang(TempleBell *bell, Vec3 floor, Vec2 out) {
    *bell = (TempleBell){ .is_there = true, .floor = floor, .out = out };
    weigh(bell);
    tune(bell);
}

float bell_beam_m(float beam_rad) {
    return BEAM_ROPES_M * sinf(beam_rad);
}

/* the momentum that changes hands as they meet: each gives way by its mass at that place */
static void meet(TempleBell *bell) {
    const float arm_m = BELL_HOOK_UP_M - BELL_STRIKE_UP_M;
    const float face_m = -arm_m * sinf(bell->rock_rad); /* where the bell's side is */
    const float beam_mps = BEAM_ROPES_M * cosf(bell->beam_rad) * bell->beam_radps;
    const float closes_mps = -arm_m * bell->rock_radps - beam_mps;
    if (bell_beam_m(bell->beam_rad) + BEAM_GAP_M > face_m || closes_mps <= 0) {
        return;
    }
    const float gives = 1 / BEAM_KG + arm_m * arm_m / bell->inertia;
    const float push_ns = (1 + SPRINGS_BACK) * closes_mps / gives;
    bell->beam_radps += push_ns / (BEAM_KG * BEAM_ROPES_M);
    bell->rock_radps += push_ns * arm_m / bell->inertia;
    bell->struck++;
    bell->since_s = 0;
    bell->blow_mps = closes_mps;
    bell->blow_j = 0.5f * BEAM_KG * closes_mps * closes_mps;
    const Vec3 at = { BELL_LIP_M, 0, BEAM_UP_M };
    bell->ring = (BellRing){ true, bell_to_world(bell, at), 0, bell->blow_j / BELL_FULL_BLOW_J };
}

static float hands_n(const TempleBell *bell, const BellPull *pull) {
    const float out_m = bell_beam_m(bell->beam_rad), mps = BEAM_ROPES_M * bell->beam_radps;
    const float spring_n = pull->brakes ? 0 : HAND_SPRING_NPM * (pull->to_m - out_m);
    return clampf(spring_n - HAND_DAMPER_NSPM * mps, 0, pull->most_n); /* a rope only pulls */
}

void bell_step(TempleBell *bell, const BellPull *pull, float dt_s) {
    bell->beam_prev_rad = bell->beam_rad;
    bell->rock_prev_rad = bell->rock_rad;
    bell->since_s += dt_s;
    if (bell->ring.is_on) {
        bell->ring.age_s += dt_s;
        bell->ring.is_on = bell->ring.age_s * BELL_RING_MPS < BELL_RING_ENDS_M;
    }
    const float part_s = dt_s / PARTS;
    for (int32_t i = 0; i < PARTS; i++) {
        const float pulls = hands_n(bell, pull) * cosf(bell->beam_rad) / (BEAM_KG * BEAM_ROPES_M);
        bell->beam_radps += part_s * (pulls - GRAVITY_MPS2 / BEAM_ROPES_M * sinf(bell->beam_rad) -
                                      BEAM_DAMPS * bell->beam_radps);
        const float weight = bell->kg * GRAVITY_MPS2 * bell->hangs_m * sinf(bell->rock_rad);
        bell->rock_radps -= part_s * (weight / bell->inertia + BELL_DAMPS * bell->rock_radps);
        meet(bell);
        bell->beam_rad += part_s * bell->beam_radps;
        bell->rock_rad += part_s * bell->rock_radps;
    }
}

static void begin(BellRinger *who, BellDoes does) {
    who->does = does;
    who->s = 0;
}

BellPull bell_ringer_step(BellRinger *who, const TempleBell *bell, bool wants, float dt_s) {
    const float out_m = bell_beam_m(bell->beam_rad), mps = BEAM_ROPES_M * bell->beam_radps;
    const bool holds = who->does == BELL_HAULED || who->does == BELL_CAUGHT;
    who->grips = clampf(who->grips + (holds ? dt_s / GRIPS_S : -dt_s / OPENS_S), 0, 1);
    who->s += dt_s;
    if (who->does == BELL_HAULED) {
        who->to_m = who->grips < 1 ? out_m : fminf(who->to_m + HAULS_MPS * dt_s, HAULS_MOST_M);
        if (!wants && out_m >= HAULS_LEAST_M) {
            begin(who, BELL_LET_GO);
            who->struck = bell->struck;
        }
    } else if (who->does == BELL_LET_GO && bell->struck != who->struck && mps < 0) {
        begin(who, BELL_CAUGHT);
    } else if (who->does == BELL_CAUGHT && wants && who->s > GRIPS_S) {
        begin(who, BELL_HAULED);
        who->to_m = out_m;
    } else if (who->does == BELL_CAUGHT && out_m < SETTLED_M && fabsf(mps) < SETTLED_MPS) {
        begin(who, BELL_LEFT_ALONE);
    }
    const bool pulls = who->does == BELL_HAULED || who->does == BELL_CAUGHT;
    return (BellPull){ who->to_m, pulls ? HANDS_N : 0, who->does == BELL_CAUGHT };
}

Vec3 bell_to_world(const TempleBell *bell, Vec3 at) {
    return (Vec3){ bell->floor.x + bell->out.x * at.x - bell->out.y * at.y,
                   bell->floor.y + bell->out.y * at.x + bell->out.x * at.y, bell->floor.z + at.z };
}

Vec3 bell_rocked(const TempleBell *bell, float rock_rad, Vec3 at) {
    const float c = cosf(rock_rad), s = sinf(rock_rad), under = at.z - BELL_HOOK_UP_M;
    return bell_to_world(bell, (Vec3){ at.x * c + under * s, at.y,
                                       BELL_MOUTH_UP_M + BELL_HOOK_UP_M + under * c - at.x * s });
}

static Vec3 beam_local(float beam_rad, Vec3 at) {
    const float face_m = bell_half_m(BELL_STRIKE_UP_M) + BEAM_GAP_M;
    return (Vec3){ face_m + bell_beam_m(beam_rad) + at.x, at.y,
                   BEAM_UP_M + BEAM_ROPES_M * (1 - cosf(beam_rad)) + at.z };
}

Vec3 bell_beam_place(const TempleBell *bell, float beam_rad, Vec3 at) {
    return bell_to_world(bell, beam_local(beam_rad, at));
}

Vec3 bell_rope_end(const TempleBell *bell, float beam_rad, float grips) {
    const Vec3 end = beam_local(beam_rad, (Vec3){ BEAM_LONG_M - 0.08f, 0, 0 });
    const Vec3 hangs = { end.x + 0.75f * sinf(beam_rad), 0, end.z - 0.75f * cosf(beam_rad) };
    const Vec3 held = { end.x + 0.36f, 0, end.z - 0.48f };
    return bell_to_world(bell, vec3_lerp(hangs, held, smoothf(0, 1, grips)));
}

uint32_t bell_hash(uint32_t hash, const TempleBell *bell) {
    const float is[] = { bell->beam_rad, bell->beam_radps, bell->rock_rad, bell->rock_radps };
    return bell->struck == 0 ? hash : fnv1a_bytes(hash, is, sizeof is);
}
