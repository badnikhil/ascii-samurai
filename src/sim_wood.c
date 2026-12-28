#include "sim_wood.h"

#include "hash.h"
#include "sim_grass_fire.h"
#include "village_posts.h"
#include "wood_burn.h"
#include "wood_lantern.h"

#define HER_BLADE_REACHES_M 1.6f /* arms and sword */
#define KEEPS_OFF_M 0.5f /* what falls */
#define STEPS_OFF_MPS 1.2f

#define FRIGHTENS_WITHIN_M 40.0f

#define LIGHTS_EVERY_STEPS 12
#define LIGHTS_LUCK 0.35f  /* that a flame then lights the grass under it */
#define LIGHTS_UNDER_M 0.7f

/* fire on wood goes over to the grass below it */
static void light_grass(Sim *sim) {
    const Wood *wood = &sim->wood;
    const int32_t turn = wood->fire_steps / LIGHTS_EVERY_STEPS;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        Vec3 feet[WOOD_FLAMES];
        const int32_t count = wood_flames(wood, &wood->pieces[i], feet);
        for (int32_t k = 0; k < count; k++) {
            const Vec2 at = { feet[k].x, feet[k].y };
            if (feet[k].z - terrain_height(&sim->terrain, at.x, at.y) < LIGHTS_UNDER_M &&
                hash_unit(i * WOOD_FLAMES + k, turn, sim->seed) < LIGHTS_LUCK) {
                (void)sim_light_grass(sim, at, false);
            }
        }
    }
}

/* a tree that comes down */
static void frighten_animals(Sim *sim) {
    for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
        const WoodKnock *knock = &sim->wood.knocks[i];
        if (knock->kind != WOOD_CROWN || knock->steps != 0) {
            continue;
        }
        const Vec2 at = { knock->at_m.x, knock->at_m.y };
        const Vec3 her = sim->world.ents[sim->hero_entity].pos;
        if (hypotf(at.x - her.x, at.y - her.y) < FRIGHTENS_WITHIN_M) {
            horse_frighten(&sim->horse, at);
            deer_frighten(&sim->deer, at);
        }
    }
}

static WoodAround around_of(Sim *sim) {
    const HeroSword *sword = &sim->sword;
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const bool strikes = has_her && !sim->duel.runs && sword->steps_since_strike == 0;
    const Vec3 tip_by = vec3_sub(sword->sweep.tip, sword->sweep.prev_tip);
    return (WoodAround){ .village = &sim->village,
                         .trees = &sim->trees,
                         .wind = &sim->wind,
                         .terrain = &sim->terrain,
                         .colliders = &sim->colliders,
                         .strike = strikes ? &sword->last_strike : NULL,
                         .blade_was = { sword->sweep.prev_base, sword->sweep.prev_tip },
                         .blade = { sword->sweep.base, sword->sweep.tip },
                         .blade_mps = vec3_scale(tip_by, 1 / SIM_DT_S),
                         .her = has_her ? &sim->world.ents[sim->hero_entity].pos : NULL };
}

/* the piece that the post is by now, or becomes */
static int32_t piece_of_post(Sim *sim, const WoodAround *around, int32_t post) {
    const int32_t prop = sim->village.posts[post].prop;
    for (int32_t i = 0; i < wood_count(&sim->wood) && sim->wood.props_gone[prop]; i++) {
        if (sim->wood.pieces[i].prop == prop) {
            return i;
        }
    }
    return wood_take_prop(&sim->wood, around, prop);
}

/* A level cut through the cord alone: the post is not reached, and what hung on it is loose. */
void sim_wood_cut_cord(Sim *sim, int32_t post) {
    enum { PARTS_MAX = 4 };
    const WoodAround around = around_of(sim);
    const int32_t number = piece_of_post(sim, &around, post);
    const WoodPiece from = sim->wood.pieces[number];
    const Vec3 hook = wood_lantern_hook(&from);
    const Vec3 at = vec3_sub(hook, (Vec3){ 0, 0, 0.5f * VILLAGE_LANTERN_CORD_M });
    const Vec3 out = { 0, 0, 1 }; /* the axes of a post that stands are upright */
    const WoodPlane level = { { out, at.z - from.at.z }, NULL, 0 };
    WoodPiece parts[PARTS_MAX];
    const int32_t count = wood_split(&from, &level, parts, PARTS_MAX);
    if (count > 1) {
        const WoodShove none = { at, { 0, 0, 0 } };
        (void)wood_leave_parts(&sim->wood, number, parts, count, &none, &around);
    }
}

void sim_wood_push_lantern(Sim *sim, int32_t post, Vec2 push_radps) {
    const WoodAround around = around_of(sim);
    LanternSwing *swing = &sim->wood.pieces[piece_of_post(sim, &around, post)].swing;
    swing->speed = vec2_add(swing->speed, push_radps);
}

void sim_wood_step(Sim *sim) {
    const HeroSword *sword = &sim->sword;
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const WoodAround around = around_of(sim);
    wood_step(&sim->wood, &around, SIM_DT_S);
    if (has_her) {
        frighten_animals(sim);
    }
    const Flames flames = sim_flames(sim);
    if (flames_any(&flames) || sim->wood.is_hot) {
        wood_burn_step(&sim->wood, &around, &flames, SIM_DT_S);
        if (sim->wood.fire_steps % LIGHTS_EVERY_STEPS == 0) {
            light_grass(sim);
        }
    }
    for (int32_t i = 0; i < sim->village.post_count; i++) {
        const LanternPost *post = &sim->village.posts[i];
        if (sim->wood.props_gone[post->prop] && !wood_has_flame(&sim->wood, post->prop)) {
            const Vec2 lamp = village_post_lamp_m(post);
            (void)lamp_orders_knock_out(&sim->lamp_orders, lamp, sim_time_s(sim));
        }
    }
    /* on its way back to guard her blade would go through what falls */
    const bool falls = has_her && wood_falls_near(&sim->wood, *around.her, HER_BLADE_REACHES_M);
    sim->sword.holds_end = falls || hero_shy_minds(&sim->shy);
    if (falls && !hero_sword_in_cut(sword)) {
        const Vec2 off = wood_way_off(&sim->wood, *around.her, KEEPS_OFF_M);
        if (vec2_len(off) > 0) {
            hero_take_step(&sim->hero, off, STEPS_OFF_MPS);
        }
    }
}
