#include "sim_storm.h"

#include <math.h>

#include "grass_shock.h"
#include "hash.h"
#include "sim_arrows.h"
#include "sim_roof_fire.h"
#include "sim_splash.h"
#include "sim_wood.h"
#include "tree_form.h"
#include "villager_fire.h"

#define TREE_BURNS_WIDE_M 0.50f
#define BURNS_AT 0.55f /* of its height: where the bolt has split it */
#define PIECES_WITHIN_M 100.0f
#define FRIGHTENS_WITHIN_M 900.0f
#define FOLK_WITHIN_M 250.0f
#define LIVING_MAX (2 + DEER_MAX + VILLAGERS_MAX)
/* TASTE: how much wet ground it throws up, and the star it leaves */
#define GROUND_THROWS_KG 25.0f
#define GROUND_THROWS_MPS 9.0f
#define STAR_RAYS 7
#define POLE_BURSTS_FROM 0.6f /* of its height, up to its top */
#define CLOTH_OUT_M 0.3f      /* from the pole, downwind */
#define STAR_M 2.4f
/* TASTE: as hard as the blow of a sword (shock.h) from beside her; from far off a shiver */
#define THUNDER_HARD_M 700.0f
#define THUNDER_LEAST 0.30f
#define THUNDER_FROM_M 5.0f /* its push comes into sight from the side of the strike */

static StormAround storm_around(const Sim *sim, Vec2 living[LIVING_MAX]);
static Vec3 where_she_is(const Sim *sim);
static bool she_sends_one(const Sim *sim);
static void strike_lands(Sim *sim);
static void burst_tree(Sim *sim, int32_t tree);
static void burst_banner(Sim *sim, const Hanging *banner);
static void burst_ground(Sim *sim, Vec3 foot);
static Vec3 trunk_at(const Tree *tree, float up_m);
static void thunder_arrives(Sim *sim, const Strike *strike);
static void thunder_goes_on(Sim *sim);

void sim_storm_step(Sim *sim) {
    Storm *storm = &sim->storm;
    Vec2 living[LIVING_MAX];
    const StormAround around = storm_around(sim, living);
    const uint32_t before = storm->count;
    storm_step(storm, &around, SIM_DT_S);
    if (she_sends_one(sim)) {
        const float facing = sim->hero.facing_rad;
        storm_send(storm, &around, (Vec2){ cosf(facing), sinf(facing) });
    }
    if (storm->count != before) {
        strike_lands(sim);
    }
    const Vec3 her = { around.centre_m.x, around.centre_m.y,
                       terrain_height(&sim->terrain, around.centre_m.x, around.centre_m.y) };
    for (uint32_t i = 0; i < STRIKES_KEPT && i < storm->count; i++) {
        const Strike *strike = &storm->strikes[i];
        if (!strike->is_in_cloud &&
            strike_is_heard(strike, vec3_len(vec3_sub(strike->foot, her)), SIM_DT_S)) {
            thunder_arrives(sim, strike);
        }
    }
    thunder_goes_on(sim);
}

/* the blade has just come down on what she points at */
static bool she_sends_one(const Sim *sim) {
    const HeroSword *sword = &sim->sword;
    return sim->hero_entity != SIM_NO_HERO && sword->move == MOVE_POINTS && sword->rain_falls &&
           sword->time_s >= POINT_IS_DOWN_S && sword->time_s - SIM_DT_S < POINT_IS_DOWN_S;
}

void sim_storm_strike(Sim *sim, Vec2 near_m) {
    Vec2 living[LIVING_MAX];
    const StormAround around = storm_around(sim, living);
    storm_strike(&sim->storm, &around, near_m);
    strike_lands(sim);
}

/* None is in the way of a bolt, she least of all. */
static int32_t living_of(const Sim *sim, Vec2 her, Vec2 out[LIVING_MAX]) {
    int32_t count = 0;
    out[count++] = her;
    if (sim->horse.is_there) {
        out[count++] = horse_at(&sim->horse);
    }
    for (int32_t i = 0; i < sim->deer.count; i++) {
        out[count++] = (Vec2){ sim->deer.deer[i].body.pos.x, sim->deer.deer[i].body.pos.y };
    }
    for (int32_t i = 0; i < sim->villagers.count; i++) {
        const Villager *v = &sim->villagers.all[i];
        if (v->day.stage != DAY_INSIDE) { /* else he has a roof over him */
            out[count++] = (Vec2){ v->body.pos.x, v->body.pos.y };
        }
    }
    return count;
}

/* living: room for them */
static StormAround storm_around(const Sim *sim, Vec2 living[LIVING_MAX]) {
    const Vec3 her = where_she_is(sim);
    return (StormAround){ .regime = sim->atmosphere.regime,
                          .terrain = &sim->terrain,
                          .trees = &sim->trees,
                          .village = &sim->village,
                          .living = living,
                          .living_count = living_of(sim, (Vec2){ her.x, her.y }, living),
                          .centre_m = { her.x, her.y } };
}

static Vec3 where_she_is(const Sim *sim) {
    return sim->hero_entity != SIM_NO_HERO
               ? sim->world.ents[sim->hero_entity].pos
               : (Vec3){ 0.5f * sim->terrain.last_x_m, 0.5f * sim->terrain.last_y_m, 0 };
}

/* ---- what the last bolt does where it strikes ---- */

static void strike_lands(Sim *sim) {
    const Strike *strike = storm_last(&sim->storm);
    if (strike->is_in_cloud || strike->is_aimed) { /* a blade that is held up takes it */
        return;
    }
    switch (strike->what) {
    case STRUCK_TREE: burst_tree(sim, strike->number); break;
    case STRUCK_ROOF: sim_light_roof(sim, (Vec2){ strike->foot.x, strike->foot.y }); break;
    case STRUCK_BANNER: burst_banner(sim, &sim->village.hangings[strike->number]); break;
    case STRUCK_GROUND: burst_ground(sim, strike->foot); break;
    }
}

/* What burns where it split is one of the open fires of the world, high in the tree. Far from her
 * the tree stays whole: pieces of wood are kept near her alone. */
static void burst_tree(Sim *sim, int32_t number) {
    const Tree *tree = &sim->trees.items[number];
    const Vec3 at = vec3_add(tree->foot, trunk_at(tree, BURNS_AT * tree->height_m));
    if (vec3_len(vec3_sub(tree->foot, where_she_is(sim))) < PIECES_WITHIN_M) {
        sim_wood_strike_tree(sim, number);
    }
    if (tree->trunk_m >= WOOD_THIN_TREE_M) {
        Fire *fire = fires_add(&sim->fires, at, TREE_BURNS_WIDE_M);
        if (fire) { /* else as many burn already as can */
            fire->burns = 0;
        }
    }
}

/* The cloth takes it as it takes an arrow that burns: wet, it does not catch. */
static void burst_banner(Sim *sim, const Hanging *banner) {
    const Vec3 top = vec3_add(banner->at, (Vec3){ 0, 0, banner->tall_m });
    const Vec3 middle = vec3_lerp(banner->at, top, POLE_BURSTS_FROM);
    sim_wood_strike_pole(sim, &(WoodStem){ middle, top, HANGING_POST_M, banner->seed });
    const Vec2 blows = vec2_norm(sim->wind.mean_mps), across = { -blows.y, blows.x };
    const Vec2 out = vec2_scale(blows, CLOTH_OUT_M);
    const Vec3 cloth = vec3_add(middle, (Vec3){ out.x, out.y, 0 });
    sim_arrows_burn_through(sim, vec3_sub(cloth, (Vec3){ across.x, across.y, 0 }),
                            vec3_add(cloth, (Vec3){ across.x, across.y, 0 }));
}

/* Steam and thrown water where it is wet, and a black star on the ground. */
static void burst_ground(Sim *sim, Vec3 foot) {
    const Vec2 at = { foot.x, foot.y };
    const uint32_t own = sim->storm.count;
    const bool on_water = skim_water_at_m(sim, at) > SKIM_NO_WATER;
    const Splash splash = { .at = foot, .kg = GROUND_THROWS_KG, .mps = GROUND_THROWS_MPS };
    (void)sim_splash(sim, &splash);
    for (int32_t i = 0; i < STAR_RAYS; i++) {
        const float turn = TAU_F * ((float)i + 0.6f * hash_unit(i, 1, own)) / STAR_RAYS;
        const float long_m = STAR_M * (0.5f + 0.5f * hash_unit(i, 2, own));
        for (float out_m = 0; out_m < long_m && !on_water; out_m += 0.5f * GRASS_FIRE_CELL_M) {
            grass_fire_scorch(&sim->grass_fire, vec2_add(at, vec2_rot((Vec2){ out_m, 0 }, turn)));
        }
        if (i % 2 == 0 && sim->rain.rate_mm_h > 0) {
            const Vec2 aside = vec2_rot((Vec2){ 0.4f * long_m, 0 }, turn);
            sim_splash_hiss(sim, vec3_add(foot, (Vec3){ aside.x, aside.y, 0 }));
        }
    }
}

/* the middle of the crooked trunk so high up, from its foot */
static Vec3 trunk_at(const Tree *tree, float up_m) {
    static TreeForm form; /* too large for the stack */
    tree_form(tree, &form);
    for (int32_t i = 0; i < form.wood_count; i++) {
        const TreeWood *wood = &form.wood[i];
        if (wood->to_swing <= 0 && wood->from.z <= up_m && wood->to.z > up_m) {
            return vec3_lerp(wood->from, wood->to,
                             (up_m - wood->from.z) / (wood->to.z - wood->from.z));
        }
    }
    return (Vec3){ 0, 0, up_m };
}

static void thunder_arrives(Sim *sim, const Strike *strike) {
    const Vec3 she = where_she_is(sim);
    const Vec2 her = { she.x, she.y };
    const Vec2 way = vec2_sub((Vec2){ strike->foot.x, strike->foot.y }, her);
    const float far_m = vec2_len(way);
    const Vec2 from = vec2_add(her, vec2_scale(vec2_norm(way), fminf(far_m, THUNDER_FROM_M)));
    sim->storm.thunder =
        (Shock){ .is_on = true,
                 .at = { from.x, from.y, terrain_height(&sim->terrain, from.x, from.y) },
                 .hard = fmaxf(expf(-far_m / THUNDER_HARD_M), THUNDER_LEAST) };
    if (far_m < FRIGHTENS_WITHIN_M) {
        horse_frighten(&sim->horse, (Vec2){ strike->foot.x, strike->foot.y });
    }
    if (far_m < FRIGHTENS_WITHIN_M && sim->deer.count > 0) {
        deer_frighten(&sim->deer, (Vec2){ strike->foot.x, strike->foot.y });
    }
    for (int32_t i = 0; i < sim->villagers.count && far_m < FOLK_WITHIN_M; i++) {
        Villager *v = &sim->villagers.all[i];
        if (!v->sleeps && v->day.stage != DAY_INSIDE) {
            villager_startle(v, strike->foot);
        }
    }
}

/* through the grass, her clothes and the lanterns */
static void thunder_goes_on(Sim *sim) {
    Shock *push = &sim->storm.thunder;
    if (!push->is_on) {
        return;
    }
    push->age_s += SIM_DT_S;
    push->is_on = push->age_s < SHOCK_LASTS_S;
    grass_feel_shock(&sim->grass, push, SIM_DT_S);
    sim->shock = sim->outfit.shock = push->is_on ? *push : (Shock){ 0 };
}
