#include "sim_house.h"

#define APPROACH_MPS 1.1f
#define PALM_M (0.5f * HAND_M)
#define LEANS 0.07f

static WalkMoment sweep_of(const Sim *sim);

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
                               &sim->outfit,   sim->walk,   &sim->terrain };
        hero_seiza_step(&sim->seiza, &her, SIM_DT_S);
        return;
    }
    if (house->hand <= 0) {
        return;
    }
    Skeleton *body = &sim->gait.body;
    const int32_t side = house_hand_side(house);
    const Vec3 from = body->joint[joint_of(JOINT_SHOULDER, side)], grip = house_grip(house);
    /* the fingers lie in the hollow: they point up and to the door */
    const Vec3 to_door = { 0, house->from_inside ? -1.0f : 1.0f, 0 };
    const Vec3 fingers = vec3_norm(vec3_add(vec3_scale(to_door, 0.55f),
                                            vec3_add(vec3_scale(vec3_norm(vec3_sub(grip, from)),
                                                                0.6f),
                                                     (Vec3){ 0, 0, 0.55f })));
    const Vec3 upper = sweep_of(sim).upper[SIDE_RIGHT];
    const Vec3 elbow = { upper.x, -side_sign(side) * upper.y, upper.z };
    skeleton_reach(body, side,
                   &(ArmGoal){ vec3_sub(grip, vec3_scale(fingers, PALM_M)), fingers,
                               body_axes_vector(&body->chest, elbow), house->hand });
    sim->sword.left_busy = side == SIDE_LEFT ? house->hand : 0;
}

/* as recorded of a right hand; without the clips a still trunk and a hanging elbow */
static WalkMoment sweep_of(const Sim *sim) {
    if (!sim->walk) {
        return (WalkMoment){ .upper = { [SIDE_RIGHT] = { -0.2f, -0.35f, -1 } } };
    }
    return hero_sweep_at(sim->walk, house_hand_way(&sim->house));
}

/* her trunk goes with the hand that slides the door */
void sim_house_lean(const Sim *sim, HeroStance *stance) {
    const Dwelling *house = &sim->house;
    if (house->hand > 0) {
        const WalkMoment sweep = sweep_of(sim);
        const float share = -side_sign(house_hand_side(house)) * house->hand;
        stance->chest_rad += sweep.chest_yaw * share;
        stance->pelvis_rad += sweep.pelvis_yaw * share;
        stance->lean += LEANS * house->hand;
    }
}
