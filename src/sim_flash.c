#include "sim_flash.h"

#include "fnv.h"
#include "sim_hero.h"
#include "villager_day.h"

#define RUNS_MPS HERO_SPRINT_MPS /* the stride of the way that nobody sees */
/* PERF: her clothes take 0.16 ms a step. Two steps of the simulation in one, 0.217 m, is the most
 * that entity_go_around can be sure of: less than her radius */
#define RUN_DT_S (2 * SIM_DT_S)
#define STEP_M (RUNS_MPS * RUN_DT_S)
#define FREE_SHARE 0.9f /* of a step: with less of it something holds her */
#define STEEPEST 0.62f  /* as in hero.c: more is a wall, or a drop */
#define DEEPEST_M 0.9f
#define SPLASHES_FROM_M 0.04f
#define ELBOWS_M 0.12f /* so much room she leaves a person */

static bool may_flash(const Sim *sim);
static void flash_now(Sim *sim);
static bool is_free(const Sim *sim, const Entity *from, const Entity *to, Vec2 way);
static bool meets_somebody(const Sim *sim, const Entity *her);
static void run_a_step(Sim *sim);
static void splash(Sim *sim, const Entity *her);

void sim_flash_step(Sim *sim, const Input *in) {
    FlashStep *flash = &sim->flash;
    flash->sign = (TaleSign){ 0 };
    flash->age_s += SIM_DT_S;
    if (flash->gathers > 0) {
        flash->gathers--;
        if (flash->gathers == 0 && may_flash(sim)) {
            flash_now(sim);
        }
    } else if (in->pressed[ACT_FLASH] && may_flash(sim) &&
               (flash->count == 0 || flash->age_s > flash->pace.rest_s)) {
        flash->gathers = FLASH_GATHERS;
    }
}

uint32_t sim_flash_hash(const Sim *sim) {
    const FlashStep *flash = &sim->flash;
    const float parts[] = { flash->age_s, (float)flash->gathers, flash->to.x, flash->to.y };
    return flash->count + (uint32_t)flash->gathers == 0
               ? 0
               : fnv1a_bytes(FNV1A_OFFSET_BASIS, parts, sizeof parts);
}

static bool may_flash(const Sim *sim) {
    return sim->hero_entity != SIM_NO_HERO && sim->world.ents[sim->hero_entity].grounded &&
           sim->flash.pace.way_m > 0 && !sim->swim.floats && !hero_sword_in_cut(&sim->sword) &&
           sim->kneel.state == KNEEL_NOT && !sim->sit.sits && !sim->duel.runs &&
           !sim->exchange.runs;
}

/* She runs until the way is done or something is before her, and goes on at the speed she had. */
static void flash_now(Sim *sim) {
    FlashStep *flash = &sim->flash;
    Entity *her = &sim->world.ents[sim->hero_entity];
    const Vec3 from = her->pos, had_mps = her->vel;
    const Vec2 way = { cosf(sim->hero.heading_rad), sinf(sim->hero.heading_rad) };
    const float image_m = flash->pace.way_m / FLASH_IMAGES;
    const int32_t steps = (int32_t)roundf(flash->pace.way_m / STEP_M);
    int32_t done = 0;
    for (int32_t images = 0; done < steps; done++) {
        Entity next = *her;
        next.vel = (Vec3){ RUNS_MPS * way.x, RUNS_MPS * way.y, 0 };
        next.climb_mps = RUNS_MPS;
        entity_step(&next, &(EntitySurroundings){ &sim->terrain, &sim->colliders }, RUN_DT_S);
        if (!is_free(sim, her, &next, way)) {
            break;
        }
        if ((float)done * STEP_M >= (float)images * image_m) {
            flash->image[images++] = (FlashImage){ sim->gait, sim->outfit, sim->sword };
            flash->image_count = images;
        }
        *her = next;
        run_a_step(sim);
        if (done % 2 == 0) { /* or the water would forget where she began */
            splash(sim, her);
        }
    }
    her->vel = had_mps;
    if (done == 0) {
        return;
    }
    flash->from = from;
    flash->to = her->pos;
    flash->count++;
    flash->age_s = 0;
    flash->sign = (TaleSign){ SIGN_GUST, from, her->pos, 1 };
}

static bool is_free(const Sim *sim, const Entity *from, const Entity *to, Vec2 way) {
    const float gone_m = (to->pos.x - from->pos.x) * way.x + (to->pos.y - from->pos.y) * way.y;
    const float rises = vec2_dot(hero_slope_under(&sim->terrain, to->pos), way);
    const float deep_m = sim_water_round(sim, to).level_m - to->pos.z;
    return gone_m > FREE_SHARE * STEP_M && to->grounded && fabsf(rises) < STEEPEST &&
           deep_m < DEEPEST_M && !meets_somebody(sim, to);
}

static bool meets_somebody(const Sim *sim, const Entity *her) {
    Entity pushed = *her;
    deer_keep_out(&sim->deer, &pushed);
    bool meets = pushed.pos.x != her->pos.x || pushed.pos.y != her->pos.y;
    for (int32_t i = 0; i < sim->villagers.count; i++) {
        const Villager *v = &sim->villagers.all[i];
        const float near_m = her->radius_m + v->body.radius_m + ELBOWS_M;
        meets |= !v->sleeps && !villager_is_in(v) &&
                 vec3_len(vec3_sub(v->body.pos, her->pos)) < near_m;
    }
    for (int32_t i = 0; i < sim->bandits.count; i++) {
        const Vec3 hips = sim->bandits.all[i].body.joint[JOINT_PELVIS];
        meets |= hypotf(hips.x - her->pos.x, hips.y - her->pos.y) <
                 2 * her->radius_m + ELBOWS_M;
    }
    return meets;
}

/* her limbs, her sword and her clothes come along */
static void run_a_step(Sim *sim) {
    const EntitySurroundings around = { &sim->terrain, &sim->colliders };
    const SwordSurroundings near = { &sim->terrain, &sim->colliders, &sim->bodies,
                                     blade_edge_blunt(&sim->edge) };
    HeroMotion motion = sim_hero_motion(sim);
    motion.accel_mps2 = motion.strives = (Vec2){ 0, 0 };
    motion.facing_rad = motion.heading_rad;
    motion.turn_radps = 0;
    hero_gait_step(&sim->gait, &motion, &around, RUN_DT_S);
    hero_sword_hold(&sim->sword, &sim->gait.body, &near, RUN_DT_S);
    hero_cloth_step(&sim->outfit, &sim->gait.body, &sim->wind, &sim->terrain, RUN_DT_S);
}

static void splash(Sim *sim, const Entity *her) {
    if (sim_water_round(sim, her).level_m - her->pos.z > SPLASHES_FROM_M) {
        hero_swim_mark(&sim->swim, SWIM_STEP, (Vec2){ her->pos.x, her->pos.y }, 1);
    }
}

void sim_flash_world(Sim *sim) {
    if (!sim->duel.runs && !flash_is_felt(&sim->flash)) {
        return;
    }
    const WorldParts parts = { &sim->grass, &sim->clippings, &sim->terrain };
    const TaleSign *sign = sim->duel.runs ? &sim->duel.tale.sign : &sim->flash.sign;
    fight_world_step(&sim->fight_world, &parts, sign, SIM_DT_S);
    sim->shock = sim->outfit.shock = sim->bandits.shock = sim->fight_world.ring;
}
