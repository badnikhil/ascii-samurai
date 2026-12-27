#include "house.h"

#include "fnv.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "skeleton.h"

/* A door of thin cedar with paper and a board at its foot, 0.8 m wide: an estimate. Wood on waxed
 * wood: 0.2 to 0.3 while it slides, 0.4 before (Engineering ToolBox, from memory). */
#define DOOR_KG 7.0f
#define SLIDES_FRICTION 0.24f
#define STICKS_FRICTION 0.38f
#define DOOR_HALF_THICK_M 0.015f
#define SPRINGS_BACK 0.18f /* from its post */
#define STILL_MPS 0.02f
#define COLLIDER_STEP_M 0.05f /* PERF: a collider that moves wakes bodies and the map of the rain */
/* her hand */
#define HAND_MPS 1.45f /* one good push: it runs on for half its way */
#define HAND_N 60.0f    /* the most it pushes with */
#define HAND_N_PER_S 260.0f /* and how fast that grows: first the door sticks */
#define HAND_GAIN 90.0f /* newton for each m/s that the door lacks */
#define HAND_MOVES_M 0.44f /* then her arm is at its end, and the door runs on by itself */
/* She stands beside the way of the leaf, to the east of it, and is not before what opens: her
 * shoulder is so far from the hollow where that is nearest to her. */
#define HOLLOW_ASIDE_M 0.16f
#define REACH_S 0.42f
#define LETS_GO_S 0.40f
/* the hollow for the fingers */
#define HOLLOW_IN_M 0.09f
#define HOLLOW_UP_M 0.92f
#define STANDS_OFF_M 0.40f /* from the door */
/* how near she has to be */
#define DOOR_WITHIN_M 1.25f
#define FIRE_WITHIN_M 1.9f
#define ARRIVED_M 0.05f
#define TURNED_RAD 0.12f
#define GIVES_UP_S 4.0f
/* the picture opens from the moment she steps on the sill */
#define OPENS_IN_S 1.3f
#define LOWERS_IN_S 0.9f
/* so far behind the south wall she is seen over it */
#define BEHIND_WALL_M 0.95f
#define CLEAR_OF_WALL_M 1.05f
#define ON_SILL_M 0.30f

static void begin(Dwelling *house, HouseAct act);
static void choose(Dwelling *house, const HouseGuest *her);
static bool go_on(Dwelling *house, const HouseGuest *her, float dt_s);
static bool has_arrived(const Dwelling *house, const HouseGuest *her);
static void slide(Dwelling *house, const HouseGuest *her, float dt_s);
static bool is_on_sill(const Dwelling *house, Vec3 at);
static float stopped_by_her(const Dwelling *house, const HouseGuest *her);
static Shape door_shape(const Dwelling *house);

void house_build(Dwelling *house, const HousePlan *plan, Colliders *colliders) {
    *house = (Dwelling){ .is_there = true, .plan = *plan, .door = COLLIDER_NONE };
    house_set_door(house, 0, colliders);
}

void house_set_door(Dwelling *house, float open_m, Colliders *colliders) {
    if (house->door != COLLIDER_NONE) {
        colliders_remove(colliders, house->door);
    }
    house->open_m = house->prev_open_m = house->door_at_m = open_m;
    house->door_mps = 0;
    const Shape shape = door_shape(house);
    house->door = colliders_add(colliders, &shape, &SURFACE_WOOD);
}

static Shape door_shape(const Dwelling *house) {
    const HousePlan *plan = &house->plan;
    return shape_wall((Vec3){ plan->door.x - house->open_m, plan->door.y, plan->door.z },
                      (Vec2){ 0.5f * plan->door_m.x, DOOR_HALF_THICK_M }, plan->door_m.y);
}

bool house_step(Dwelling *house, const HouseGuest *her, Colliders *colliders, float dt_s) {
    house->prev_open_m = house->open_m;
    house->prev_hand = house->hand;
    house->prev_within = house->within;
    house->prev_low = house->low;
    house->knock_mps = 0;
    if (!house->is_there) {
        return false;
    }
    const float to = house_is_inside(house, her->at) || is_on_sill(house, her->at) ? 1 : 0;
    house->within += clampf(to - house->within, -dt_s / OPENS_IN_S, dt_s / OPENS_IN_S);
    const float behind_m = her->at.y - house->plan.room.y;
    house->is_near_wall = behind_m < (house->is_near_wall ? CLEAR_OF_WALL_M : BEHIND_WALL_M);
    const float low = house->is_near_wall ? to : 0;
    house->low += clampf(low - house->low, -dt_s / LOWERS_IN_S, dt_s / LOWERS_IN_S);
    if (her->wants && her->is_free && house->act == HOUSE_IDLE) {
        choose(house, her);
    }
    const bool kneels = go_on(house, her, dt_s);
    slide(house, her, dt_s);
    if (fabsf(house->open_m - house->door_at_m) > COLLIDER_STEP_M ||
        (house->door_mps == 0 && house->open_m != house->door_at_m)) {
        colliders_remove(colliders, house->door);
        const Shape shape = door_shape(house);
        house->door = colliders_add(colliders, &shape, &SURFACE_WOOD);
        house->door_at_m = house->open_m;
    }
    return kneels;
}

static void begin(Dwelling *house, HouseAct act) {
    house->act = act;
    house->act_s = 0;
}

/* the door or the fire, whichever is nearer */
static void choose(Dwelling *house, const HouseGuest *her) {
    const HousePlan *plan = &house->plan;
    const bool inside = house_is_inside(house, her->at);
    const float out = inside ? 1.0f : -1.0f;
    const Vec2 at = { her->at.x, her->at.y };
    /* open it goes away from her, shut it comes to her */
    const bool opens = house->open_m < 0.5f * plan->runs_m;
    const float hollow = plan->door.x + 0.5f * plan->door_m.x - HOLLOW_IN_M -
                         (opens ? 0 : house->open_m - HAND_MOVES_M);
    const Vec2 door = { hollow + HOLLOW_ASIDE_M + HALF_SHOULDERS_M,
                        plan->door.y + out * STANDS_OFF_M };
    const Vec2 off = vec2_sub(at, plan->hearth);
    const float to_door_m = vec2_len(vec2_sub(at, door));
    const bool at_fire = inside && vec2_len(off) < FIRE_WITHIN_M;
    if (to_door_m < DOOR_WITHIN_M && !(at_fire && vec2_len(off) - plan->seat_m < to_door_m)) {
        house->opens = opens;
        house->from_inside = inside;
        house->stands = door;
        house->faces_rad = -out * PI_F / 2;
        begin(house, HOUSE_TO_DOOR);
        return;
    }
    if (at_fire) {
        const bool beside = fabsf(off.x) > fabsf(off.y);
        const Vec2 side = beside ? (Vec2){ copysignf(1, off.x), 0 }
                                 : (Vec2){ 0, copysignf(1, off.y) };
        house->stands = vec2_add(plan->hearth, vec2_scale(side, plan->seat_m));
        house->faces_rad = atan2f(-side.y, -side.x);
        begin(house, HOUSE_TO_FIRE);
    }
}

static bool has_arrived(const Dwelling *house, const HouseGuest *her) {
    const Vec2 off = { house->stands.x - her->at.x, house->stands.y - her->at.y };
    return vec2_len(off) < ARRIVED_M &&
           fabsf(remainderf(house->faces_rad - her->heading_rad, TAU_F)) < TURNED_RAD;
}

static bool go_on(Dwelling *house, const HouseGuest *her, float dt_s) {
    house->act_s += dt_s;
    if (her->walks && house->act != HOUSE_IDLE && house->act != HOUSE_LETS_GO) {
        begin(house, house->hand > 0 ? HOUSE_LETS_GO : HOUSE_IDLE);
    }
    float hand = 0;
    switch (house->act) {
    case HOUSE_IDLE: break;
    case HOUSE_TO_DOOR:
    case HOUSE_TO_FIRE:
        if (has_arrived(house, her)) {
            const bool at_fire = house->act == HOUSE_TO_FIRE;
            begin(house, at_fire ? HOUSE_IDLE : HOUSE_REACHES);
            house->pushed_m = 0;
            return at_fire;
        }
        if (house->act_s > GIVES_UP_S) { /* something is in her way */
            begin(house, HOUSE_IDLE);
        }
        break;
    case HOUSE_REACHES:
        hand = shape_smooth(0, REACH_S, house->act_s);
        if (house->act_s >= REACH_S) {
            begin(house, HOUSE_SLIDES);
        }
        break;
    case HOUSE_SLIDES:
        hand = 1;
        house->pushed_m += fabsf(house->door_mps) * dt_s;
        if (house->pushed_m > HAND_MOVES_M || house->act_s > GIVES_UP_S ||
            (house->act_s > REACH_S && house->door_mps == 0)) {
            begin(house, HOUSE_LETS_GO);
        }
        break;
    case HOUSE_LETS_GO:
        hand = 1 - shape_smooth(0, LETS_GO_S, house->act_s);
        if (house->act_s >= LETS_GO_S) {
            begin(house, HOUSE_IDLE);
        }
        break;
    }
    house->hand = hand;
    return false;
}

/* Friction first holds it and then brakes it; her hand pushes until it goes as fast as she wants;
 * at both ends it knocks against a post. */
static void slide(Dwelling *house, const HouseGuest *her, float dt_s) {
    const float weight_n = DOOR_KG * GRAVITY_MPS2, runs_m = house->plan.runs_m;
    float push_n = 0;
    if (house->act == HOUSE_SLIDES) {
        const float to_mps = house->opens ? HAND_MPS : -HAND_MPS;
        const float most_n = fminf(HAND_N_PER_S * house->act_s, HAND_N);
        push_n = clampf(HAND_GAIN * (to_mps - house->door_mps) +
                            copysignf(SLIDES_FRICTION * weight_n, to_mps),
                        -most_n, most_n);
    }
    if (house->door_mps == 0) {
        if (fabsf(push_n) <= STICKS_FRICTION * weight_n) {
            return;
        }
        house->door_mps = copysignf(1e-4f, push_n);
    }
    const float was_mps = house->door_mps;
    float mps = was_mps + push_n / DOOR_KG * dt_s;
    const float brakes_mps = SLIDES_FRICTION * GRAVITY_MPS2 * dt_s;
    mps = fabsf(mps) <= brakes_mps ? 0 : mps - copysignf(brakes_mps, mps);
    const float least_m = stopped_by_her(house, her);
    float open_m = house->open_m + mps * dt_s;
    if (open_m < least_m || open_m > runs_m) {
        open_m = clampf(open_m, fminf(least_m, house->open_m), runs_m);
        house->knock_mps = fabsf(mps);
        mps *= -SPRINGS_BACK;
        mps = fabsf(mps) < STILL_MPS || house->act == HOUSE_SLIDES ? 0 : mps;
    }
    house->open_m = open_m;
    house->door_mps = mps;
}

/* it does not go through her who stands in the doorway */
static float stopped_by_her(const Dwelling *house, const HouseGuest *her) {
    const HousePlan *plan = &house->plan;
    const float edge_m = plan->door.x + 0.5f * plan->door_m.x; /* of the shut door */
    const bool in_way = fabsf(her->at.y - plan->door.y) < her->radius_m + DOOR_HALF_THICK_M &&
                        fabsf(her->at.x - plan->door.x) < 0.5f * plan->door_m.x + her->radius_m;
    return in_way ? clampf(edge_m - (her->at.x - her->radius_m), 0, house->open_m) : 0;
}

bool house_has_her(const Dwelling *house) {
    return house->act != HOUSE_IDLE && house->act != HOUSE_LETS_GO;
}

Vec3 house_grip(const Dwelling *house) {
    const HousePlan *plan = &house->plan;
    const float out = house->from_inside ? 1.0f : -1.0f;
    return (Vec3){ plan->door.x + 0.5f * plan->door_m.x - HOLLOW_IN_M - house->open_m,
                   plan->door.y + out * (DOOR_HALF_THICK_M + 0.03f), plan->door.z + HOLLOW_UP_M };
}

/* the one to the west: it stays before the wall when the way is free */
int32_t house_hand_side(const Dwelling *house) {
    return house->from_inside ? SIDE_RIGHT : SIDE_LEFT;
}

float house_hand_way(const Dwelling *house) {
    const float moved = fminf(house->pushed_m / HAND_MOVES_M, 1);
    return house->opens ? moved : 1 - moved;
}

bool house_is_inside(const Dwelling *house, Vec3 at) {
    const Vec4 room = house->plan.room;
    return house->is_there && at.x > room.x && at.x < room.z && at.y > room.y && at.y < room.w &&
           at.z > house->plan.door.z - 0.3f;
}

/* in the doorway, nearer to it than she stands when she slides the door */
static bool is_on_sill(const Dwelling *house, Vec3 at) {
    const HousePlan *plan = &house->plan;
    return house->open_m > 0.5f * plan->runs_m &&
           fabsf(at.x - plan->door.x) < 0.5f * plan->door_m.x &&
           fabsf(at.y - plan->door.y) < ON_SILL_M && at.z > plan->door.z - 0.3f;
}

uint32_t house_hash(const Dwelling *house) {
    const float state[] = { house->open_m, house->door_mps, house->act_s,    house->pushed_m,
                            house->hand,   house->stands.x, house->stands.y, house->faces_rad,
                            house->within, house->low };
    const uint8_t flags[] = { house->is_there, (uint8_t)house->act, house->opens,
                              house->from_inside };
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state), flags, sizeof flags);
}
