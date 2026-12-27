#include "sim_wood.h"

#include "village_posts.h"

#define HER_BLADE_REACHES_M 1.6f /* arms and sword */
#define KEEPS_OFF_M 0.5f /* what falls */
#define STEPS_OFF_MPS 1.2f

void sim_wood_step(Sim *sim) {
    const HeroSword *sword = &sim->sword;
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const bool strikes = has_her && !sim->duel.runs && sword->steps_since_strike == 0;
    const Vec3 tip_by = vec3_sub(sword->sweep.tip, sword->sweep.prev_tip);
    const WoodAround around = { .village = &sim->village,
                                .terrain = &sim->terrain,
                                .colliders = &sim->colliders,
                                .strike = strikes ? &sword->last_strike : NULL,
                                .blade_was = { sword->sweep.prev_base, sword->sweep.prev_tip },
                                .blade = { sword->sweep.base, sword->sweep.tip },
                                .blade_mps = vec3_scale(tip_by, 1 / SIM_DT_S),
                                .her = has_her ? &sim->world.ents[sim->hero_entity].pos : NULL };
    wood_step(&sim->wood, &around, SIM_DT_S);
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
