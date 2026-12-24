/* scene bandits: the three men beside her on level ground, in the poses their bodies and clothes
 * have to hold: standing, in guard, in a lunge, blades overhead, twisted, on a knee, lying. */
#include "bandits.h"
#include "scene_list.h"

#define START_X_M 64.0f
#define START_Y_M 64.0f
#define BESIDE_M 1.5f
#define DEG (PI_F / 180)

typedef struct { /* metres as (forward, left, up) from where he stands, degrees */
    Vec3 pelvis;
    float lean, turn, roll;           /* of the pelvis: forward, to his left, onto his left */
    float chest_lean, chest_turn;     /* as much more */
    float head_lean, head_turn;       /* and again */
    Vec3 ankle[SIDE_COUNT], knees_to; /* knees_to: which way they bend */
    float toes_down;                  /* a kneeling foot stands on its toes */
    Vec3 guard, blade, edge;          /* of the sword he holds in both hands, or the right one */
    Vec3 guard_left, blade_left;      /* of a second one */
    Vec3 hand[SIDE_COUNT];            /* of a hand that holds none, from its shoulder */
} Pose;

/* clang-format off */
static const Pose STANDS = {
    .pelvis = { 0, 0, 0.93f }, .chest_lean = 4, .head_lean = 6,
    .ankle = { { -0.04f, 0.15f, 0.07f }, { 0.06f, -0.15f, 0.07f } }, .knees_to = { 1, 0, 0 },
    .guard = { 0.30f, -0.26f, 0.78f }, .blade = { 0.55f, -0.25f, -0.80f }, .edge = { 0.8f, 0, 0.55f },
    .guard_left = { 0.26f, 0.30f, 0.76f }, .blade_left = { 0.5f, 0.3f, -0.80f },
    .hand = { { 0.10f, 0.10f, -0.58f }, { 0.10f, -0.10f, -0.58f } },
};
static const Pose GUARD = {
    .pelvis = { 0, 0, 0.80f }, .lean = 6, .turn = 22, .chest_lean = 8, .chest_turn = -14, .head_turn = -8,
    .ankle = { { -0.30f, 0.24f, 0.07f }, { 0.34f, -0.22f, 0.07f } }, .knees_to = { 1, 0, 0 },
    .guard = { 0.46f, -0.04f, 0.98f }, .blade = { 0.86f, 0.05f, 0.50f }, .edge = { 0.5f, 0, -0.86f },
    .guard_left = { 0.34f, 0.26f, 1.02f }, .blade_left = { 0.6f, -0.5f, 0.6f },
    .hand = { { 0.30f, 0.05f, -0.36f }, { 0.30f, -0.05f, -0.36f } },
};
static const Pose LUNGE = {
    .pelvis = { 0.10f, 0, 0.60f }, .lean = 16, .turn = 10, .chest_lean = 14, .chest_turn = 18, .head_lean = -16,
    .ankle = { { -0.72f, 0.16f, 0.09f }, { 0.52f, -0.12f, 0.07f } }, .knees_to = { 1, 0, 0.2f },
    .guard = { 0.78f, -0.02f, 0.86f }, .blade = { 0.97f, 0.1f, 0.05f }, .edge = { 0, 0, -1 },
    .guard_left = { 0.36f, 0.42f, 0.90f }, .blade_left = { 0.3f, 0.7f, 0.5f },
    .hand = { { -0.20f, 0.36f, -0.30f }, { 0.30f, -0.05f, -0.36f } },
};
static const Pose OVERHEAD = {
    .pelvis = { 0, 0, 0.84f }, .turn = 8, .chest_lean = -8, .head_lean = 8,
    .ankle = { { -0.24f, 0.18f, 0.07f }, { 0.26f, -0.18f, 0.07f } }, .knees_to = { 1, 0, 0 },
    .guard = { 0.10f, -0.04f, 1.82f }, .blade = { -0.72f, 0.02f, 0.58f }, .edge = { 0.58f, 0, 0.72f },
    .guard_left = { 0.12f, 0.24f, 1.62f }, .blade_left = { -0.6f, 0.2f, 0.7f },
    .hand = { { 0.10f, 0.05f, 0.50f }, { 0.10f, -0.05f, 0.50f } },
};
static const Pose TWISTED = {
    .pelvis = { 0, 0, 0.78f }, .lean = 8, .turn = -22, .chest_lean = 10, .chest_turn = 60, .head_turn = -30,
    .ankle = { { -0.26f, 0.26f, 0.07f }, { 0.30f, -0.26f, 0.07f } }, .knees_to = { 1, 0, 0 },
    .guard = { 0.24f, 0.42f, 1.02f }, .blade = { -0.35f, 0.90f, 0.20f }, .edge = { 0.3f, 0, -0.9f },
    .guard_left = { -0.04f, 0.50f, 0.96f }, .blade_left = { -0.8f, 0.5f, 0.2f },
    .hand = { { 0.10f, 0.40f, -0.30f }, { 0.36f, 0.10f, -0.30f } },
};
static const Pose KNEELS = {
    .pelvis = { 0, 0, 0.47f }, .lean = 10, .chest_lean = 14, .head_lean = 10,
    .ankle = { { 0.34f, 0.18f, 0.07f }, { -0.42f, -0.12f, 0.10f } }, .knees_to = { 1, 0, 0.35f }, .toes_down = 1,
    .guard = { 0.42f, -0.14f, 0.62f }, .blade = { 0.75f, 0.25f, -0.60f }, .edge = { 0.6f, 0, 0.75f },
    .guard_left = { 0.36f, 0.34f, 0.66f }, .blade_left = { 0.7f, 0.2f, -0.62f },
    .hand = { { 0.32f, 0.02f, -0.34f }, { 0.32f, -0.02f, -0.34f } },
};
/* on his back, on his side, on his face */
static const Pose LIES[BANDIT_KINDS] = {
    { .pelvis = { 0, 0, 0.13f }, .lean = -90, .head_turn = 40,
      .ankle = { { 0.72f, 0.24f, 0.09f }, { 0.84f, -0.16f, 0.09f } }, .knees_to = { 0, 0, 1 },
      .guard = { -0.5f, -0.6f, 0.05f }, .blade = { 0.4f, -0.9f, 0 }, .edge = { 0, 0, 1 },
      .hand = { { -0.10f, 0.46f, -0.06f }, { 0.36f, -0.36f, -0.04f } } },
    { .pelvis = { 0, 0, 0.20f }, .lean = -90, .roll = 90, .chest_turn = 10,
      .ankle = { { 0.62f, 0.20f, 0.09f }, { 0.70f, -0.10f, 0.20f } }, .knees_to = { 0, 1, 0.2f },
      .guard = { -0.5f, 0.62f, 0.05f }, .blade = { 0.9f, 0.4f, 0 }, .edge = { 0.4f, -0.9f, 0 },
      .hand = { { -0.20f, 0.42f, -0.08f }, { 0.16f, 0.34f, -0.24f } } },
    { .pelvis = { 0, 0, 0.13f }, .lean = 90, .head_turn = -50,
      .ankle = { { -0.70f, 0.18f, 0.08f }, { -0.78f, -0.14f, 0.08f } }, .knees_to = { 0, 0, -1 },
      .guard = { 0.62f, -0.5f, 0.05f }, .blade = { 0.7f, 0.7f, 0 }, .edge = { 0.7f, -0.7f, 0 },
      .guard_left = { 0.40f, 0.62f, 0.05f }, .blade_left = { 0.9f, 0.3f, 0 },
      .hand = { { 0.40f, 0.26f, -0.06f }, { 0.44f, -0.20f, -0.06f } } },
};
/* clang-format on */

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static void put(Sim *sim, BanditKind kind, const Pose *pose);

const SceneDef scene_bandits = {
    .name = "bandits",
    .summary = "the three men who come for her, beside her; keys: their poses",
    .setup = setup,
    .places = { { "among them", { START_X_M, START_Y_M } } },
    .on_key = on_key,
    .key_names = { "in guard, in a lunge, overhead", "twisted", "on a knee", "lying" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, 200, 10.0 * CLOCK_HOUR_S);
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
    sim->bandits.count = BANDIT_KINDS;
    for (int32_t i = 0; i < BANDIT_KINDS; i++) {
        put(sim, (BanditKind)i, &STANDS);
    }
}

static void on_key(Sim *sim, int32_t key) {
    static const Pose *const FIGHT[BANDIT_KINDS] = { &GUARD, &OVERHEAD, &LUNGE };
    for (int32_t i = 0; i < BANDIT_KINDS; i++) {
        put(sim, (BanditKind)i,
            key == 0   ? FIGHT[i]
            : key == 1 ? &TWISTED
            : key == 2 ? &KNEELS
                       : &LIES[i]);
    }
}

static Vec3 in_world(const BodyAxes *place, Vec3 at, Vec3 v) {
    return vec3_add(at, body_axes_vector(place, v));
}

/* forward by `lean`, to the left by `turn` and onto the left side by `roll`, degrees */
static BodyAxes bent(const BodyAxes *from, float lean, float turn, float roll) {
    const float t = turn * DEG, l = lean * DEG, r = roll * DEG;
    const Vec3 left = body_axes_vector(from, (Vec3){ -sinf(t), cosf(t), 0 });
    const Vec3 fwd = body_axes_vector(from, (Vec3){ cosf(t), sinf(t), 0 });
    const Vec3 up = vec3_add(vec3_scale(from->up, cosf(l)), vec3_scale(fwd, sinf(l)));
    const Vec3 ahead = vec3_cross(left, up);
    return body_axes_from(vec3_sub(vec3_scale(left, cosf(r)), vec3_scale(ahead, sinf(r))), up);
}

/* the fist closes on the hilt so far below the guard; the wrist lies behind it */
static void hold(Skeleton *body, const BodyBuild *build, int32_t side, Vec3 fist) {
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + side];
    const Vec3 way = vec3_norm(vec3_sub(fist, shoulder));
    body->joint[JOINT_WRIST + side] = vec3_sub(fist, vec3_scale(way, 0.5f * build->hand_m));
    body->joint[JOINT_HAND + side] = vec3_add(fist, vec3_scale(way, 0.5f * build->hand_m));
}

static KatanaPose blade_of(const BodyAxes *place, Vec3 guard, Vec3 blade, Vec3 edge) {
    const Vec3 fwd = vec3_norm(body_axes_vector(place, blade));
    const Vec3 up = body_axes_vector(place, edge), left = vec3_cross(up, fwd);
    return (KatanaPose){ guard, body_axes_from(left, vec3_cross(fwd, left)) };
}

static void put_legs(Bandit *man, const Pose *pose, const BodyAxes *place, Vec3 at) {
    const BodyBuild build = bandit_build(man->kind);
    Vec3 *joint = man->body.joint;
    const float s = build.hip_m / HIP_HEIGHT_M;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 hip =
            vec3_add(joint[JOINT_PELVIS],
                     vec3_scale(man->body.pelvis.left, build.half_hips_m * side_sign(side)));
        const Vec3 want = in_world(place, at, vec3_scale(pose->ankle[side], s));
        const Vec3 way = vec3_sub(want, hip);
        const float most_m = 0.998f * (build.thigh_m + build.shank_m);
        const Vec3 ankle =
            vec3_add(hip, vec3_scale(way, fminf(1, most_m / fmaxf(vec3_len(way), 1e-3f))));
        joint[JOINT_HIP + side] = hip;
        joint[JOINT_ANKLE + side] = ankle;
        joint[JOINT_KNEE + side] =
            limb_middle_joint(hip, ankle, (LimbLengths){ build.thigh_m, build.shank_m },
                              body_axes_vector(place, pose->knees_to));
        const Vec3 shin = vec3_norm(vec3_sub(joint[JOINT_KNEE + side], ankle));
        const bool on_toes = pose->toes_down > 0 && side == SIDE_RIGHT;
        const Vec3 fwd = on_toes || fabsf(pose->lean) > 60
                             ? body_axes_vector(place, (Vec3){ 0.4f, 0, 0.9f })
                             : place->fwd;
        const Vec3 toes =
            on_toes ? vec3_norm((Vec3){ 0.5f * place->fwd.x, 0.5f * place->fwd.y, -1 })
                    : vec3_norm(vec3_sub(fwd, vec3_scale(shin, 0.9f * vec3_dot(fwd, shin))));
        const Vec3 sole = vec3_sub(ankle, vec3_scale(shin, build.ankle_m));
        joint[JOINT_BALL + side] = vec3_add(sole, vec3_scale(toes, build.ball_ahead_m));
        joint[JOINT_TOE + side] = vec3_add(sole, vec3_scale(toes, build.toe_ahead_m));
    }
}

static void put(Sim *sim, BanditKind kind, const Pose *pose) {
    static const float PLACE[BANDIT_KINDS] = { -BESIDE_M, BESIDE_M, 2 * BESIDE_M };
    Bandit *man = &sim->bandits.all[kind];
    *man = (Bandit){ .kind = kind };
    const BodyBuild build = bandit_build(kind);
    const float x = START_X_M + PLACE[kind];
    const Vec3 at = { x, START_Y_M, terrain_height(&sim->terrain, x, START_Y_M) };
    const BodyAxes place = { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }; /* they face south */
    const float s = build.hip_m / HIP_HEIGHT_M;
    Skeleton *body = &man->body;
    Vec3 *joint = body->joint;
    body->pelvis = bent(&place, pose->lean, pose->turn, pose->roll);
    body->chest = bent(&body->pelvis, pose->chest_lean, pose->chest_turn, 0);
    body->head = bent(&body->chest, pose->head_lean, pose->head_turn, 0);
    joint[JOINT_PELVIS] = in_world(&place, at, vec3_scale(pose->pelvis, s));
    joint[JOINT_WAIST] =
        vec3_add(joint[JOINT_PELVIS], vec3_scale(body->pelvis.up, build.to_waist_m));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, build.to_neck_m));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, build.to_head_m));
    put_legs(man, pose, &place, at);
    man->has_sword[SIDE_RIGHT] = kind != BANDIT_THROWER;
    man->has_sword[SIDE_LEFT] = kind == BANDIT_QUICK;
    man->sword[SIDE_RIGHT] =
        blade_of(&place, in_world(&place, at, vec3_scale(pose->guard, s)), pose->blade, pose->edge);
    man->sword[SIDE_LEFT] = blade_of(&place, in_world(&place, at, vec3_scale(pose->guard_left, s)),
                                     pose->blade_left, pose->edge);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side);
        joint[JOINT_SHOULDER + side] =
            vec3_add(joint[JOINT_NECK],
                     body_axes_vector(&body->chest, (Vec3){ 0, build.half_shoulders_m * out,
                                                            build.shoulder_over_neck_m }));
        const KatanaPose *sword = &man->sword[man->has_sword[side] ? side : SIDE_RIGHT];
        const float down_m =
            side == SIDE_RIGHT || kind == BANDIT_QUICK ? 0.065f : bandit_hilt_m(kind) - 0.075f;
        const bool holds = kind != BANDIT_THROWER;
        const Vec3 fist =
            holds ? vec3_sub(sword->guard, vec3_scale(sword->axes.fwd, down_m))
                  : vec3_add(joint[JOINT_SHOULDER + side],
                             body_axes_vector(&body->chest, vec3_scale(pose->hand[side], s)));
        hold(body, &build, side, fist);
        man->grip[side] = holds;
        const Vec3 pole = body_axes_vector(&body->chest, (Vec3){ -0.45f, 0.55f * out, -0.7f });
        joint[JOINT_ELBOW + side] =
            limb_middle_joint(joint[JOINT_SHOULDER + side], joint[JOINT_WRIST + side],
                              (LimbLengths){ build.upper_arm_m, build.forearm_m }, pole);
    }
    man->sheath.mouth =
        vec3_add(joint[JOINT_PELVIS],
                 body_axes_vector(&body->pelvis, vec3_scale((Vec3){ 0.13f, 0.175f, 0.135f }, s)));
    man->sheath.to_tip =
        vec3_norm(body_axes_vector(&body->pelvis, (Vec3){ -0.84f, 0.22f, -0.42f }));
    skeleton_begin_step(body); /* it has been so for ever */
    man->sheath_prev = man->sheath;
    man->sword_prev[SIDE_LEFT] = man->sword[SIDE_LEFT];
    man->sword_prev[SIDE_RIGHT] = man->sword[SIDE_RIGHT];
}
