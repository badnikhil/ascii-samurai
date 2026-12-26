#include "villager_load.h"

#include "physics_constants.h"

#define STICK_SIDE_M 0.27f  /* to his right */
#define STICK_AHEAD_M 0.20f /* of him as he stands */
#define STICK_LEAD_S 0.32f  /* and further ahead by the way he goes in this time */
#define STICK_SWING_S 0.40f
#define STICK_LIFT_M 0.06f
#define STICK_LEAVES 0.58f /* of the stride: with the left foot, as one is taught to */
#define STICK_LATE 0.80f
#define STICK_STRAY_M 0.28f /* standing, he puts it back when it is off by more */
#define STICK_LOST_M 0.65f
#define GRIP_M 0.05f         /* below the top of the stick */
#define WRIST_BACK_M 0.055f  /* the stick is in the fist, not in the wrist */
#define ON_SHOULDER_M 0.055f /* the pole over the joint */
#define SWAY_LOSS_PER_S 2.5f /* the ropes, and his hands that calm them; not measured */
#define PICK_S 1.7f          /* from one herb to the next */
#define STROKE_S 1.25f       /* of the broom, there and back */
#define STROKE_PULLS 0.62f   /* of it, along the ground; the rest it goes back over it */
#define STROKE_WIDE_M 0.42f  /* to each side */
#define STROKE_LIFT_M 0.07f
#define BROOM_TURN_RAD 0.20f
#define WICK_AHEAD_M 0.70f /* of him: just under the lantern, */
#define WICK_UP_M 1.60f    /* which hangs so high over the ground */
#define REACH 0.995f         /* of a straight arm */

typedef struct { /* the way he goes, level */
    Vec3 fwd, left;
} Facing;

static void hold_stick(Villager *v, const Terrain *terrain, float dt_s);
static Vec3 stick_goal(const Villager *v, const Terrain *terrain);
static void hold_pole(Villager *v, const Terrain *terrain, float dt_s);
static Vec3 basket_after(const Villager *v, int32_t which, float dt_s);
static float stroke_at(const Villager *v);
static void hold_taper(Villager *v, const Terrain *terrain);
static void hold_broom(Villager *v, const Terrain *terrain, float dt_s);
static void use_free_hands(Villager *v, const Terrain *terrain);
static void arm_to(Villager *v, int32_t side, Vec3 wrist, Vec3 fingers);
static Facing facing_of(const Villager *v);

void villager_load_take(Villager *v, const Terrain *terrain) {
    VillagerLoad *load = &v->load;
    *load = (VillagerLoad){ 0 };
    if (v->tool == TOOL_STICK) {
        load->foot = stick_goal(v, terrain);
    } else if (v->tool == TOOL_POLE) {
        hold_pole(v, terrain, 0);
        for (int32_t i = 0; i < VILLAGER_BASKETS; i++) {
            load->basket[i] = i == 0 ? load->grip : load->foot;
            load->basket[i].z -= VILLAGER_ROPE_M;
            load->prev_basket[i] = load->basket[i];
        }
    }
    villager_load_step(v, terrain, 0);
    load->prev_grip = load->grip;
    load->prev_foot = load->foot;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        v->gait.body.prev[i] = v->gait.body.joint[i];
    }
}

void villager_load_step(Villager *v, const Terrain *terrain, float dt_s) {
    v->load.prev_grip = v->load.grip;
    v->load.prev_foot = v->load.foot;
    use_free_hands(v, terrain);
    if (v->tool == TOOL_STICK) {
        hold_stick(v, terrain, dt_s);
    } else if (v->tool == TOOL_POLE) {
        hold_pole(v, terrain, dt_s);
    } else if (v->tool == TOOL_BROOM) {
        hold_broom(v, terrain, dt_s);
    } else if (v->tool == TOOL_TAPER || v->tool == TOOL_SNUFFER) {
        hold_taper(v, terrain);
    }
    if (v->day.hand > 0) { /* on the door: the left one, for the right one is seldom free */
        const Vec3 wrist = v->gait.body.joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
        const float share = v->day.hand * v->day.hand * (3 - 2 * v->day.hand);
        arm_to(v, SIDE_LEFT, vec3_lerp(wrist, v->day.grip, share),
               vec3_add(facing_of(v).fwd, (Vec3){ 0, 0, 0.5f }));
    }
}

float villager_broom_twist_rad(const Villager *v) {
    return BROOM_TURN_RAD * stroke_at(v) * v->stoop;
}

/* -1 at his right .. 1 at his left: slowly over the ground, quicker back */
static float stroke_at(const Villager *v) {
    const float part = v->load.swing, pulls = part < STROKE_PULLS;
    const float t = pulls > 0 ? part / STROKE_PULLS : (1 - part) / (1 - STROKE_PULLS);
    return -cosf(PI_F * t);
}

/* Sweeping, both hands are on it, the left at its top; on the way it hangs from his right hand. */
static void hold_broom(Villager *v, const Terrain *terrain, float dt_s) {
    VillagerLoad *load = &v->load;
    const Facing to = facing_of(v);
    const Skeleton *body = &v->gait.body;
    load->swing = v->stoop > 0 ? load->swing + dt_s / STROKE_S : 0;
    load->swing -= floorf(load->swing);
    const float side = stroke_at(v), back = fmaxf(load->swing - STROKE_PULLS, 0);
    Vec3 low = vec3_add(v->body.pos, vec3_scale(to.fwd, 0.86f - 0.10f * side * side));
    low = vec3_add(low, vec3_scale(to.left, STROKE_WIDE_M * side));
    low.z = terrain_height(terrain, low.x, low.y) + 0.03f +
            STROKE_LIFT_M * sinf(PI_F * back / (1 - STROKE_PULLS));
    Vec3 high = vec3_add(body->joint[JOINT_NECK], vec3_scale(to.fwd, 0.26f));
    high = vec3_add(high, vec3_scale(to.left, 0.14f - 0.10f * side));
    high.z -= 0.10f;
    const Vec3 swept = vec3_norm(vec3_sub(high, low));
    /* carried: slanting, the twigs behind him and off the ground */
    const Vec3 slant = vec3_norm(vec3_add(vec3_scale(to.fwd, 0.62f), (Vec3){ 0, 0, 0.55f }));
    Vec3 fist = vec3_sub(body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)],
                         vec3_scale(to.left, 0.07f));
    fist.z -= 0.50f * v->build.hip_m / HIP_HEIGHT_M;
    const Vec3 hung = vec3_sub(fist, vec3_scale(slant, 0.62f * VILLAGER_BROOM_M));
    const float work = v->stoop * v->stoop * (3 - 2 * v->stoop);
    const Vec3 way = vec3_norm(vec3_lerp(slant, swept, work));
    load->foot = vec3_lerp(hung, low, work);
    load->grip = vec3_add(load->foot, vec3_scale(way, VILLAGER_BROOM_M));
    const Vec3 right = vec3_add(load->foot, vec3_scale(way, 0.62f * VILLAGER_BROOM_M));
    const Vec3 left = vec3_add(load->foot, vec3_scale(way, 0.92f * VILLAGER_BROOM_M));
    arm_to(v, SIDE_RIGHT, vec3_sub(right, vec3_scale(to.fwd, 0.04f)), to.fwd);
    if (work > 0) {
        const Vec3 free = body->joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
        arm_to(v, SIDE_LEFT, vec3_lerp(free, vec3_sub(left, vec3_scale(to.fwd, 0.04f)), work),
               vec3_add(to.fwd, vec3_scale(to.left, -0.5f)));
    }
}

static void hold_stick(Villager *v, const Terrain *terrain, float dt_s) {
    VillagerLoad *load = &v->load;
    const Vec3 goal = stick_goal(v, terrain);
    const float off_m = vec2_len((Vec2){ goal.x - load->foot.x, goal.y - load->foot.y });
    const bool walks = v->gait.vigour > 0.3f;
    const bool is_time =
        walks ? v->gait.phase > STICK_LEAVES && v->gait.phase < STICK_LATE : off_m > STICK_STRAY_M;
    if (load->swing <= 0 && (is_time || off_m > STICK_LOST_M)) {
        load->lifted = load->foot;
        load->swing = 1e-3f;
    }
    if (load->swing > 0) {
        load->swing += dt_s / STICK_SWING_S;
        const float part = fminf(load->swing, 1);
        load->foot = vec3_lerp(load->lifted, goal, part * part * (3 - 2 * part));
        load->foot.z += STICK_LIFT_M * sinf(PI_F * part);
        load->swing = part < 1 ? load->swing : 0;
    }
    const Facing to = facing_of(v);
    const Vec3 shoulder = v->gait.body.joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    Vec3 hand = vec3_add(shoulder, vec3_scale(to.fwd, 0.24f));
    hand = vec3_sub(hand, vec3_scale(to.left, 0.05f));
    hand.z = v->body.pos.z + VILLAGER_STICK_M;
    const Vec3 up = vec3_norm(vec3_sub(hand, load->foot));
    load->grip = vec3_add(load->foot, vec3_scale(up, VILLAGER_STICK_M));
    const Vec3 palm = vec3_add(vec3_scale(up, GRIP_M), vec3_scale(to.fwd, WRIST_BACK_M));
    arm_to(v, SIDE_RIGHT, vec3_sub(load->grip, palm), vec3_add(to.fwd, vec3_scale(up, -0.3f)));
}

/* The pole in his right hand, its flame up before him; to light a lantern he lifts it under it. */
static void hold_taper(Villager *v, const Terrain *terrain) {
    VillagerLoad *load = &v->load;
    const Facing to = facing_of(v);
    const float size = v->build.hip_m / HIP_HEIGHT_M;
    const float work = v->stoop * v->stoop * (3 - 2 * v->stoop);
    const Vec3 shoulder = v->gait.body.joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 rest = vec3_add(shoulder, vec3_add(vec3_scale(to.fwd, 0.26f * size),
                                                  (Vec3){ 0, 0, -0.30f * size }));
    const Vec3 lifted = vec3_add(shoulder, vec3_add(vec3_scale(to.fwd, 0.36f * size),
                                                    (Vec3){ 0, 0, -0.06f * size }));
    const Vec3 fist = vec3_lerp(rest, lifted, work);
    Vec3 wick = vec3_add(v->body.pos, vec3_scale(to.fwd, WICK_AHEAD_M));
    wick.z = terrain_height(terrain, wick.x, wick.y) + WICK_UP_M;
    const Vec3 slant = vec3_norm(vec3_add(vec3_scale(to.fwd, 0.45f), (Vec3){ 0, 0, 1 }));
    const Vec3 up = vec3_norm(vec3_lerp(slant, vec3_norm(vec3_sub(wick, fist)), work));
    const float over_m = lerpf(0.72f, fminf(vec3_len(vec3_sub(wick, fist)), 0.9f), work);
    load->grip = vec3_add(fist, vec3_scale(up, over_m));
    load->foot = vec3_sub(load->grip, vec3_scale(up, VILLAGER_TAPER_M));
    arm_to(v, SIDE_RIGHT, vec3_sub(fist, vec3_scale(to.fwd, WRIST_BACK_M)),
           vec3_add(to.fwd, vec3_scale(up, 0.4f)));
}

static Vec3 stick_goal(const Villager *v, const Terrain *terrain) {
    const Facing to = facing_of(v);
    Vec3 at = vec3_add(v->body.pos, vec3_scale(to.fwd, STICK_AHEAD_M));
    at = vec3_sub(at, vec3_scale(to.left, STICK_SIDE_M));
    at.x += v->body.vel.x * STICK_LEAD_S;
    at.y += v->body.vel.y * STICK_LEAD_S;
    at.z = terrain_height(terrain, at.x, at.y);
    return at;
}

/* on his right shoulder, one basket before him and one behind */
static void hold_pole(Villager *v, const Terrain *terrain, float dt_s) {
    VillagerLoad *load = &v->load;
    const Facing to = facing_of(v);
    Vec3 on = v->gait.body.joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    on.z += ON_SHOULDER_M;
    load->grip = vec3_add(on, vec3_scale(to.fwd, VILLAGER_POLE_M / 2));
    load->foot = vec3_sub(on, vec3_scale(to.fwd, VILLAGER_POLE_M / 2));
    Vec3 hand = vec3_add(on, vec3_scale(to.fwd, 0.27f));
    hand.z -= 0.03f;
    arm_to(v, SIDE_RIGHT, hand, vec3_add(to.fwd, (Vec3){ 0, 0, 0.6f }));
    for (int32_t i = 0; dt_s > 0 && i < VILLAGER_BASKETS; i++) {
        Vec3 now = basket_after(v, i, dt_s);
        const float floor_m = terrain_height(terrain, now.x, now.y) + VILLAGER_BASKET_M;
        if (now.z < floor_m) { /* set down: it stays where it stands */
            now = load->basket[i];
            now.z = floor_m;
        }
        load->prev_basket[i] = load->basket[i];
        load->basket[i] = now;
    }
}

/* it falls and swings on as far as its rope lets it (Verlet's step) */
static Vec3 basket_after(const Villager *v, int32_t which, float dt_s) {
    const Vec3 at = v->load.basket[which], end = which == 0 ? v->load.grip : v->load.foot;
    const Vec3 went = vec3_sub(at, v->load.prev_basket[which]);
    Vec3 now = vec3_add(at, vec3_scale(went, 1 - SWAY_LOSS_PER_S * dt_s));
    now.z -= GRAVITY_MPS2 * dt_s * dt_s;
    const Vec3 rope = vec3_sub(now, end);
    const float long_m = vec3_len(rope);
    return long_m > VILLAGER_ROPE_M ? vec3_add(end, vec3_scale(rope, VILLAGER_ROPE_M / long_m))
                                    : now;
}

/* On the thighs in a bow. The woman has hers on the straps, and picks herbs. */
static void use_free_hands(Villager *v, const Terrain *terrain) {
    Skeleton *body = &v->gait.body;
    const Facing to = facing_of(v);
    const bool has_straps = v->tool == TOOL_PACK;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float bow = fmaxf(v->bow.depth, v->day.sit), out = side_sign(side);
        const Vec3 hip = body->joint[joint_of(JOINT_HIP, side)];
        const Vec3 knee = body->joint[joint_of(JOINT_KNEE, side)];
        const Vec3 thigh = vec3_add(vec3_lerp(hip, knee, 0.45f), vec3_scale(to.fwd, 0.10f));
        const Vec3 strap =
            vec3_add(body->joint[JOINT_NECK],
                     body_axes_vector(&body->chest, (Vec3){ 0.14f, out * 0.11f, -0.17f }));
        Vec3 wrist = has_straps ? strap : body->joint[joint_of(JOINT_WRIST, side)];
        Vec3 fingers = vec3_sub(body->joint[joint_of(JOINT_HAND, side)],
                                body->joint[joint_of(JOINT_WRIST, side)]);
        fingers = has_straps ? body->chest.up : fingers;
        wrist = vec3_lerp(wrist, thigh, bow);
        if (v->day.cover > 0) { /* both hands hold the basket over the head */
            const Vec3 rim =
                vec3_add(body->joint[JOINT_HEAD],
                         body_axes_vector(&body->head, (Vec3){ 0.05f, out * 0.19f, 0.10f }));
            wrist = vec3_lerp(wrist, rim, v->day.cover);
        }
        const bool picks = v->stoop > 0 && (has_straps || v->tool == TOOL_NONE);
        if (picks) {
            const float left_s = v->day.stage ? v->day.left_s : v->left_s;
            const float turn = left_s / PICK_S + 0.5f * (float)side;
            const float down = 0.5f + 0.5f * cosf(TAU_F * turn);
            Vec3 herb = vec3_add(v->body.pos, vec3_scale(to.fwd, 0.42f));
            herb = vec3_add(herb, vec3_scale(to.left, out * 0.12f));
            herb.z = terrain_height(terrain, herb.x, herb.y) + lerpf(0.36f, 0.12f, down);
            wrist = vec3_lerp(wrist, herb, v->stoop);
            fingers = vec3_lerp(fingers, (Vec3){ 0, 0, -1 }, v->stoop);
        }
        if (has_straps || picks || bow > 0) {
            arm_to(v, side, wrist, vec3_lerp(fingers, vec3_sub(knee, hip), bow));
        }
    }
}

/* the wrist there, or as near as the arm is long; the elbow down, back and out */
static void arm_to(Villager *v, int32_t side, Vec3 wrist, Vec3 fingers) {
    Skeleton *body = &v->gait.body;
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
    const LimbLengths bones = { v->build.upper_arm_m, v->build.forearm_m };
    const float reach_m = REACH * (bones.upper_m + bones.lower_m);
    const Vec3 way = vec3_sub(wrist, shoulder);
    const float far_m = vec3_len(way);
    const Vec3 at = far_m > reach_m ? vec3_add(shoulder, vec3_scale(way, reach_m / far_m)) : wrist;
    const Vec3 bends =
        body_axes_vector(&body->chest, (Vec3){ -0.6f, 0.45f * side_sign(side), -0.6f });
    body->joint[joint_of(JOINT_ELBOW, side)] = limb_middle_joint(shoulder, at, bones, bends);
    body->joint[joint_of(JOINT_WRIST, side)] = at;
    body->joint[joint_of(JOINT_HAND, side)] =
        vec3_add(at, vec3_scale(vec3_norm(fingers), v->build.hand_m));
}

static Facing facing_of(const Villager *v) {
    const float c = cosf(v->heading_rad), s = sinf(v->heading_rad);
    return (Facing){ { c, s, 0 }, { -s, c, 0 } };
}
