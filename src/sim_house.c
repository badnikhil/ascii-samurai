#include "sim_house.h"

#define APPROACH_MPS 1.1f
/* bent into the hollow of the door her finger tips are so far from the wrist */
#define TIPS_AHEAD_M 0.135f
#define TIPS_OFF_PALM_M 0.055f
#define HOOKED 1.0f
#define LEANS 0.07f

static Vec3 way_of(Vec3 a, float of_a, Vec3 b, float of_b, float up);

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
    const Vec3 grip = house_grip(house);
    /* Away from her she pushes it with the tips of her fingers, the palm to the door; back to her
     * she draws it with them, the thumb up. */
    const Vec3 to_door = { 0, house->from_inside ? -1.0f : 1.0f, 0 };
    const Vec3 goes = { house->opens ? -1.0f : 1.0f, 0, 0 };
    const Vec3 fingers = house->opens ? vec3_norm(way_of(to_door, 0.45f, goes, 0.75f, 0.30f))
                                      : vec3_norm(way_of(to_door, 0.85f, goes, 0, 0.35f));
    const Vec3 looks = house->opens ? to_door : goes;
    const Vec3 palm = vec3_norm(vec3_sub(looks, vec3_scale(fingers, vec3_dot(looks, fingers))));
    const Vec3 wrist = vec3_sub(vec3_sub(grip, vec3_scale(fingers, TIPS_AHEAD_M)),
                                vec3_scale(palm, TIPS_OFF_PALM_M));
    /* the hollow is lower than her elbow: that hangs, and the sleeve from it */
    const Vec3 elbow = { -0.5f, 0.35f * side_sign(side), -0.8f };
    skeleton_reach(body, side,
                   &(ArmGoal){ wrist, fingers, body_axes_vector(&body->chest, elbow), house->hand,
                               palm, HOOKED, false });
    sim->sword.left_busy = side == SIDE_LEFT ? house->hand : 0;
}

static Vec3 way_of(Vec3 a, float of_a, Vec3 b, float of_b, float up) {
    return vec3_add(vec3_add(vec3_scale(a, of_a), vec3_scale(b, of_b)), (Vec3){ 0, 0, up });
}

/* her trunk goes with the hand that slides the door */
void sim_house_lean(const Sim *sim, HeroStance *stance) {
    const Dwelling *house = &sim->house;
    if (house->hand > 0) {
        /* recorded of a right hand; without the clips her trunk keeps still */
        const WalkMoment sweep =
            sim->walk ? hero_sweep_at(sim->walk, house_hand_way(house)) : (WalkMoment){ 0 };
        const float share = -side_sign(house_hand_side(house)) * house->hand;
        stance->chest_rad += sweep.chest_yaw * share;
        stance->pelvis_rad += sweep.pelvis_yaw * share;
        stance->lean += LEANS * house->hand;
    }
}
