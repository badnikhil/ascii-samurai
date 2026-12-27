#include "villagers.h"

#include <string.h>

#include "hero.h"
#include "physics_constants.h"
#include "villager_company.h"
#include "villager_day.h"
#include "villager_fire.h"
#include "villager_lanterns.h"
#include "villager_load.h"
#include "villager_people.h"
#include "villager_pole.h"
#include "villager_steer.h"

/* So far from her nobody sees them: the camera stands 40 m off at most. */
#define SLEEP_M 90.0f
#define WAKE_M 80.0f
#define NOTICE_M 11.0f /* their heads turn after her */
#define HEAD_TURN_S 0.22f
#define ANSWER_M 9.0f  /* they see her bow */
#define ANSWER_S 0.35f /* a person's time to react to what he did not expect, and some more */
#define AWAY_M 4.0f    /* from a drawn sword */
#define SAFE_M 5.0f
#define PUSH_MPS2 1.6f  /* of the feet, in everyday walking */
#define BRAKES_MPS2 1.2f /* and what is left of it while he also turns aside */
#define BEFORE_HER_M 0.6f /* from her middle to his: he stops here at the latest */
#define CATCH_MPS2 3.0f /* and of those who fight for their balance; both not measured */
#define FELT_MPS 0.35f  /* a jolt that puts them off their stride */
#define STEADY_MPS 0.15f
#define TURN_RADPS 2.5f
#define TURN_LADEN_RADPS 1.0f
#define TURN_AFRAID_RADPS 7.0f
#define TURN_AFRAID_LADEN_RADPS 3.2f
#define FLEES_MPS2 4.0f /* the push of feet that run for it */
#define TURNS_FROM_MPS 0.03f /* the first steps of the slowest, before they have turned, are 0.08 */
#define TURN_EASE_S 0.25f
#define STOOP_S 1.1f
#define RISES_LADEN_S 1.7f /* with 28 kg on the shoulder */
#define BOW_RAD 0.62f
#define GREETS_M 3.4f  /* she passes so near: he bows by himself, */
#define GREETS_S 75.0f /* and not again for so long */
#define SEATED_HIPS_M 0.10f /* the hip joints over the seat */
#define SEATED_BACK_M 0.46f
#define SITS_LEAN_RAD 0.55f
#define LIGHTING_MPS 1.0f /* he wants to be done before it is dark */
#define JUMP_DAYS (0.25 / 24) /* so much in a step is no passing of time */
#define CLIMBS_M 0.45f
#define CLIMBS_MPS 0.7f
#define SPREAD 0.03f /* of the stature, from one to the next */
#define HEAD_TURN_MAX_RAD (PI_F / 3)

static void sleep_or_wake(Villagers *all, Villager *v, const VillagersAround *around);
static void put_in_place(Villagers *all, Villager *v, const VillagersAround *around);
static void pose_at_once(Villager *v, const VillagersAround *around);
static void keep_body(Villager *v, const VillagersAround *around);
static void make_up_for(Villagers *all, Villager *v, const VillagersAround *around);
static void notice_her(Villager *v, const VillagersAround *around);
static void choose_next(Villagers *all, Villager *v);
static void look_about(Villagers *all, Villager *v, const VillagersAround *around);
static Vec2 wanted(const Villagers *all, Villager *v, const VillagersAround *around);
static Vec2 not_into_her(const Villager *v, const HerSigns *her, Vec2 vel);
static float pace_mps(const Villager *v);
static void sit_down(Villager *v, const VillagersAround *around);
static void turn(const Villagers *all, Villager *v, const VillagersAround *around, Vec2 vel);
static HeroMotion motion_of(const Villager *v);

float villager_mass_kg(VillagerKind kind) {
    return VILLAGER_PEOPLE[kind].mass_kg + VILLAGER_PEOPLE[kind].load_kg;
}

void villagers_init(Villagers *v, uint32_t seed) {
    memset(v, 0, sizeof *v);
    rng_seed(&v->rng, seed);
}

bool villagers_add(Villagers *all, const VillagerSpawn *spawn, const VillagersAround *around) {
    if (all->count == VILLAGERS_MAX) {
        return false;
    }
    const VillagerPerson *who = &VILLAGER_PEOPLE[spawn->kind];
    Villager *v = &all->all[all->count];
    memset(v, 0, sizeof *v);
    const float stature_m = who->stature_m * (1 + rng_range(&all->rng, -SPREAD, SPREAD));
    static const VillagerTool ALWAYS[VILLAGER_KINDS] = {
        TOOL_STICK, TOOL_PACK, TOOL_POLE, TOOL_STICK, TOOL_NONE, TOOL_NONE
    };
    v->kind = spawn->kind;
    v->tool = ALWAYS[v->kind];
    v->build = body_build_scaled(&HER_BUILD, stature_m / STATURE_M);
    v->build.half_shoulders_m *= who->shoulders;
    v->build.half_hips_m *= who->hips;
    v->build.step = who->step;
    v->body = (Entity){ .radius_m = who->radius_m, .height_m = stature_m, .wade_depth_m = 0.5f,
                         .step_m = CLIMBS_M,
                         .climb_mps = CLIMBS_MPS };
    const Vec2 at = spawn->at_m;
    entity_place(&v->body,
                 (Vec3){ at.x, at.y, terrain_height(around->ground.terrain, at.x, at.y) });
    v->body.grounded = true;
    v->set_out = v->body;
    v->heading_rad = v->facing_rad = spawn->heading_rad;
    v->path = spawn->path;
    v->along = rng_unit(&all->rng) < 0.5f ? 1 : -1;
    v->next = villager_nearest_point(&spawn->path, at);
    v->answer_s = -1;
    v->left_s = rng_range(&all->rng, 1, 6);
    v->id = hero_body_add(around->bodies, &v->body, villager_mass_kg(v->kind));
    if (v->id == BODY_NONE) {
        return false;
    }
    pose_at_once(v, around);
    all->count++;
    if (spawn->house > 0) {
        villager_day_begin(all, v, spawn->house - 1, around);
        put_in_place(all, v, around);
    }
    return true;
}

void villagers_walk(Villagers *all, const VillagersAround *around) {
    const float dt_s = around->dt_s;
    const bool jumped = fabs(around->calendar_day - all->calendar_day) > JUMP_DAYS;
    all->calendar_day = around->calendar_day;
    if (around->village && around->village->is_there) {
        villagers_keep_lanterns(all, around, jumped);
    }
    for (int32_t i = 0; jumped && i < all->count; i++) { /* nobody holds the place he had */
        VillagerDay *day = &all->all[i].day;
        day->stage = day->stage == DAY_NONE ? DAY_NONE : DAY_INSIDE;
    }
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        if (jumped && v->day.stage != DAY_NONE) {
            put_in_place(all, v, around);
        }
        sleep_or_wake(all, v, around);
        if (v->sleeps) {
            v->slept_s += dt_s;
            continue;
        }
        if (v->day.stage != DAY_NONE) {
            villager_day_decide(all, v, around);
            keep_body(v, around);
        }
        if (villager_is_in(v)) {
            continue;
        }
        notice_her(v, around);
        villager_mind_fire(v, around);
        look_about(all, v, around);
        villager_company_step(all, v, around);
        v->left_s -= dt_s;
        if (v->left_s <= 0 && v->does < VILLAGER_BACKS_OFF && v->day.stage == DAY_NONE) {
            choose_next(all, v);
        }
        const Vec2 aim = not_into_her(v, &around->her, wanted(all, v, around));
        const Vec2 was = v->vel_mps, miss = vec2_sub(aim, was);
        const float gap = vec2_len(miss);
        const float most = (v->does == VILLAGER_STUMBLES     ? CATCH_MPS2
                            : v->does == VILLAGER_FEARS_FIRE ? FLEES_MPS2
                                                             : PUSH_MPS2) *
                           dt_s;
        v->vel_mps = gap > most ? vec2_add(v->vel_mps, vec2_scale(miss, most / gap)) : aim;
        v->accel_mps2 = vec2_scale(vec2_sub(v->vel_mps, was), 1 / dt_s);
        turn(all, v, around, v->vel_mps);
        const float down = v->does == VILLAGER_WORKS && vec2_len(v->vel_mps) < HERO_STILL_MPS;
        const float rises_s = v->tool == TOOL_POLE ? RISES_LADEN_S : STOOP_S;
        v->stoop = clampf(v->stoop + (down > 0 ? dt_s / STOOP_S : -dt_s / rises_s), 0, 1);
        v->body.vel.x = v->vel_mps.x;
        v->body.vel.y = v->vel_mps.y;
        v->set_out = v->body;
        v->on_ground = !villager_day_through_door(v, around);
        if (v->on_ground) {
            entity_step(&v->body, &around->ground, dt_s);
        }
        if (v->id != BODY_NONE) {
            hero_body_carry((HeroBody){ around->bodies, v->id }, &v->body, dt_s);
        }
    }
}

/* A jolt is what the others did to him, not a wall: his own way is counted before it. */
void villagers_feel(Villagers *all, const VillagersAround *around) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        if (v->sleeps || v->id == BODY_NONE) {
            continue;
        }
        const Vec2 meant = { v->body.vel.x, v->body.vel.y };
        const HeroSetOut from = { v->set_out, around->ground, around->dt_s };
        hero_body_feel((HeroBody){ around->bodies, v->id }, &v->body, &from);
        const Vec2 vel = { v->body.vel.x, v->body.vel.y };
        const Vec2 jolt = vec2_sub(vel, meant);
        v->accel_mps2 = vec2_add(v->accel_mps2, vec2_scale(jolt, 1 / around->dt_s));
        const float push = vec2_len(v->accel_mps2);
        if (push > GRAVITY_MPS2) {
            v->accel_mps2 = vec2_scale(v->accel_mps2, GRAVITY_MPS2 / push);
        }
        if (vec2_len(jolt) > FELT_MPS) {
            v->does = VILLAGER_STUMBLES;
            v->bow.hold_s = 0;
        }
        v->vel_mps = vel;
    }
}

void villagers_pose(Villagers *all, const VillagersAround *around) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        const VillagerPerson *who = &VILLAGER_PEOPLE[v->kind];
        if (v->sleeps || villager_is_in(v)) {
            continue;
        }
        const float down = v->stoop * v->stoop * (3 - 2 * v->stoop);
        /* as she with the basket does */
        const bool picks = v->tool == TOOL_NONE && v->kind != VILLAGER_CHILD;
        const VillagerPerson *as = picks ? &VILLAGER_PEOPLE[VILLAGER_WOMAN] : who;
        const float work_bow_rad = as->work_bow_rad, work_sink_m = as->work_sink_m;
        v->gait.stance = (HeroStance){
            .lean = who->lean,
            .sink_m = who->sink_m + work_sink_m * down,
            .steady = v->tool == TOOL_POLE || v->tool == TOOL_BROOM ? 0.8f : 0,
            .chest_rad = villager_work_twist_rad(v),
            .bow_rad = fmaxf(hero_bow_rad(&v->bow, BOW_RAD * who->bow), work_bow_rad * down) +
                       villager_work_bow_rad(v) + villager_nod_rad(v),
        };
        villager_fire_stance(v, &v->gait.stance);
        sit_down(v, around);
        const HeroMotion motion = motion_of(v);
        /* in the doorway the floor is where he is, whatever the walls and the land there */
        const bool in_door = v->day.stage == DAY_IN || v->day.stage == DAY_OUT;
        const EntitySurroundings under = { around->ground.terrain,
                                           in_door && !v->on_ground ? NULL
                                                                    : around->ground.colliders };
        v->gait.walk = around->walk;
        hero_gait_step(&v->gait, &motion, &under, around->dt_s);
        villager_load_step(v, around->ground.terrain, around->dt_s);
        villager_fire_arms(v);
    }
}

/* the hips go back and down on to the seat, the trunk forward over the feet on the way */
static void sit_down(Villager *v, const VillagersAround *around) {
    if (v->day.sit <= 0) {
        return;
    }
    const float part = v->day.sit * v->day.sit * (3 - 2 * v->day.sit);
    const float up_m = around->ways->spot[v->day.spot].seat_m + SEATED_HIPS_M - v->body.pos.z;
    HeroStance *stance = &v->gait.stance;
    stance->sink_m += (v->build.hip_m - up_m) * part;
    stance->back_m = SEATED_BACK_M * part;
    stance->lean = 0.05f;
    stance->bow_rad += SITS_LEAN_RAD * sinf(PI_F * part);
}

static void sleep_or_wake(Villagers *all, Villager *v, const VillagersAround *around) {
    const float far_m = around->her.is_there ? villager_way_to(v, around->her.pos).m : 0;
    if (!v->sleeps && far_m > SLEEP_M) {
        v->sleeps = true;
        v->slept_s = 0;
        v->body.vel = (Vec3){ 0, 0, 0 };
        v->vel_mps = (Vec2){ 0, 0 };
        v->body.prev = v->body.pos;
        if (v->id != BODY_NONE) {
            hero_body_carry((HeroBody){ around->bodies, v->id }, &v->body, around->dt_s);
        }
    } else if (v->sleeps && far_m < WAKE_M) {
        if (v->day.stage != DAY_NONE) {
            v->sleeps = false;
            put_in_place(all, v, around);
        } else {
            make_up_for(all, v, around);
        }
    }
}

/* one who has a day, where the hour has him, with everything at rest */
static void put_in_place(Villagers *all, Villager *v, const VillagersAround *around) {
    villager_day_place(all, v, around);
    v->stoop = v->does == VILLAGER_WORKS ? 1 : 0;
    v->bow = (HeroBow){ 0 };
    v->answer_s = -1;
    v->set_out = v->body;
    keep_body(v, around);
    pose_at_once(v, around);
}

/* in the pool of bodies as long as he is out of doors */
static void keep_body(Villager *v, const VillagersAround *around) {
    if (villager_is_in(v) && v->id != BODY_NONE) {
        bodies_remove(around->bodies, v->id);
        v->id = BODY_NONE;
    } else if (!villager_is_in(v) && v->id == BODY_NONE) {
        v->id = hero_body_add(around->bodies, &v->body, villager_mass_kg(v->kind));
        v->body.prev = v->body.pos;
        pose_at_once(v, around);
    }
}

static void pose_at_once(Villager *v, const VillagersAround *around) {
    const HeroMotion motion = motion_of(v);
    hero_gait_stand_as(&v->gait, &v->build, &motion, &around->ground);
    villager_load_take(v, around->ground.terrain);
}

/* What he did while nobody looked, an occupation at a time, then he stands where that led him. */
static void make_up_for(Villagers *all, Villager *v, const VillagersAround *around) {
    float left_s = v->slept_s;
    Vec2 at = { v->body.pos.x, v->body.pos.y };
    while (left_s > 0) {
        const float this_s = fminf(left_s, fmaxf(v->left_s, 0));
        float go_m = v->does == VILLAGER_WALKS ? this_s * VILLAGER_PEOPLE[v->kind].pace_mps : 0;
        while (go_m > 0) {
            const Vec2 to = v->path.points[v->next], miss = vec2_sub(to, at);
            const float gap_m = vec2_len(miss);
            if (gap_m > go_m) {
                at = vec2_add(at, vec2_scale(miss, go_m / gap_m));
                v->heading_rad = atan2f(miss.y, miss.x);
                break;
            }
            at = to;
            go_m -= fmaxf(gap_m, 0.01f); /* two points in one place must not hold him for ever */
            villager_next_point(v);
        }
        left_s -= this_s;
        v->left_s -= this_s;
        if (left_s > 0) {
            choose_next(all, v);
        }
    }
    v->sleeps = false;
    v->facing_rad = v->heading_rad;
    v->bow = (HeroBow){ 0 };
    entity_place(&v->body,
                 (Vec3){ at.x, at.y, terrain_height(around->ground.terrain, at.x, at.y) });
    v->body.grounded = true;
    pose_at_once(v, around);
}

/* the sword first, then his balance, then manners */
static void notice_her(Villager *v, const VillagersAround *around) {
    const HerSigns *her = &around->her;
    const float far_m = her->is_there ? villager_way_to(v, her->pos).m : INFINITY;
    if (v->does == VILLAGER_STUMBLES) {
        if (vec2_len(v->vel_mps) > STEADY_MPS) {
            return;
        }
        v->does = VILLAGER_STANDS;
        v->left_s = 2;
    }
    if (her->armed && far_m < AWAY_M) {
        v->does = VILLAGER_BACKS_OFF;
    } else if (v->does == VILLAGER_BACKS_OFF && (!her->armed || far_m > SAFE_M + 3)) {
        v->does = VILLAGER_STANDS;
        v->left_s = 3;
    }
    const bool can_greet = v->day.stage == DAY_WAY || (v->day.stage == DAY_THERE && !v->day.sit);
    const bool passes = can_greet && far_m < GREETS_M && v->day.greet_s <= 0 && !her->armed;
    if ((her->bows || passes) && far_m < ANSWER_M && v->answer_s < 0 && v->bow.depth <= 0 &&
        v->does < VILLAGER_BACKS_OFF) {
        v->answer_s = ANSWER_S;
        v->day.greet_s = GREETS_S;
        v->does = VILLAGER_STANDS;
        v->left_s = fmaxf(v->left_s, 4);
    }
    /* he turns to her first, and does not bow to the air beside her */
    const float off = far_m < ANSWER_M ? villager_way_to(v, her->pos).to.x * cosf(v->heading_rad) +
                                             villager_way_to(v, her->pos).to.y * sinf(v->heading_rad)
                                       : 1;
    if (v->answer_s >= 0 && (v->answer_s > around->dt_s || off > 0.9f)) {
        v->answer_s -= around->dt_s;
        if (v->answer_s < 0) {
            hero_bow_begin(&v->bow);
        }
    }
    hero_bow_step(&v->bow, v->does == VILLAGER_STANDS, around->dt_s);
}

static void choose_next(Villagers *all, Villager *v) {
    const float dice = rng_unit(&all->rng);
    if (v->does != VILLAGER_WALKS && v->path.count > 1 && dice < 0.65f) {
        v->does = VILLAGER_WALKS;
        v->left_s = rng_range(&all->rng, 12, 45);
    } else if (v->does != VILLAGER_WORKS && dice < 0.85f) {
        v->does = VILLAGER_WORKS;
        v->left_s = rng_range(&all->rng, 5, 12);
    } else {
        v->does = VILLAGER_STANDS;
        v->left_s = rng_range(&all->rng, 3, 9);
    }
}

static void look_about(Villagers *all, Villager *v, const VillagersAround *around) {
    v->look_left_s -= around->dt_s;
    if (v->look_left_s <= 0) {
        const float most = v->does == VILLAGER_STANDS ? HEAD_TURN_MAX_RAD : 0.3f;
        v->look_left_s = rng_range(&all->rng, 1.2f, 4);
        v->look_rad = rng_range(&all->rng, -most, most);
    }
}

static float pace_mps(const Villager *v) {
    const VillagerPerson *who = &VILLAGER_PEOPLE[v->kind];
    if (v->tool == TOOL_POLE) {
        return who->pace_mps * (villager_pail_fill(v) > 0.5f ? 1 : 1.18f);
    }
    const float walks = v->tool == TOOL_TAPER || v->tool == TOOL_SNUFFER ? LIGHTING_MPS
                                                                         : who->pace_mps;
    return v->day.runs && v->day.stage == DAY_WAY ? who->run_mps : walks;
}

/* over the ground, before his feet limit it */
static Vec2 wanted(const Villagers *all, Villager *v, const VillagersAround *around) {
    const VillagerWay her = villager_way_to(v, around->her.pos);
    if (v->does == VILLAGER_STUMBLES) {
        return (Vec2){ 0, 0 };
    }
    if (v->does == VILLAGER_FEARS_FIRE) {
        return villager_with_room(all, v, around->her.is_there ? &around->her : NULL,
                                  villager_from_fire(v));
    }
    if (v->does == VILLAGER_BACKS_OFF) {
        const Vec2 off = vec2_scale(her.to, her.m < SAFE_M ? -BACK_MPS : 0);
        return villager_with_room(all, v, NULL, off);
    }
    if (v->day.stage != DAY_NONE) {
        const float pace = pace_mps(v);
        const Vec2 way = v->bow.depth <= 0 && v->answer_s < 0
                             ? vec2_scale(villager_day_way(v, around), pace)
                             : (Vec2){ 0, 0 };
        const bool keeps = v->day.stage == DAY_IN || v->day.stage == DAY_OUT || v->day.sit > 0;
        const HerSigns *near = around->her.is_there ? &around->her : NULL;
        return keeps ? way : villager_with_room(all, v, near, way);
    }
    Vec2 vel = { 0, 0 };
    if (v->does == VILLAGER_WALKS && v->bow.depth <= 0 && v->stoop <= 0) {
        const Vec2 on = { cosf(v->heading_rad), sinf(v->heading_rad) };
        const Vec3 at = v->body.pos;
        const Terrain *t = around->ground.terrain;
        const float rise = terrain_height(t, at.x + 0.5f * on.x, at.y + 0.5f * on.y) -
                           terrain_height(t, at.x - 0.5f * on.x, at.y - 0.5f * on.y);
        vel = villager_along_path(v, VILLAGER_PEOPLE[v->kind].pace_mps * hero_slope_factor(rise));
    }
    return villager_with_room(all, v, around->her.is_there ? &around->her : NULL, vel);
}

/* Towards her no faster than his feet can still stop: nobody pushes her about. */
static Vec2 not_into_her(const Villager *v, const HerSigns *her, Vec2 vel) {
    if (!her->is_there) {
        return vel;
    }
    const VillagerWay way = villager_way_to(v, her->pos);
    const float may_mps = sqrtf(2 * BRAKES_MPS2 * fmaxf(way.m - BEFORE_HER_M, 0));
    const float over_mps = fmaxf(vec2_dot(vel, way.to) - may_mps, 0);
    return vec2_sub(vel, vec2_scale(way.to, over_mps));
}

static void turn(const Villagers *all, Villager *v, const VillagersAround *around, Vec2 vel) {
    const float dt_s = around->dt_s, looked = remainderf(v->facing_rad - v->heading_rad, TAU_F);
    const HerSigns *her = &around->her;
    const VillagerWay way = villager_way_to(v, her->pos);
    const float to_her = atan2f(way.to.y, way.to.x);
    const bool sees_other = v->looks_at > 0;
    const bool fears = v->does == VILLAGER_FEARS_FIRE;
    const VillagerWay to_fire =
        villager_way_to(v, (Vec3){ v->fright.fire_m.x, v->fright.fire_m.y, 0 });
    const VillagerWay look =
        fears        ? to_fire
        : sees_other ? villager_way_to(v, all->all[v->looks_at - 1].body.pos) : way;
    const bool heeds = v->does == VILLAGER_BACKS_OFF || v->answer_s >= 0 || v->bow.depth > 0;
    float heading = v->heading_rad;
    if (fears) {
        const bool runs = v->fright.runs && v->fright.startles_s <= 0;
        const Vec2 ahead = runs && vec2_len(v->fright.way) > 0 ? v->fright.way : to_fire.to;
        heading = v->day.sit > 0 ? heading : atan2f(ahead.y, ahead.x);
    } else if (heeds && v->day.sit <= 0) {
        heading = to_her;
    } else if (villager_day_heading(v, around, &heading)) {
        /* he stands to his work */
    } else if (v->does == VILLAGER_WALKS && vec2_len(vel) > TURNS_FROM_MPS) {
        heading = atan2f(vel.y, vel.x);
    }
    const float gap = remainderf(heading - v->heading_rad, TAU_F);
    /* with a pail at each end of a long pole one comes round slowly, or the water is gone */
    const bool is_laden = v->tool == TOOL_POLE;
    const float calm = is_laden ? TURN_LADEN_RADPS : TURN_RADPS;
    const float afraid = is_laden ? TURN_AFRAID_LADEN_RADPS : TURN_AFRAID_RADPS;
    const float most = fears ? afraid : calm;
    const float rate = clampf(gap / (fears ? 0.4f * TURN_EASE_S : TURN_EASE_S), -most, most);
    v->turn_radps = rate;
    v->heading_rad = remainderf(v->heading_rad + rate * dt_s, TAU_F);
    const float off = remainderf(atan2f(look.to.y, look.to.x) - v->heading_rad, TAU_F);
    const bool sees = fears || sees_other || (her->is_there && way.m < NOTICE_M);
    const bool follows = (sees && fabsf(off) < 0.6f * PI_F) || (heeds && !sees_other);
    const float goal = follows ? clampf(off, -HEAD_TURN_MAX_RAD, HEAD_TURN_MAX_RAD) : v->look_rad;
    v->facing_rad = v->heading_rad + looked + (goal - looked) * fminf(dt_s / HEAD_TURN_S, 1);
}

static HeroMotion motion_of(const Villager *v) {
    return (HeroMotion){ .pos = v->body.pos,
                         .vel = v->body.vel,
                         .facing_rad = v->facing_rad,
                         .grounded = v->body.grounded,
                         .accel_mps2 = v->accel_mps2,
                         .heading_rad = v->heading_rad,
                         .turn_radps = v->turn_radps };
}
