#include "sim_grass.h"

#include "grass_bodies.h"
#include "grass_cut.h"
#include "physics_constants.h"

#define HERO_SOLE_WIDTH_M 0.09f
#define HERO_SOLE_M2 0.022f /* 25 cm long */
/* A foot on its way bends the shoots under it over, and some of them fold: as many as this part of
 * the pressure of one that is down would lay. Not measured. */
#define SWING_PART 0.5f
#define SWING_IN_GRASS_M 0.3f    /* unless it is higher than this */
#define HERO_LEG_RADIUS_M 0.06f  /* the calf */
#define HERO_HIPS_RADIUS_M 0.17f /* and the thighs under them */
#define HERO_RUNS_ABOVE_MPS 2.0f
#define ON_TERRAIN_M 0.01f
#define BLADE_RESTS_MPS 0.1f /* slower than this it pushes no grass */
/* What rolls bends the shoots in its way flat. Per square metre and metre of their length that is
 * 10 J (their weight, 0.7 kg, and their frequency, 1 Hz, estimated): for a stone of 10 cm and
 * 1.4 kg a drag of 0.07 of its weight. */
#define ROLLING_RESISTANCE_PER_M 0.07f
enum { HERO_GRASS_PARTS = SIDE_COUNT + 1, HERO_TREADS = 2 * SIDE_COUNT };

static BladeCut way_of_blade(const SwordSweep *sweep);
static void hero_parts_in_grass(const Skeleton *body, BodyProxy out_parts[HERO_GRASS_PARTS]);
static BodyProxy post_of(Vec3 before, Vec3 now, float radius_m);
static int32_t hero_treads(const Sim *sim, GrassTread out_treads[HERO_TREADS]);
static float weights_on_sole(float speed_mps);

SurfaceQuery sim_surface_by_grass(const Grass *grass, SurfaceProps out_lawns[GRASS_LENGTHS]) {
    for (int32_t cm = 0; cm < GRASS_LENGTHS; cm++) {
        out_lawns[cm] = SURFACE_SHORT_GRASS;
        out_lawns[cm].rolling_resistance += ROLLING_RESISTANCE_PER_M * GRASS_M_PER_CM * (float)cm;
    }
    const GroundGrid *grid = grass->grid;
    return (SurfaceQuery){ out_lawns, grass->length_cm, grid->cols, grid->rows,
                           GROUND_CELLS_PER_M };
}

void sim_bodies_touch_grass(Sim *sim) {
    BodyProxy bodies[HERO_GRASS_PARTS + DEER_GRASS_PARTS + HOOF_COUNT + GRASS_MAX_OBSTACLES];
    GrassTread treads[HERO_TREADS + DEER_GRASS_PARTS + HOOF_COUNT];
    GrassTouch touch = { .terrain = &sim->terrain, .bodies = bodies, .treads = treads };
    BodyProxy *others = bodies;
    if (sim->hero_entity != SIM_NO_HERO) {
        hero_parts_in_grass(&sim->gait.body, bodies);
        others += HERO_GRASS_PARTS;
        touch.tread_count = hero_treads(sim, treads);
    }
    touch.tread_count += deer_treads(&sim->deer, treads + touch.tread_count);
    others += deer_legs_in_grass(&sim->deer, others);
    touch.tread_count += horse_treads(&sim->horse, treads + touch.tread_count);
    others += horse_legs_in_grass(&sim->horse, others);
    touch.body_count = (int32_t)(others - bodies) +
                       bodies_proxies(&sim->bodies, others, GRASS_MAX_OBSTACLES, sim->hero_body);
    grass_step_bodies(&sim->grass, &touch, SIM_DT_S);
}

void sim_blade_meets_grass(Sim *sim) {
    HeroSword *sword = &sim->sword;
    const bool is_out = sim->hero_entity != SIM_NO_HERO && sword->move != MOVE_SHEATHED &&
                        sword->move != MOVE_DRAW && sword->move != MOVE_SHEATHE;
    BladeCut pushes = { 0 };
    if (is_out && sword->cut.count == 0 && sword->sweep.tip_mps > BLADE_RESTS_MPS) {
        pushes = way_of_blade(&sword->sweep);
    }
    grass_step_cuts(&sim->grass, sword->cut.count > 0 ? &sword->cut : &pushes, &sim->terrain,
                    &sim->clippings);
}

bool sim_stands_on_terrain(const Sim *sim, const Entity *e) {
    const float ground_m = terrain_height(&sim->terrain, e->pos.x, e->pos.y);
    return e->grounded && e->pos.z < ground_m + ON_TERRAIN_M;
}

static BladeCut way_of_blade(const SwordSweep *sweep) {
    const float per_s = 1 / SIM_DT_S;
    BladeWay way = { .edge_from = sweep->edge,
                     .edge_to = sweep->edge,
                     .vel_base = vec3_scale(vec3_sub(sweep->base, sweep->prev_base), per_s),
                     .vel_tip = vec3_scale(vec3_sub(sweep->tip, sweep->prev_tip), per_s),
                     .dt_s = SIM_DT_S };
    blade_way_through(&way, &(BladeLine){ sweep->prev_base, sweep->prev_tip },
                      &(BladeLine){ sweep->base, sweep->tip });
    BladeCut cut;
    cut_along(&cut, &way);
    return cut;
}

/* Upright posts: each leg through the middle of its shank, and the hips from half way down the
 * thighs, which only tall grass reaches. */
static void hero_parts_in_grass(const Skeleton *body, BodyProxy out_parts[HERO_GRASS_PARTS]) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint knee = joint_of(JOINT_KNEE, side), ankle = joint_of(JOINT_ANKLE, side);
        const Vec3 now = vec3_lerp(body->joint[ankle], body->joint[knee], 0.5f);
        const Vec3 before = vec3_lerp(body->prev[ankle], body->prev[knee], 0.5f);
        out_parts[side] = post_of(before, now, HERO_LEG_RADIUS_M);
        out_parts[side].foot.z = body->joint[ankle].z - ANKLE_HEIGHT_M;
    }
    const Vec3 hips = body->joint[JOINT_PELVIS];
    out_parts[SIDE_COUNT] = post_of(body->prev[JOINT_PELVIS], hips, HERO_HIPS_RADIUS_M);
    out_parts[SIDE_COUNT].foot.z = hips.z - THIGH_M / 2;
}

static BodyProxy post_of(Vec3 before, Vec3 now, float radius_m) {
    return (BodyProxy){ .foot = now,
                        .vel_mps = vec3_scale(vec3_sub(now, before), 1 / SIM_DT_S),
                        .radius_m = radius_m,
                        .height_m = STATURE_M };
}

/* heel and ball of each foot that is down, or low enough on its way to go through the grass */
static int32_t hero_treads(const Sim *sim, GrassTread out_treads[HERO_TREADS]) {
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    const Vec2 vel = { hero->vel.x, hero->vel.y };
    const float pressure_pa =
        weights_on_sole(vec2_len(vel)) * HERO_MASS_KG * GRAVITY_MPS2 / HERO_SOLE_M2;
    const bool is_on_ground = sim_stands_on_terrain(sim, hero);
    if (hero->grounded && !is_on_ground) {
        return 0; /* what she stands on keeps her feet out of the grass */
    }
    int32_t count = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint soles[] = { joint_of(JOINT_ANKLE, side), joint_of(JOINT_BALL, side) };
        const bool is_down = sim->gait.foot[side].planted && is_on_ground;
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 at = sim->gait.body.joint[soles[i]];
            if (is_down || at.z < terrain_height(&sim->terrain, at.x, at.y) + SWING_IN_GRASS_M) {
                out_treads[count++] =
                    (GrassTread){ .at_m = { at.x, at.y },
                                  .way_mps = vel,
                                  .half_width_m = HERO_SOLE_WIDTH_M / 2,
                                  .pressure_pa = is_down ? pressure_pa : SWING_PART * pressure_pa };
            }
        }
    }
    return count;
}

/* The peak force on a foot in body weights: walking 1.0 to 1.5 from 1 to 3 m/s, running 2.0 to 2.9
 * from 1.5 to 6 m/s (Nilsson and Thorstensson 1989). */
static float weights_on_sole(float speed_mps) {
    return speed_mps > HERO_RUNS_ABOVE_MPS ? 2.0f + 0.2f * (speed_mps - 1.5f)
                                           : 1.0f + 0.25f * fmaxf(speed_mps - 1.0f, 0);
}
