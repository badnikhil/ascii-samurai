#include "fight_moves.h"

#define EDGE_SHARE 0.02f /* of a phase: the edge goes ahead on the way of the point */
#define POINT_M 0.6f

typedef struct {
    MovePose wound, struck, through;
    float wind_s, cut_s, through_s, recover_s;
} MoveKeys;

static const MovePose POSTURES[POSTURE_COUNT] = {
    [POSTURE_MIDDLE] = { { 0.36f, 0, -0.34f },
                         { 0.92f, 0.01f, 0.39f },
                         { 0.39f, 0, -0.92f },
                         -0.10f,
                         -0.10f,
                         0,
                         0 },
    [POSTURE_HIGH] = { { 0.17f, -0.27f, -0.06f },
                       { -0.25f, -0.12f, 0.96f },
                       { 0.96f, 0, 0.25f },
                       -0.25f,
                       -0.35f,
                       0,
                       0 },
    [POSTURE_HIDDEN] = { { 0.05f, -0.26f, -0.52f },
                         { -0.80f, -0.30f, -0.50f },
                         { -0.50f, 0, -0.85f },
                         -0.35f,
                         -0.55f,
                         0.02f,
                         0.03f },
    [POSTURE_LOW] = { { 0.34f, 0, -0.44f },
                      { 0.91f, 0.02f, -0.40f },
                      { -0.40f, 0, -0.91f },
                      -0.10f,
                      -0.10f,
                      0,
                      0.01f },
};
static const MoveKeys KEYS[FIGHTER_MOVES] = {
    [MOVE_CUT_RIGHT] = { { { 0.18f, -0.30f, 0.02f },
                           { -0.35f, -0.35f, 0.87f },
                           { 0, 0, 0 },
                           -0.20f,
                           -0.50f,
                           -0.05f,
                           0 },
                         { { 0.52f, -0.02f, -0.12f },
                           { 0.94f, 0.10f, 0.12f },
                           { 0, 0, 0 },
                           0.10f,
                           0.10f,
                           0.16f,
                           0.04f },
                         { { 0.30f, 0.18f, -0.42f },
                           { 0.62f, 0.45f, -0.64f },
                           { 0, 0, 0 },
                           0.22f,
                           0.45f,
                           0.22f,
                           0.07f },
                         0.34f,
                         0.13f,
                         0.16f,
                         0.62f },
    [MOVE_CUT_LEFT] = { { { 0.18f, 0.28f, 0.02f },
                          { -0.35f, 0.35f, 0.87f },
                          { 0, 0, 0 },
                          0.18f,
                          0.45f,
                          -0.05f,
                          0 },
                        { { 0.52f, 0.02f, -0.12f },
                          { 0.94f, -0.10f, 0.12f },
                          { 0, 0, 0 },
                          -0.08f,
                          -0.05f,
                          0.16f,
                          0.04f },
                        { { 0.30f, -0.20f, -0.42f },
                          { 0.62f, -0.45f, -0.64f },
                          { 0, 0, 0 },
                          -0.20f,
                          -0.40f,
                          0.22f,
                          0.07f },
                        0.34f,
                        0.13f,
                        0.16f,
                        0.62f },
    [MOVE_CUT_DOWN] = { { { 0.30f, -0.02f, 0.34f },
                          { -0.50f, 0, 0.87f },
                          { 0, 0, 0 },
                          0,
                          -0.10f,
                          -0.08f,
                          -0.02f },
                        { { 0.54f, 0, -0.10f },
                          { 0.97f, 0, 0.18f },
                          { 0, 0, 0 },
                          0,
                          0.02f,
                          0.18f,
                          0.05f },
                        { { 0.38f, 0.02f, -0.42f },
                          { 0.86f, 0.05f, -0.50f },
                          { 0, 0, 0 },
                          0.05f,
                          0.05f,
                          0.25f,
                          0.08f },
                        0.38f,
                        0.13f,
                        0.15f,
                        0.62f },
    [MOVE_CUT_ACROSS] = { { { 0.10f, -0.34f, -0.16f },
                            { -0.55f, -0.78f, 0.28f },
                            { 0, 0, 0 },
                            -0.28f,
                            -0.60f,
                            0,
                            0.02f },
                          { { 0.50f, -0.02f, -0.16f },
                            { 0.99f, -0.05f, 0.03f },
                            { 0, 0, 0 },
                            0.10f,
                            0.10f,
                            0.12f,
                            0.06f },
                          { { 0.28f, 0.26f, -0.18f },
                            { 0.35f, 0.93f, -0.05f },
                            { 0, 0, 0 },
                            0.30f,
                            0.60f,
                            0.12f,
                            0.06f },
                          0.34f,
                          0.14f,
                          0.17f,
                          0.66f },
    [MOVE_CUT_RISING] = { { { 0.18f, -0.28f, -0.48f },
                            { -0.30f, -0.60f, -0.62f },
                            { 0, 0, 0 },
                            -0.25f,
                            -0.50f,
                            0.10f,
                            0.10f },
                          { { 0.50f, -0.02f, -0.22f },
                            { 0.97f, 0, -0.05f },
                            { 0, 0, 0 },
                            0.10f,
                            0.10f,
                            0.10f,
                            0.03f },
                          { { 0.36f, 0.18f, 0.02f },
                            { 0.50f, 0.45f, 0.74f },
                            { 0, 0, 0 },
                            0.25f,
                            0.45f,
                            0,
                            0 },
                          0.34f,
                          0.14f,
                          0.16f,
                          0.62f },
    [MOVE_THRUST] = { { { 0.16f, -0.16f, -0.22f },
                        { 0.98f, 0.08f, 0.12f },
                        { 0, 0, -1 },
                        -0.20f,
                        -0.45f,
                        0,
                        0.02f },
                      { { 0.54f, 0, -0.16f },
                        { 0.99f, 0, 0.08f },
                        { 0, 0, -1 },
                        0.10f,
                        0.15f,
                        0.16f,
                        0.05f },
                      { { 0.50f, 0, -0.18f },
                        { 0.99f, 0, 0.08f },
                        { 0, 0, -1 },
                        0.10f,
                        0.15f,
                        0.16f,
                        0.05f },
                      0.28f,
                      0.11f,
                      0.08f,
                      0.55f },
    [MOVE_PARRY] = { { { 0.40f, 0, -0.28f }, { 0.40f, 0, 0.92f }, { 1, 0, 0 }, 0, 0, 0.02f, 0 },
                     { { 0.46f, 0, -0.24f }, { 0.60f, 0, 0.80f }, { 1, 0, 0 }, 0, 0, 0.05f, 0 },
                     { { 0.46f, 0, -0.24f }, { 0.60f, 0, 0.80f }, { 1, 0, 0 }, 0, 0, 0.05f, 0 },
                     0.10f,
                     0.16f,
                     0.04f,
                     0.18f },
};

static float eased(float t) {
    return t * t * (3 - 2 * t);
}

float move_phase_s(FighterMove move, FighterPhase phase) {
    const MoveKeys *keys = &KEYS[move];
    switch (phase) {
    case PHASE_WIND_UP: return keys->wind_s;
    case PHASE_CUT: return keys->cut_s;
    case PHASE_THROUGH: return keys->through_s;
    case PHASE_RECOVER: return keys->recover_s;
    default: return 0;
    }
}

MovePose move_posture(FighterPosture posture) {
    return POSTURES[posture];
}

MovePose move_between(const MovePose *a, const MovePose *b, float t) {
    return (MovePose){ vec3_lerp(a->guard, b->guard, t),
                       vec3_norm(vec3_lerp(a->fwd, b->fwd, t)),
                       vec3_norm(vec3_lerp(a->edge, b->edge, t)),
                       lerpf(a->hips_rad, b->hips_rad, t),
                       lerpf(a->chest_rad, b->chest_rad, t),
                       lerpf(a->ahead, b->ahead, t),
                       lerpf(a->down_m, b->down_m, t) };
}

/* 0 wound up .. 1 struck .. 2 run out, in one curve */
static MovePose on_the_way(const MoveKeys *keys, float u) {
    const MovePose a = move_between(&keys->wound, &keys->struck, clampf(u, 0, 1));
    const MovePose b = move_between(&keys->struck, &keys->through, clampf(u - 1, 0, 1));
    MovePose pose = u < 1 ? a : b;
    /* through the middle one with the speed of both sides */
    const Vec3 *p0 = &keys->wound.guard, *p1 = &keys->struck.guard, *p2 = &keys->through.guard;
    const Vec3 q = vec3_sub(vec3_scale(*p1, 2), vec3_scale(vec3_add(*p0, *p2), 0.5f));
    const float s = 0.5f * u;
    const Vec3 arc =
        vec3_add(vec3_add(vec3_scale(*p0, (1 - s) * (1 - s)), vec3_scale(q, 2 * s * (1 - s))),
                 vec3_scale(*p2, s * s));
    pose.guard = arc;
    return pose;
}

static Vec3 point_of(const MovePose *pose) {
    return vec3_add(pose->guard, vec3_scale(pose->fwd, POINT_M));
}

static MovePose edged(const MoveKeys *keys, float u) {
    MovePose pose = on_the_way(keys, u);
    const MovePose before = on_the_way(keys, fmaxf(u - EDGE_SHARE, 0)),
                   after = on_the_way(keys, fminf(u + EDGE_SHARE, 2));
    if (vec3_len(keys->struck.edge) > 0) {
        pose.edge = keys->struck.edge;
    } else {
        pose.edge = vec3_norm(vec3_sub(point_of(&after), point_of(&before)));
    }
    return pose;
}

MovePose move_pose(FighterMove move, FighterPhase phase, float share, const MovePose *from,
                   const MovePose *to) {
    const MoveKeys *keys = &KEYS[move];
    const float t = clampf(share, 0, 1);
    if (phase == PHASE_GUARD || (move == MOVE_NONE && phase != PHASE_RECOVER)) {
        return *to;
    }
    switch (phase) {
    case PHASE_WIND_UP: {
        const MovePose wound = edged(keys, 0);
        return move_between(from, &wound, eased(t));
    }
    case PHASE_CUT: return edged(keys, t * t);
    case PHASE_THROUGH: return edged(keys, 1 + t * (2 - t));
    case PHASE_RECOVER: return move_between(from, to, eased(t));
    default: return *to;
    }
}
