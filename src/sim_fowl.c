#include "sim_fowl.h"

#include "sim_grass_fire.h"
#include "sim_splash.h"
#include "villager_day.h"

/* TASTE: against somebody who walks: how much more they mind */
#define MINDS_VILLAGER 0.6f /* they know them */
#define MINDS_HORSE 1.4f
#define MINDS_STEEL 3.0f
#define MINDS_CUT 4.0f
#define BREAST_UP_M 1.1f
#define THUNDER_WITHIN_M 160.0f /* every one near her */
#define BANG_WITHIN_M 260.0f    /* a shell over the lake: all of the village */
#define CROWN_WITHIN_M 45.0f    /* a tree that comes down */
#define KNOCK_WITHIN_M 12.0f
#define SHOT_MPS 45.0f          /* where she aims: as if it were on its way */
#define STRIKE_KG 0.35f
#define STRIKE_MPS 4.0f

typedef struct {
    FowlThreat all[FOWL_THREATS_MAX];
    int32_t count;
} Threats;

static void add(Threats *threats, FowlThreat threat) {
    if (threats->count < FOWL_THREATS_MAX) {
        threats->all[threats->count++] = threat;
    }
}

static Vec3 breast_of(const Entity *body) {
    return vec3_add(body->pos, (Vec3){ 0, 0, BREAST_UP_M });
}

static void add_her(Threats *threats, const Sim *sim) {
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const bool has_steel = sim->sword.move != MOVE_SHEATHED && sim->sword.move != MOVE_SHEATHE;
    const float minds = hero_sword_in_cut(&sim->sword) ? MINDS_CUT : has_steel ? MINDS_STEEL : 1;
    add(threats, (FowlThreat){ .at = breast_of(her), .mps = her->vel, .shyness = minds });
    const Archery *archery = &sim->archery;
    if (archery->does == ARCHERY_DRAWS) {
        add(threats, (FowlThreat){ .at = breast_of(her),
                                   .mps = vec3_scale(archery->way, SHOT_MPS),
                                   .is_shot = true });
    }
}

static void add_walkers(Threats *threats, const Sim *sim) {
    for (int32_t i = 0; i < sim->villagers.count; i++) {
        const Villager *v = &sim->villagers.all[i];
        if (!v->sleeps && !villager_is_in(v)) {
            add(threats, (FowlThreat){ .at = breast_of(&v->body),
                                       .mps = { v->vel_mps.x, v->vel_mps.y, 0 },
                                       .shyness = MINDS_VILLAGER });
        }
    }
    if (sim->horse.is_there) {
        const Vec2 mps = walker_vel(&sim->horse.walker);
        add(threats, (FowlThreat){ .at = breast_of(&sim->horse.body),
                                   .mps = { mps.x, mps.y, 0 },
                                   .shyness = MINDS_HORSE });
    }
}

/* arrows, thunder, trees that come down, stones and what else is loud */
static void add_what_happens(Threats *threats, const Sim *sim) {
    for (int32_t i = 0; i < arrows_count(&sim->arrows); i++) {
        const Arrow *arrow = &sim->arrows.all[i];
        if (arrow->state == ARROW_FLIES) {
            add(threats, (FowlThreat){ .at = arrow->tip, .mps = arrow->mps, .is_shot = true });
        }
    }
    const Shock *thunder = &sim->storm.thunder;
    if (thunder->is_on && thunder->age_s < 0.2f) {
        add(threats, (FowlThreat){ .at = thunder->at, .within_m = THUNDER_WITHIN_M });
    }
    const BellRing *ring = &sim->bell.ring;
    if (ring->is_on && ring->age_s < 0.2f) {
        add(threats, (FowlThreat){ .at = ring->at, .within_m = BELL_RING_ENDS_M });
    }
    const Vec3 middle = { sim->village.middle_m.x, sim->village.middle_m.y, 0 };
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < sim->fireworks.count; i++) {
        const Firework *one = &sim->fireworks.all[i];
        const float far_m = vec3_len(vec3_sub(one->burst_at, middle));
        if (firework_is_heard(one, one->flies_s, far_m, 0.2f)) {
            add(threats, (FowlThreat){ .at = one->burst_at, .within_m = BANG_WITHIN_M });
        }
    }
    for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
        const WoodKnock *knock = &sim->wood.knocks[i];
        if (knock->steps == 0 && knock->hard > 0) {
            const bool is_tree = knock->kind == WOOD_CROWN;
            add(threats, (FowlThreat){ .at = knock->at_m,
                                       .within_m = is_tree ? CROWN_WITHIN_M : KNOCK_WITHIN_M });
        }
    }
    for (int32_t i = 0; i < sim->bodies.impact_count; i++) {
        add(threats, (FowlThreat){ .at = sim->bodies.impacts[i].pos,
                                   .within_m = 0.5f * KNOCK_WITHIN_M });
    }
}

static FowlSurroundings surroundings(const Sim *sim, const Threats *threats) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const Vec2 middle = sim->village.middle_m;
    return (FowlSurroundings){
        .land = sim_land(sim),
        .village = &sim->village,
        .bell = &sim->bell,
        .trees = &sim->trees,
        .grass = &sim->grass,
        .colliders = &sim->colliders,
        .roofs = &sim->roof_fires,
        .flames = sim_flames(sim),
        .threats = threats->all,
        .threat_count = threats->count,
        .her = has_her ? sim->world.ents[sim->hero_entity].pos : (Vec3){ middle.x, middle.y, 0 },
        .sun_up = sim->sky.sun_dir.z,
        .rain_mm_h = sim->rain.rate_mm_h,
        .dt_s = SIM_DT_S,
    };
}

void sim_fowl_settle(Sim *sim) {
    Threats people = { .count = 0 };
    add_walkers(&people, sim);
    const FowlSurroundings around = surroundings(sim, &people);
    fowls_settle(&sim->fowls, &around, rng_stream_seed(sim->seed, RNG_STREAM_FOWL));
}

void sim_fowl_step(Sim *sim) {
    if (sim->fowls.count == 0) {
        return;
    }
    Threats threats = { .count = 0 };
    if (sim->hero_entity != SIM_NO_HERO) {
        add_her(&threats, sim);
    }
    add_walkers(&threats, sim);
    add_what_happens(&threats, sim);
    const FowlSurroundings around = surroundings(sim, &threats);
    const uint32_t struck = sim->fowls.struck;
    fowls_step(&sim->fowls, &around);
    if (sim->fowls.struck != struck) {
        (void)sim_splash(sim, &(Splash){ .at = sim->fowls.struck_at,
                                         .kg = STRIKE_KG,
                                         .mps = STRIKE_MPS });
    }
}
