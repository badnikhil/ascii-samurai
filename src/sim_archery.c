#include "archery.h"

#include "fnv.h"
#include "sim.h"
#include "sim_arrows.h"
#include "sim_grass_fire.h"
#include "sim_jars.h"
#include "village_posts.h"

#define DEG (PI_F / 180)
#define FACES_RIGHT_OF_MARK (45 * DEG) /* the way she is turned; hips and breast do the rest */
#define TURNS_RADPS 5.0f
#define LEAST_DRAWN_M 0.42f /* let go sooner she still draws so far: a weak shot */
#define WATCHED_S 1.6f

/* where she aims by herself: at the nearest thing worth it, as seen from the way she is turned */
#define SEES_MARKS_M 60.0f
#define SEES_MARKS_RAD (14 * DEG)
#define LEAST_MARK_M 3.0f
#define AIMS_AHEAD_M 27.0f /* with nothing there: at the ground so far off */
#define LEAD_ROUNDS 3
#define ARRIVES_WITH 0.96f /* of its speed, on the mean of its way */
#define BREAST_UP_M 1.42f /* from there the arrow sets out, before she has raised the bow */
#define ASIDE_RADPS (14 * DEG)
#define FARTHER_RADPS (9 * DEG)
#define OFF_MOST_RAD (35 * DEG)

#define FLAME_NEAR_M 1.9f
#define LAMP_LOW_M 0.27f /* its open lower end, under the flame */
#define FIRE_UP_M 0.18f
#define GRASS_FLAME_UP_M 0.35f
#define BURNS_LEAST 0.2f
#define STANDS_OFF_FLAME_M 1.25f
#define STANDS_OFF_ARROW_M 0.52f
#define ARROW_NEAR_M 1.6f
#define ARROW_LOW_M 0.35f /* over her feet: lower she would have to kneel */
#define ARROW_HIGH_M 1.9f
#define STEPS_MPS 1.0f

static bool may_have_it(const Sim *sim);
static void go_on(Archery *archery, ArcheryDoes does);
static void read_keys(Sim *sim, const Input *in);
static void begin_to_aim(Sim *sim, const Input *in);
static void aim_at_ground(Sim *sim);
static bool find_mark(const Sim *sim, Vec2 aim, Vec3 *out);
static void aim_on(Sim *sim, const Input *in);
static bool find_flame(const Sim *sim, Vec3 *out);
static bool begin_to_pull(Sim *sim);
static void stand_off(Sim *sim, Vec3 at, float far_m);
static void turn_to(Sim *sim, float to_rad);
static void next_of(Sim *sim);

static Vec3 her_feet(const Sim *sim) {
    return sim->world.ents[sim->hero_entity].pos;
}

Input sim_archery_decide(Sim *sim, const Input *in) {
    Archery *archery = &sim->archery;
    Input hers = *in;
    if (sim->hero_entity == SIM_NO_HERO || !archery->is_worn) {
        return hers;
    }
    archery->rides = ride_carries(&sim->ride);
    archery->since_s += SIM_DT_S;
    archery->burns_s = fmaxf(archery->burns_s - SIM_DT_S, 0);
    archery->watch_s = fmaxf(archery->watch_s - SIM_DT_S, 0);
    const bool wants_hands = in->pressed[ACT_ATTACK] || in->pressed[ACT_CALL_RAIN] ||
                             in->pressed[ACT_SIT] || in->pressed[ACT_BOW];
    if (archery->does != ARCHERY_AWAY && archery->does != ARCHERY_PUTS &&
        (!may_have_it(sim) || wants_hands)) {
        archery->has_arrow = false; /* back into the quiver */
        go_on(archery, ARCHERY_PUTS);
    }
    read_keys(sim, in);
    next_of(sim);
    if (archery->does == ARCHERY_AWAY) {
        archery_pose_step(archery, &sim->gait.body, SIM_DT_S);
        return hers;
    }
    aim_on(sim, in);
    archery_pose_step(archery, &sim->gait.body, SIM_DT_S);
    hers.pressed[ACT_THROW] = hers.released[ACT_THROW] = hers.held[ACT_THROW] = false;
    hers.pressed[ACT_INTERACT] = hers.held[ACT_INTERACT] = false;
    hers.pressed[ACT_ATTACK] = hers.pressed[ACT_CALL_RAIN] = hers.held[ACT_CALL_RAIN] = false;
    hers.pressed[ACT_SIT] = hers.pressed[ACT_BOW] = false;
    const bool walks = archery->does == ARCHERY_READY || archery->does == ARCHERY_TAKES ||
                       archery->does == ARCHERY_PUTS;
    if (!walks) {
        hers.move = (Vec2){ 0, 0 };
        hers.pressed[ACT_JUMP] = false;
    }
    return hers;
}

/* both hands are free, and she stands on the ground or sits in the saddle */
static bool may_have_it(const Sim *sim) {
    return sim->sword.move == MOVE_SHEATHED && !sim->sit.sits && !sim->duel.runs &&
           !sim->exchange.runs && !sim->swim.floats &&
           (!ride_carries(&sim->ride) || ride_can_shoot(&sim->ride)) &&
           sim->skim.does == SKIM_IDLE && !whetstone_runs(&sim->whetstone) &&
           sim->kneel.state == KNEEL_NOT;
}

static void go_on(Archery *archery, ArcheryDoes does) {
    archery->does = does;
    archery->since_s = 0;
}

static void read_keys(Sim *sim, const Input *in) {
    Archery *archery = &sim->archery;
    if (in->pressed[ACT_ARCHERY] && archery->does == ARCHERY_AWAY && may_have_it(sim)) {
        go_on(archery, ARCHERY_TAKES);
    } else if (in->pressed[ACT_ARCHERY] && archery->does == ARCHERY_READY) {
        archery->has_arrow = false;
        go_on(archery, ARCHERY_PUTS);
    } else if (in->pressed[ACT_THROW] && archery->does == ARCHERY_READY) {
        begin_to_aim(sim, in);
        go_on(archery, archery->has_arrow ? ARCHERY_SETS : ARCHERY_FETCHES);
    } else if (in->pressed[ACT_INTERACT] && archery->does == ARCHERY_READY) {
        archery->wants_fire = find_flame(sim, &archery->flame);
        if (archery->wants_fire) {
            stand_off(sim, archery->flame, STANDS_OFF_FLAME_M);
            go_on(archery, archery->has_arrow ? ARCHERY_KINDLES : ARCHERY_FETCHES);
        } else if (!archery->has_arrow && begin_to_pull(sim)) {
            go_on(archery, ARCHERY_PULLS);
        }
    }
    archery->has_let_go |= !in->held[ACT_THROW];
}

/* what follows by itself when its time is over */
static void next_of(Sim *sim) {
    Archery *archery = &sim->archery;
    const float since_s = archery->since_s;
    switch (archery->does) {
    case ARCHERY_AWAY:
    case ARCHERY_READY: break;
    case ARCHERY_TAKES:
        if (since_s >= ARCHERY_TAKE_S) {
            go_on(archery, ARCHERY_READY);
        }
        break;
    case ARCHERY_FETCHES:
        if (since_s >= ARCHERY_GRASP_S && !archery->has_arrow) {
            archery->has_arrow = true;
            archery->burns_s = 0;
        }
        if (since_s >= ARCHERY_FETCH_S) {
            go_on(archery, archery->wants_fire ? ARCHERY_KINDLES : ARCHERY_SETS);
        }
        break;
    case ARCHERY_KINDLES:
        if (since_s >= ARCHERY_KINDLE_S - 0.35f && archery->wants_fire) {
            archery->wants_fire = false;
            archery->burns_s = ARROW_BURNS_S;
        }
        if (since_s >= ARCHERY_KINDLE_S) {
            go_on(archery, ARCHERY_READY);
        }
        break;
    case ARCHERY_SETS:
        if (since_s >= ARCHERY_SET_S) {
            go_on(archery, ARCHERY_DRAWS);
        }
        break;
    case ARCHERY_DRAWS:
        if (archery->has_let_go && archery->pose.string_m.at >= LEAST_DRAWN_M) {
            go_on(archery, ARCHERY_LOOSES);
        }
        break;
    case ARCHERY_LOOSES:
        if (since_s >= ARCHERY_LOOSE_S) {
            go_on(archery, ARCHERY_READY);
        }
        break;
    case ARCHERY_PULLS:
        if (since_s >= ARCHERY_PULL_GRASP_S && !archery->has_arrow && since_s < 1) {
            archery->has_arrow = true;
            archery->burns_s = 0;
            sim->arrows.all[archery->pulls].state = ARROW_NONE;
        }
        if (since_s >= ARCHERY_PULL_S) {
            archery->has_arrow = false;
            go_on(archery, ARCHERY_READY);
        }
        break;
    case ARCHERY_PUTS:
        if (since_s >= ARCHERY_TAKE_S) {
            go_on(archery, ARCHERY_AWAY);
        }
        break;
    }
}

static void begin_to_aim(Sim *sim, const Input *in) {
    Archery *archery = &sim->archery;
    archery->aim = in->aim;
    archery->off_rad = (Vec2){ 0, 0 };
    archery->has_let_go = archery->keys_are_free = false;
    archery->wants_fire = false;
    archery->has_mark = find_mark(sim, in->aim, &archery->mark);
    if (!archery->has_mark) {
        aim_at_ground(sim);
    }
}

static void aim_at_ground(Sim *sim) {
    Archery *archery = &sim->archery;
    const Vec3 feet = her_feet(sim);
    const Vec2 at = { feet.x + AIMS_AHEAD_M * archery->aim.x, feet.y + AIMS_AHEAD_M * archery->aim.y };
    archery->mark = (Vec3){ at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
}

typedef struct {
    Vec3 from;
    Vec2 aim;
    float off_rad; /* of the best so far */
    Vec3 *best;
} MarkSearch;

static void look_at(MarkSearch *search, Vec3 at) {
    const Vec2 to = { at.x - search->from.x, at.y - search->from.y };
    const float far_m = vec2_len(to);
    const float off_rad = acosf(clampf(vec2_dot(vec2_norm(to), search->aim), -1, 1));
    if (far_m > LEAST_MARK_M && far_m < SEES_MARKS_M && off_rad < search->off_rad) {
        search->off_rad = off_rad;
        *search->best = at;
    }
}

/* the slope on her side of each roof of thatch that is not on fire yet */
static void look_at_roofs(const Sim *sim, MarkSearch *search) {
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const House *house = &sim->village.houses[i];
        const float deep_m = house->walls.half_m.y + house->eave_out_m;
        const Vec2 her = plot_to_local(&house->walls, (Vec2){ search->from.x, search->from.y });
        if (house->kind != HOUSE_STORE && !sim->roof_fires.all[i].has_burnt) {
            look_at(search, roof_place(house, (Vec2){ 0, copysignf(0.5f * deep_m, her.y) }));
        }
    }
}

/* the straw targets, jars with something in them, and the cords that lanterns hang by; with a burning tip roofs too */
static bool find_mark(const Sim *sim, Vec2 aim, Vec3 *out) {
    const Village *village = &sim->village;
    MarkSearch search = { her_feet(sim), aim, SEES_MARKS_RAD, out };
    for (int32_t i = 0; i < village->prop_count; i++) {
        if (village->props[i].what == &VILLAGE_STRAW_TARGET && !sim->wood.props_cut[i]) {
            const Vec2 at = village->props[i].plot.at_m;
            const float ground_m = terrain_height(&sim->terrain, at.x, at.y);
            look_at(&search, (Vec3){ at.x, at.y, ground_m + VILLAGE_TARGET_UP_M });
        }
        Vec3 jar;
        if (sim_jars_mark(sim, i, &jar)) {
            look_at(&search, jar);
        }
    }
    for (int32_t i = 0; i < village->post_count; i++) {
        if (!sim->wood.props_cut[village->posts[i].prop]) {
            const Vec3 hook = village_post_hook(&village->posts[i], &sim->terrain);
            look_at(&search, (Vec3){ hook.x, hook.y, hook.z - 0.5f * VILLAGE_LANTERN_CORD_M });
        }
    }
    if (sim->archery.burns_s > 0) {
        look_at_roofs(sim, &search);
    }
    return search.off_rad < SEES_MARKS_RAD;
}

/* wind over her head: what the arrow will meet, as far as she can tell */
static Vec2 wind_here(const Sim *sim, Vec3 at) {
    return vec2_scale(wind_at_ref(&sim->wind, at.x, at.y),
                      wind_height_factor(BREAST_UP_M, WIND_ROUGHNESS_SHORT_GRASS_M));
}

/* The way of the arrow, for the string as it is at full draw, and she turned to it. */
static void aim_on(Sim *sim, const Input *in) {
    Archery *archery = &sim->archery;
    const ArcheryDoes does = archery->does;
    if (does == ARCHERY_KINDLES || (does == ARCHERY_FETCHES && archery->wants_fire) ||
        does == ARCHERY_PULLS) {
        const Vec3 at = does == ARCHERY_PULLS ? archery->mark : archery->flame;
        const Vec3 feet = her_feet(sim);
        /* it is her right hand that goes there */
        turn_to(sim, atan2f(at.y - feet.y, at.x - feet.x) + 20 * DEG);
        return;
    }
    if (does != ARCHERY_FETCHES && does != ARCHERY_SETS && does != ARCHERY_DRAWS &&
        does != ARCHERY_LOOSES) {
        const float heading = sim->hero.heading_rad;
        archery->way = (Vec3){ cosf(heading), sinf(heading), 0 };
        return;
    }
    archery->keys_are_free |= vec2_len(in->move) == 0;
    if (archery->keys_are_free && does != ARCHERY_LOOSES) {
        const Vec2 left = { -archery->aim.y, archery->aim.x };
        archery->off_rad.x += ASIDE_RADPS * SIM_DT_S * vec2_dot(in->move, left);
        archery->off_rad.y += FARTHER_RADPS * SIM_DT_S * vec2_dot(in->move, archery->aim);
        archery->off_rad.x = clampf(archery->off_rad.x, -OFF_MOST_RAD, OFF_MOST_RAD);
        archery->off_rad.y = clampf(archery->off_rad.y, -OFF_MOST_RAD, OFF_MOST_RAD);
    }
    if (does != ARCHERY_LOOSES) {
        if (archery->rides && !archery->has_mark) {
            aim_at_ground(sim);
        }
        const Vec3 feet = her_feet(sim), from = { feet.x, feet.y, feet.z + BREAST_UP_M };
        archery->way = sim_archery_way(sim, from, yumi_speed_mps(YUMI_DRAW_M));
    }
    turn_to(sim, atan2f(archery->way.y, archery->way.x) - FACES_RIGHT_OF_MARK);
}

/* what the arrow has already, without the bow */
static Vec3 carried_mps(const Sim *sim) {
    return sim->archery.rides ? sim->horse.body.vel : (Vec3){ 0, 0, 0 };
}

/* Seen from the saddle it is the mark that comes nearer or goes away, and the air with it. */
Vec3 sim_archery_way(const Sim *sim, Vec3 from, float mps) {
    const Archery *archery = &sim->archery;
    const Vec3 rides = carried_mps(sim);
    const Vec2 air = vec2_sub(wind_here(sim, from), (Vec2){ rides.x, rides.y });
    Vec3 way, mark = archery->mark;
    for (int32_t round = 0; round < (archery->rides ? LEAD_ROUNDS : 1); round++) {
        const float flies_s = vec3_len(vec3_sub(mark, from)) / (ARRIVES_WITH * mps);
        mark = vec3_sub(archery->mark, (Vec3){ rides.x * flies_s, rides.y * flies_s, 0 });
    }
    if (!arrow_aim(from, mark, mps, air, &way)) { /* too weak a shot */
        way = vec3_norm(vec3_sub(mark, from));
    }
    const Vec2 level = vec2_rot((Vec2){ way.x, way.y }, archery->off_rad.x);
    const float rise_rad = atan2f(way.z, vec2_len(level)) + archery->off_rad.y;
    const Vec2 over = vec2_scale(vec2_norm(level), cosf(rise_rad));
    return (Vec3){ over.x, over.y, sinf(rise_rad) };
}

static void turn_to(Sim *sim, float to_rad) {
    const float gap_rad = remainderf(to_rad - sim->hero.facing_rad, TAU_F);
    const float most_rad = TURNS_RADPS * SIM_DT_S;
    sim->hero.facing_rad =
        remainderf(sim->hero.facing_rad + clampf(gap_rad, -most_rad, most_rad), TAU_F);
}

/* one step so that `at` is so far from her */
static void stand_off(Sim *sim, Vec3 at, float far_m) {
    if (sim->archery.rides) {
        return;
    }
    const Vec3 feet = her_feet(sim);
    const Vec2 to = { at.x - feet.x, at.y - feet.y };
    hero_take_step(&sim->hero, vec2_scale(vec2_norm(to), vec2_len(to) - far_m), STEPS_MPS);
}

typedef struct {
    Vec3 feet;
    float far_m; /* the nearest so far */
    Vec3 *best;
} NearSearch;

static void compare(NearSearch *search, Vec3 at) {
    const float far_m = hypotf(at.x - search->feet.x, at.y - search->feet.y);
    if (far_m < search->far_m) {
        search->far_m = far_m;
        *search->best = at;
    }
}

bool sim_archery_is_by_flame(const Sim *sim) {
    Vec3 flame;
    return find_flame(sim, &flame);
}

/* an open fire, a lantern that is lit, or whatever else burns loose */
static bool find_flame(const Sim *sim, Vec3 *out) {
    const Vec3 feet = her_feet(sim);
    NearSearch search = { feet, FLAME_NEAR_M, out };
    for (int32_t i = 0; i < sim->fires.count; i++) {
        const Fire *fire = &sim->fires.all[i];
        if (fire->burns > BURNS_LEAST) {
            compare(&search, vec3_add(fire->at, (Vec3){ 0, 0, FIRE_UP_M }));
        }
    }
    for (int32_t i = 0; i < sim->village.post_count; i++) {
        const LanternPost *post = &sim->village.posts[i];
        const Vec2 lamp = village_post_lamp_m(post);
        const float by_itself = sim->sky.sun_dir.z < 0;
        if (!sim->wood.props_cut[post->prop] &&
            lamp_orders_lit(&sim->lamp_orders, lamp, sim_time_s(sim), by_itself) > BURNS_LEAST) {
            Vec3 flame = village_post_flame(post, &sim->terrain);
            flame.z -= LAMP_LOW_M;
            compare(&search, flame);
        }
    }
    const Flames flames = sim_flames(sim);
    const Vec2 off = flames_way_off(&flames, (Vec2){ feet.x, feet.y }, FLAME_NEAR_M);
    if (vec2_len(off) > 0) {
        compare(&search, (Vec3){ feet.x - off.x, feet.y - off.y, feet.z + GRASS_FLAME_UP_M });
    }
    return search.far_m < FLAME_NEAR_M;
}

static bool begin_to_pull(Sim *sim) {
    Archery *archery = &sim->archery;
    const Vec3 feet = her_feet(sim);
    NearSearch search = { feet, ARROW_NEAR_M, &archery->mark };
    archery->pulls = -1;
    for (int32_t i = 0; i < arrows_count(&sim->arrows); i++) {
        const Arrow *arrow = &sim->arrows.all[i];
        const Vec3 nock = vec3_sub(arrow->tip, vec3_scale(arrow->way, ARROW_LONG_M));
        const float up_m = nock.z - feet.z, was_m = search.far_m;
        if (arrow->state == ARROW_STICKS && up_m > ARROW_LOW_M && up_m < ARROW_HIGH_M) {
            compare(&search, nock);
            archery->pulls = search.far_m < was_m ? i : archery->pulls;
        }
    }
    if (archery->pulls < 0) {
        return false;
    }
    stand_off(sim, archery->mark, STANDS_OFF_ARROW_M);
    archery->nock = archery->was_nock = archery->mark;
    archery->arrow_way = archery->was_arrow_way = sim->arrows.all[archery->pulls].way;
    return true;
}

void sim_archery_step(Sim *sim) {
    Archery *archery = &sim->archery;
    const bool is_loosed = archery->does == ARCHERY_LOOSES && archery->has_arrow;
    const bool prepares = archery->does == ARCHERY_FETCHES && !archery->wants_fire;
    if (prepares || archery->does == ARCHERY_SETS || archery->does == ARCHERY_DRAWS || is_loosed ||
        sim->arrows.flying > 0) {
        archery->watch_s = archery->does == ARCHERY_AWAY ? 0 : WATCHED_S;
    }
    if (prepares || archery->does == ARCHERY_SETS || archery->does == ARCHERY_DRAWS) {
        archery->watched = vec2_norm((Vec2){ archery->way.x, archery->way.y });
    }
    const float drawn_m = archery->pose.string_m.at;
    const float free_s = archery->since_s - archery_string_s(drawn_m);
    if (!is_loosed || free_s < 0) {
        return;
    }
    /* the string has just come to rest and the arrow goes on without it */
    const float mps = yumi_speed_mps(drawn_m);
    const YumiPlace *bow = &archery->bow;
    const Vec3 tip = vec3_add(bow->grip, vec3_scale(archery->way, ARROW_LONG_M - YUMI_BRACE_M));
    const Vec3 way = sim_archery_way(sim, tip, mps);
    const Vec3 leaves = vec3_add(vec3_scale(way, mps), carried_mps(sim));
    sim_arrows_shoot(sim, vec3_add(tip, vec3_scale(leaves, free_s)), vec3_norm(leaves), vec3_len(leaves),
                     archery->burns_s);
    archery->has_arrow = false;
    archery->shots++;
}

bool archery_is_watched(const Archery *archery, Vec2 *out_way) {
    *out_way = archery->watched;
    return archery->watch_s > 0;
}

uint32_t archery_hash(uint32_t hash, const Archery *archery) {
    if (!archery->is_worn) {
        return hash;
    }
    const float now[] = { (float)archery->does, archery->since_s, archery->burns_s,
                          (float)archery->has_arrow };
    const Vec3 places[] = { archery->way, archery->bow.grip, archery->nock };
    return fnv1a_bytes(fnv1a_bytes(hash, now, sizeof now), places, sizeof places);
}
