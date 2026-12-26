#include "sim_house.h"

#define APPROACH_MPS 1.1f
#define PALM_M (0.5f * HAND_M)
#define ARM_REACH_M (0.995f * (UPPER_ARM_M + FOREARM_M))
#define TURNS_AFTER 0.9f /* rad for each metre that the hand is aside of her */
#define LEANS 0.07f

static bool has_free_hands(const Sim *sim) {
    return sim->sword.move == MOVE_SHEATHED;
}

Input sim_house_step(Sim *sim, const Input *in) {
    if (!sim->house.is_there || sim->hero_entity == SIM_NO_HERO || sim->duel.runs) {
        return *in;
    }
    const Entity *body = &sim->world.ents[sim->hero_entity];
    const bool walks = vec2_dot(in->move, in->move) > 0 || in->pressed[ACT_JUMP];
    const bool wants = in->pressed[ACT_INTERACT] || in->pressed[ACT_SIT];
    if (sim->seiza.is_on && hero_seiza_is_settled(&sim->seiza) && (walks || wants)) {
        hero_seiza_rise(&sim->seiza);
    }
    const HouseGuest her = { .at = body->pos,
                             .heading_rad = sim->hero.heading_rad,
                             .radius_m = body->radius_m,
                             .wants = wants,
                             .walks = walks,
                             .is_free = !sim->seiza.is_on && has_free_hands(sim) &&
                                        body->grounded };
    if (house_step(&sim->house, &her, &sim->colliders, SIM_DT_S)) {
        const Vec2 ahead = { cosf(sim->house.faces_rad), sinf(sim->house.faces_rad) };
        const Vec2 at = vec2_sub(sim->house.stands, vec2_scale(ahead, SEIZA_STANDS_AHEAD_M));
        hero_seiza_down(&sim->seiza, &sim->sit, (Vec3){ at.x, at.y, body->pos.z },
                        sim->house.faces_rad, sim->hero_has_hat);
    }
    if (sim->seiza.is_on) {
        return input_neutral();
    }
    if (!house_has_her(&sim->house)) {
        Input left = *in;
        /* she puts the sword away before she touches the door */
        left.pressed[ACT_SHEATHE] |= wants && !has_free_hands(sim);
        return left;
    }
    const Vec2 way = { sim->house.stands.x - body->pos.x, sim->house.stands.y - body->pos.y };
    if (sim->house.act == HOUSE_TO_DOOR || sim->house.act == HOUSE_TO_FIRE) {
        if (vec2_len(way) > 0.02f) {
            hero_take_step(&sim->hero, way, APPROACH_MPS);
        }
    }
    sim->hero.facing_rad = sim->house.faces_rad;
    return input_neutral();
}

void sim_house_pose(Sim *sim) {
    const Dwelling *house = &sim->house;
    if (sim->seiza.is_on) {
        const SeizaHer her = { &sim->gait.body, &sim->sword, &sim->sit, &sim->thrown,
                                  &sim->outfit };
        hero_seiza_step(&sim->seiza, &her, SIM_DT_S);
        return;
    }
    if (house->hand <= 0) {
        return;
    }
    Skeleton *body = &sim->gait.body;
    const int32_t side = house_hand_side(house);
    const Joint wrist = joint_of(JOINT_WRIST, side), hand = joint_of(JOINT_HAND, side),
                elbow = joint_of(JOINT_ELBOW, side), shoulder = joint_of(JOINT_SHOULDER, side);
    Vec3 *joint = body->joint;
    const Vec3 from = joint[shoulder], grip = house_grip(house);
    /* the fingers lie in the hollow: they point up and to the door */
    const Vec3 to_door = { 0, house->from_inside ? -1.0f : 1.0f, 0 };
    const Vec3 fingers = vec3_norm(vec3_add(vec3_scale(to_door, 0.55f),
                                            vec3_add(vec3_scale(vec3_norm(vec3_sub(grip, from)),
                                                                0.6f),
                                                     (Vec3){ 0, 0, 0.55f })));
    const Vec3 there = vec3_sub(grip, vec3_scale(fingers, PALM_M));
    Vec3 to = vec3_lerp(joint[wrist], there, house->hand);
    const Vec3 way = vec3_sub(to, from);
    const float far_m = vec3_len(way);
    to = far_m > ARM_REACH_M ? vec3_add(from, vec3_scale(way, ARM_REACH_M / far_m)) : to;
    const Vec3 was = vec3_norm(vec3_sub(joint[hand], joint[wrist]));
    const Vec3 hangs = body_axes_vector(&body->chest, (Vec3){ -0.2f, 0.35f * side_sign(side), -1 });
    const Vec3 pole = vec3_lerp(vec3_sub(joint[elbow], from), hangs, house->hand);
    joint[elbow] = limb_middle_joint(from, to, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    joint[wrist] = to;
    joint[hand] =
        vec3_add(to, vec3_scale(vec3_norm(vec3_lerp(was, fingers, house->hand)), HAND_M));
}

/* her trunk goes a little with the hand that slides the door */
void sim_house_lean(const Sim *sim, HeroStance *stance) {
    const Dwelling *house = &sim->house;
    if (house->hand > 0) {
        const Vec3 at = sim->world.ents[sim->hero_entity].pos;
        const float west_m = at.x - house_grip(house).x;
        const float left_m = house->from_inside ? -west_m : west_m;
        stance->chest_rad += TURNS_AFTER * clampf(left_m, -0.5f, 0.5f) * house->hand;
        stance->pelvis_rad += 0.4f * TURNS_AFTER * clampf(left_m, -0.5f, 0.5f) * house->hand;
        stance->lean += LEANS * house->hand;
    }
}
