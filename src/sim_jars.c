#include "sim_jars.h"

#include "physics_constants.h"
#include "sim_splash.h"
#include "stone_lantern.h"
#include "village_jars.h"

#define BLADE_GIVES 0.30f /* of what it has left goes into each jar, */
#define BLADE_GIVES_MOST_J 38.0f /* and no more; both estimated */
#define ARROW_BREAKS_OUT_J 6.0f
#define ARROW_IN_M 0.30f
#define COMES_LEAST_MPS 0.8f /* slower it only leans on a jar */
#define TOUCH_M 0.03f
#define BOUGH_REACHES_M 0.25f
#define POUR_S 0.16f /* the water of a broken jar is on the ground after some of these */
#define HOLE_FLOW 0.62f /* the jet is thinner than the hole */
#define SHAFT_M 0.004f
#define FALLS_WITHIN_M 0.40f
#define FALLS_AFTER_STEPS 5
#define FALLS_J 9.0f
#define KNOCK_AGAIN_STEPS 20

#define HER_KG 52.0f
#define HER_RADIUS_M 0.26f
#define HER_SHOULDER_M 1.18f
#define SHOULDERS_FROM_MPS 2.6f
#define SHOULDERS_SHARE 0.75f /* of her weight is behind it; estimated */
#define CLAY_KG 15.0f /* of a water jar */
#define HORSE_AHEAD_M 0.62f /* its shoulders, before its middle */
#define HORSE_RADIUS_M 0.42f
#define HORSE_UP_M 1.15f

#define FOOT_RADIUS_M 0.10f
#define FOOT_UP_M 0.06f
#define TREADS_FLAT 0.012f /* of a heap, each step that a foot is in it */

static const PlacedProp *placed_of(const Sim *sim, const Jar *jar) {
    return &sim->village.props[jar->prop];
}

static Vec3 foot_of(const Sim *sim, const PlacedProp *prop) {
    const Vec2 at = prop->plot.at_m;
    return (Vec3){ at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) + prop->up_m };
}

/* what stood on it falls */
static void let_fall(Sim *sim, const Jar *under) {
    const PlacedProp *below = placed_of(sim, under);
    for (int32_t i = 0; i < sim->jars.count; i++) {
        Jar *jar = &sim->jars.all[i];
        const PlacedProp *above = placed_of(sim, jar);
        if (!jar->is_broken && jar->falls_in == 0 && above->up_m > below->up_m &&
            vec2_len(vec2_sub(above->plot.at_m, below->plot.at_m)) < FALLS_WITHIN_M) {
            jar->falls_in = FALLS_AFTER_STEPS;
        }
    }
}

static void break_jar(Sim *sim, Jar *jar, Vec3 at, Vec3 way, float energy_j) {
    Jars *jars = &sim->jars;
    const PlacedProp *prop = placed_of(sim, jar);
    const Vec3 foot = foot_of(sim, prop);
    const Vec3 middle = { foot.x, foot.y, foot.z + 0.5f * prop->what->tall_m };
    const bool is_wet = jar->fill == JAR_WATER || jar->fill == JAR_SAKE;
    (void)shards_break(&jars->shards,
                       &(ShardsBlow){ .what = prop->what,
                                      .middle = middle,
                                      .at = at,
                                      .way = way,
                                      .energy_j = energy_j,
                                      .water_m = is_wet ? jar_level_m(prop->what, jar) : 0 });
    if (is_wet) {
        jars->pours[jars->poured++ % JAR_POURS] = (JarPour){ prop->plot.at_m, jar->litres };
    } else if (jar->fill == JAR_RICE) {
        const Vec2 on = prop->plot.at_m;
        jars->heaps[jars->heaped++ % JAR_HEAPS] =
            (GrainHeap){ { on.x, on.y, terrain_height(&sim->terrain, on.x, on.y) }, jar->litres, 0,
                         0 };
    }
    jars_tell(jars, (JarKnock){ .kind = JAR_BREAKS, .fill = jar->fill, .prop = jar->prop, .at = at,
                                .way = way, .hard = energy_j, .litres = jar->litres });
    jar->is_broken = true;
    jar->litres = 0;
    for (ColliderId id = prop->first_collider; id < prop->end_collider; id++) {
        colliders_remove(&sim->colliders, id);
    }
    sim->wood.props_gone[jar->prop] = sim->wood.props_cut[jar->prop] = true;
    let_fall(sim, jar);
}

static void strike(Sim *sim, Jar *jar, Vec3 at, Vec3 way, float energy_j) {
    if (energy_j >= JAR_BREAKS_J) {
        break_jar(sim, jar, at, way, energy_j);
        return;
    }
    const JarKnock *last = &sim->jars.knocks[(sim->jars.knocked - 1) % JAR_KNOCKS];
    if (sim->jars.knocked == 0 || last->prop != jar->prop || last->steps > KNOCK_AGAIN_STEPS) {
        jars_tell(&sim->jars, (JarKnock){ .kind = JAR_KNOCKED, .fill = jar->fill,
                                          .prop = jar->prop, .at = at, .way = way,
                                          .hard = energy_j });
    }
}

static void feel_blade(Sim *sim) {
    HeroSword *sword = &sim->sword;
    if (sim->hero_entity == SIM_NO_HERO || sim->duel.runs || sword->steps_since_strike != 0) {
        return;
    }
    const BladeStrike *met = &sword->last_strike;
    const Vec3 tip_by = vec3_sub(sword->sweep.tip, sword->sweep.prev_tip);
    for (int32_t i = 0; i < met->through_count; i++) {
        for (int32_t k = 0; k < sim->jars.count; k++) {
            Jar *jar = &sim->jars.all[k];
            if (jar->is_broken || placed_of(sim, jar)->first_collider != met->through[i].collider) {
                continue;
            }
            const float gives_j =
                fminf(BLADE_GIVES * sword->sweep.energy_j, BLADE_GIVES_MOST_J);
            (void)cut_claim(&sword->cut, gives_j);
            const bool is_first = met->collider == met->through[i].collider;
            strike(sim, jar, is_first ? met->at : met->through[i].at, vec3_norm(tip_by), gives_j);
        }
    }
}

/* What a stone lost in its last step beside a jar, it gave to that. */
static void feel_stones(Sim *sim) {
    const Bodies *bodies = &sim->bodies;
    const int32_t count = sim->stones.thrown < STONES_MAX ? sim->stones.thrown : STONES_MAX;
    for (int32_t i = 0; i < count; i++) {
        const BodyId id = sim->stones.ids[i];
        const Vec3 at = bodies_pos_at(bodies, id, 1);
        const Vec3 now = { bodies->vel_x[id], bodies->vel_y[id], bodies->vel_z[id] };
        const Vec3 was = sim->jars.stones_mps[i];
        sim->jars.stones_mps[i] = now;
        const float lost_j =
            0.5f * bodies->mass_kg[id] * (vec3_dot(was, was) - vec3_dot(now, now));
        for (int32_t k = 0; k < sim->jars.count && lost_j > 0.2f; k++) {
            Jar *jar = &sim->jars.all[k];
            const PlacedProp *prop = placed_of(sim, jar);
            const Shape shape =
                shape_post(foot_of(sim, prop), prop->what->half_m.x, prop->what->tall_m);
            const ShapeGap gap = shape_gap(&shape, at);
            const float reach_m = bodies->radius_m[id] + TOUCH_M + vec3_len(now) * SIM_DT_S;
            if (!jar->is_broken && gap.gap_m < reach_m) {
                strike(sim, jar, vec3_sub(at, vec3_scale(gap.normal, gap.gap_m)), vec3_norm(was),
                       lost_j);
                break;
            }
        }
    }
}

typedef struct { /* the hardest that a piece of wood is about to hit something with */
    Vec3 at, way;
    float energy_j, push_ns;
} WoodHit;

typedef struct { /* of a piece, along its axes */
    Vec3 at;
    float reach_m; /* the twigs round it */
    float kg;      /* it hits with so much; 0: with all that is stiff behind it */
} HitPlace;

static void look_at_place(const WoodPiece *piece, const Shape *shape, Vec3 origin,
                          HitPlace place, WoodHit *hit) {
    const Vec3 arm = body_axes_vector(&piece->axes, place.at);
    const Vec3 at = vec3_add(origin, vec3_add(piece->at, arm));
    const Vec3 mps =
        vec3_add(piece->vel_mps, vec3_cross(wood_spin_of(piece, piece->momentum), arm));
    const ShapeGap gap = shape_gap(shape, at);
    const float comes_mps = -vec3_dot(mps, gap.normal);
    if (gap.gap_m > place.reach_m + TOUCH_M + comes_mps * SIM_DT_S || comes_mps < COMES_LEAST_MPS) {
        return;
    }
    const Vec3 turns = wood_spin_of(piece, vec3_cross(arm, gap.normal));
    const float per_kg = place.kg > 0 ? 1 / place.kg
                                      : 1 / piece->mass_kg +
                                            vec3_dot(gap.normal, vec3_cross(turns, arm));
    const float energy_j = 0.5f * comes_mps * comes_mps / per_kg;
    if (energy_j > hit->energy_j) {
        *hit = (WoodHit){ at, vec3_scale(gap.normal, -1), energy_j, comes_mps / per_kg };
    }
}

/* Corners, edges, and the boughs of a crown. A bough breaks a jar with its own weight only; against
 * stone, which stands longer, the tree behind it pushes on. */
static WoodHit hit_by_wood(const Sim *sim, const Shape *shape, bool is_stone) {
    WoodHit hit = { .energy_j = 0 };
    const Wood *wood = &sim->wood;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec2 off = { wood->origin.x + piece->at.x - shape->at.x,
                           wood->origin.y + piece->at.y - shape->at.y };
        if (piece->is_fast || piece->is_asleep || piece->face_count == 0 ||
            vec2_len(off) > piece->reach_m + 1) {
            continue;
        }
        for (int32_t k = 0; k < piece->corner_count; k++) {
            look_at_place(piece, shape, wood->origin, (HitPlace){ piece->corners[k], 0, 0 }, &hit);
        }
        for (int32_t k = 0; k < piece->edge_count; k++) {
            look_at_place(piece, shape, wood->origin, (HitPlace){ piece->edges[k], 0, 0 }, &hit);
        }
        for (int32_t k = 0; k < piece->tree.bough_count; k++) {
            const FelledBough *bough = &piece->tree.boughs[k];
            const HitPlace place = { bough->at, BOUGH_REACHES_M, is_stone ? 0 : bough->kg };
            look_at_place(piece, shape, wood->origin, place, &hit);
        }
    }
    return hit;
}

typedef struct { /* somebody who comes along on his feet */
    Vec2 at, mps;
    float radius_m, kg, up_m;
} Shoulder;

static Shoulder horse_shoulder(const Sim *sim) {
    const Horse *horse = &sim->horse;
    if (!horse->is_there) {
        return (Shoulder){ .kg = 0 };
    }
    const float heading = horse->walker.heading_rad;
    const Vec2 ahead = { cosf(heading), sinf(heading) };
    return (Shoulder){ vec2_add(horse_at(horse), vec2_scale(ahead, HORSE_AHEAD_M)),
                       vec2_scale(ahead, horse->walker.speed_mps), HORSE_RADIUS_M, HORSE_KG,
                       HORSE_UP_M };
}

static Shoulder her_shoulder(const Sim *sim) {
    const Vec2 mps = sim->jars.her_mps;
    if (sim->hero_entity == SIM_NO_HERO || ride_carries(&sim->ride) ||
        vec2_len(mps) < SHOULDERS_FROM_MPS) {
        return (Shoulder){ .kg = 0 };
    }
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return (Shoulder){ { at.x, at.y }, mps, HER_RADIUS_M, SHOULDERS_SHARE * HER_KG,
                       HER_SHOULDER_M };
}

/* how fast it comes against a round thing there, m/s; 0: it does not touch it */
static float meets_mps(const Shoulder *who, Vec2 at, float radius_m, Vec2 *out_way) {
    const Vec2 off = vec2_sub(at, who->at);
    const float gap_m = vec2_len(off) - radius_m - who->radius_m;
    const Vec2 way = vec2_norm(off);
    const float comes_mps = vec2_dot(who->mps, way);
    *out_way = way;
    return who->kg > 0 && comes_mps > COMES_LEAST_MPS && gap_m < comes_mps * SIM_DT_S + TOUCH_M
               ? comes_mps
               : 0;
}

static void feel_wood_and_shoulders(Sim *sim) {
    const Shoulder horse = horse_shoulder(sim);
    for (int32_t i = 0; i < sim->jars.count; i++) {
        Jar *jar = &sim->jars.all[i];
        const PlacedProp *prop = placed_of(sim, jar);
        if (jar->is_broken) {
            continue;
        }
        const Vec3 foot = foot_of(sim, prop);
        const Shape shape = shape_post(foot, prop->what->half_m.x, prop->what->tall_m);
        const WoodHit hit = hit_by_wood(sim, &shape, false);
        if (hit.energy_j > 0) {
            strike(sim, jar, hit.at, hit.way, hit.energy_j);
            continue;
        }
        Vec2 way;
        const float mps = meets_mps(&horse, prop->plot.at_m, prop->what->half_m.x, &way);
        if (mps > 0) { /* what the jar takes: it weighs far less than the horse */
            const Vec3 at = { foot.x - way.x * shape.radius_m, foot.y - way.y * shape.radius_m,
                              foot.z + 0.7f * prop->what->tall_m };
            const float kg = CLAY_KG + jar->litres;
            strike(sim, jar, at, (Vec3){ way.x, way.y, 0 }, 0.5f * kg * mps * mps);
        }
    }
}

/* What hits a lantern gives it its push; from then on wood meets the loose stones by itself. */
void sim_jars_feel_lanterns(Sim *sim, const WoodAround *around) {
    const Shoulder who[2] = { horse_shoulder(sim), her_shoulder(sim) };
    const HeroMotion her = sim_hero_motion(sim);
    sim->jars.her_mps = (Vec2){ her.vel.x, her.vel.y };
    for (int32_t i = 0; i < sim->village.prop_count; i++) {
        const PlacedProp *prop = &sim->village.props[i];
        if (prop->what != &VILLAGE_STONE_LANTERN || sim->wood.props_gone[i]) {
            continue;
        }
        const Shape shape =
            shape_post(foot_of(sim, prop), prop->what->half_m.x, prop->what->tall_m);
        const WoodHit hit = hit_by_wood(sim, &shape, true);
        if (hit.energy_j > 0) {
            const Vec3 push_ns = vec3_scale((Vec3){ hit.way.x, hit.way.y, 0 }, hit.push_ns);
            stone_lantern_loosen(&sim->wood, around, i, push_ns, hit.at.z - shape.z0);
            continue;
        }
        for (int32_t k = 0; k < 2; k++) {
            Vec2 way;
            const float mps = meets_mps(&who[k], prop->plot.at_m, prop->what->half_m.x, &way);
            if (mps > 0) {
                /* it stops at the half of its speed: the stone is as heavy as it is */
                const Vec2 push = vec2_scale(way, 0.5f * who[k].kg * mps);
                stone_lantern_loosen(&sim->wood, around, i, (Vec3){ push.x, push.y, 0 },
                                     who[k].up_m);
                if (k == 1) { /* and that much slower she goes on */
                    Vec3 *vel = &sim->world.ents[sim->hero_entity].vel;
                    vel->x -= push.x / HER_KG;
                    vel->y -= push.y / HER_KG;
                }
                break;
            }
        }
    }
}

static void run_out(Sim *sim) {
    Jars *jars = &sim->jars;
    for (int32_t i = 0; i < JAR_POURS; i++) {
        JarPour *pour = &jars->pours[i];
        if (pour->litres > 0) {
            const float share = pour->litres > 0.2f ? SIM_DT_S / POUR_S : 1;
            const float goes = share * pour->litres;
            (void)spill_pour(&jars->spill, &sim->puddles, pour->at, goes);
            pour->litres -= goes;
        }
    }
    const float open_m2 = HOLE_FLOW * PI_F * (JAR_HOLE_M * JAR_HOLE_M - SHAFT_M * SHAFT_M);
    for (int32_t i = 0; i < jars->count; i++) {
        Jar *jar = &jars->all[i];
        for (int32_t k = 0; k < jar->hole_count && !jar->is_broken; k++) {
            const JarHole *hole = &jar->holes[k];
            const float mps = jar_jet_mps(placed_of(sim, jar)->what, jar, hole);
            if (mps <= 0) {
                continue;
            }
            const float goes = fminf(1000 * open_m2 * mps * SIM_DT_S, jar->litres);
            const float ground_m = terrain_height(&sim->terrain, hole->at.x, hole->at.y);
            const float falls_s = sqrtf(2 * fmaxf(hole->at.z - ground_m, 0) / GRAVITY_MPS2);
            const Vec2 lands = { hole->at.x + hole->out.x * mps * falls_s,
                                 hole->at.y + hole->out.y * mps * falls_s };
            jar->litres -= goes;
            (void)spill_pour(&jars->spill, &sim->puddles, lands, goes);
        }
    }
}

/* fires on the ground, and wood that burns where it lies */
static void put_out(Sim *sim) {
    for (int32_t i = 0; i < sim->fires.count; i++) {
        Fire *fire = &sim->fires.all[i];
        const Vec2 at = { fire->at.x, fire->at.y };
        if (fire->up_m <= 0 && fire->burns > 0 &&
            puddles_depth_mm(&sim->puddles, at) >= PUDDLES_DEEP_MM) {
            fire->burns = fire->wood_kg = 0; /* what is left of it is soaked */
            fire->wet = 1;
            sim_splash_hiss(sim, fire->at);
        }
    }
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        WoodPiece *piece = &sim->wood.pieces[i];
        const Vec3 at = vec3_add(sim->wood.origin, piece->at);
        if (piece->fire.burns && piece->is_asleep &&
            puddles_depth_mm(&sim->puddles, (Vec2){ at.x, at.y }) >= PUDDLES_DEEP_MM) {
            piece->fire.burns = piece->has_flame = false;
            piece->fire.heat = piece->fire.flames = 0;
            sim_splash_hiss(sim, at);
        }
    }
}

static void settle_heaps(Sim *sim) {
    for (int32_t i = 0; i < jars_heaps(&sim->jars); i++) {
        GrainHeap *heap = &sim->jars.heaps[i];
        heap->age_s += SIM_DT_S;
        for (int32_t side = 0; side < SIDE_COUNT && sim->hero_entity != SIM_NO_HERO; side++) {
            const Foot *foot = &sim->gait.foot[side];
            const Vec2 off = { foot->ankle.x - heap->at.x, foot->ankle.y - heap->at.y };
            if (vec2_len(off) < grain_heap_size_m(heap).x && sim->gait.vigour > 0) {
                heap->trodden = fminf(heap->trodden + TREADS_FLAT, 1);
            }
        }
    }
}

static void move_shards(Sim *sim) {
    Jars *jars = &sim->jars;
    ShardsAround around = { .terrain = &sim->terrain, .colliders = &sim->colliders };
    for (int32_t side = 0; side < SIDE_COUNT && sim->hero_entity != SIM_NO_HERO; side++) {
        const Foot *foot = &sim->gait.foot[side];
        const Vec3 at = { foot->ankle.x, foot->ankle.y, foot->sole.z + FOOT_UP_M };
        around.feet[side] =
            (ShardsFoot){ at, foot->planted ? (Vec3){ 0, 0, 0 } : foot->path_vel, FOOT_RADIUS_M };
    }
    shards_step(&jars->shards, &around, SIM_DT_S);
}

void sim_jars_step(Sim *sim) {
    Jars *jars = &sim->jars;
    if (!jars->is_known && sim->village.is_there) {
        jars_find(jars, &sim->village, sim->seed);
    }
    if (jars->count == 0) {
        return;
    }
    for (int32_t i = 0; i < JAR_KNOCKS; i++) {
        jars->knocks[i].steps++;
    }
    feel_blade(sim);
    feel_stones(sim);
    feel_wood_and_shoulders(sim);
    for (int32_t i = 0; i < jars->count; i++) {
        Jar *jar = &jars->all[i];
        if (jar->falls_in > 0 && !jar->is_broken && --jar->falls_in == 0) {
            const Vec3 foot = foot_of(sim, placed_of(sim, jar));
            break_jar(sim, jar, foot, (Vec3){ 0, 0, 1 }, FALLS_J);
        }
    }
    run_out(sim);
    move_shards(sim);
    settle_heaps(sim);
    if (jars->spill.runs) {
        spill_step(&jars->spill, &sim->puddles, SIM_DT_S);
        put_out(sim);
    }
}

bool sim_jars_shot(Sim *sim, Arrow *arrow, int32_t prop, Vec3 at, Vec3 out) {
    Jar *jar = jars_of_prop(&sim->jars, prop);
    if (!jar) {
        return false;
    }
    const float energy_j = arrow_energy_j(arrow);
    if (jar->fill == JAR_DRY || energy_j < ARROW_BREAKS_OUT_J) {
        strike(sim, jar, at, arrow->way, energy_j);
        const float left_j = fmaxf(energy_j - JAR_BREAKS_J, 0);
        arrow->mps = vec3_scale(vec3_norm(arrow->mps), sqrtf(2 * left_j / ARROW_KG));
        return false;
    }
    if (jar->hole_count < JAR_HOLES) { /* what is in it holds the wall from inside */
        const Vec3 foot = foot_of(sim, placed_of(sim, jar));
        jar->holes[jar->hole_count++] =
            (JarHole){ at, vec3_norm((Vec3){ out.x, out.y, 0 }), at.z - foot.z };
    }
    arrow->prop = prop;
    arrow->tip = vec3_add(at, vec3_scale(arrow->way, ARROW_IN_M));
    arrow->mps = (Vec3){ 0, 0, 0 };
    arrow->state = ARROW_STICKS;
    arrow->state_s = arrow->burns_s = 0;
    jars_tell(&sim->jars, (JarKnock){ .kind = JAR_PIERCED, .fill = jar->fill, .prop = prop,
                                      .at = at, .way = arrow->way, .hard = energy_j });
    return true;
}

bool sim_jars_mark(const Sim *sim, int32_t prop, Vec3 *out) {
    static const float HOLE_UP[JAR_HOLES] = { 0.60f, 0.34f, 0.47f, 0.22f }; /* of its height */
    for (int32_t i = 0; i < sim->jars.count; i++) {
        const Jar *jar = &sim->jars.all[i];
        if (jar->prop == prop && !jar->is_broken && jar->fill != JAR_DRY &&
            jar->hole_count < JAR_HOLES) {
            const PlacedProp *placed = placed_of(sim, jar);
            *out = foot_of(sim, placed);
            out->z += HOLE_UP[jar->hole_count] * placed->what->tall_m;
            return true;
        }
    }
    return false;
}
