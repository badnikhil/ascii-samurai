#include "sim_storm.h"

#include <math.h>

#include "grass_shock.h"
#include "tree_form.h"

#define TREE_BURNS_WIDE_M 0.50f
#define BURNS_AT 0.55f /* of its height: where the bolt has split it */
#define FRIGHTENS_WITHIN_M 900.0f
/* TASTE: as hard as the blow of a sword (shock.h) from beside her; from far off a shiver */
#define THUNDER_HARD_M 700.0f
#define THUNDER_LEAST 0.30f
#define THUNDER_FROM_M 5.0f /* its push comes into sight from the side of the strike */

static StormAround storm_around(const Sim *sim);
static void burn_struck_tree(Sim *sim);
static Vec3 trunk_at(const Tree *tree, float up_m);
static void thunder_arrives(Sim *sim, const Strike *strike);
static void thunder_goes_on(Sim *sim);

void sim_storm_step(Sim *sim) {
    Storm *storm = &sim->storm;
    const StormAround around = storm_around(sim);
    const uint32_t before = storm->count;
    storm_step(storm, &around, SIM_DT_S);
    if (storm->count != before) {
        burn_struck_tree(sim);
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

void sim_storm_strike(Sim *sim, Vec2 near_m) {
    const StormAround around = storm_around(sim);
    storm_strike(&sim->storm, &around, near_m);
    burn_struck_tree(sim);
}

static StormAround storm_around(const Sim *sim) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const Vec3 her = has_her ? sim->world.ents[sim->hero_entity].pos
                             : (Vec3){ 0.5f * sim->terrain.last_x_m, 0.5f * sim->terrain.last_y_m, 0 };
    return (StormAround){ sim->atmosphere.regime, &sim->terrain, &sim->trees, { her.x, her.y } };
}

/* Its fire is one of the open fires of the world, high in the tree. */
static void burn_struck_tree(Sim *sim) {
    const Strike *strike = storm_last(&sim->storm);
    if (strike->tree == STRIKE_NO_TREE) {
        return;
    }
    const Tree *tree = &sim->trees.items[strike->tree];
    const Vec3 at = vec3_add(tree->foot, trunk_at(tree, BURNS_AT * tree->height_m));
    Fire *fire = fires_add(&sim->fires, at, TREE_BURNS_WIDE_M);
    if (fire) { /* else as many burn already as can */
        fire->burns = 0;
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
    const Vec2 her = storm_around(sim).centre_m;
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
