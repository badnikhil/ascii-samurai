#include "sim_whet.h"

#include "grass_trail.h"
#include "hash.h"

#define ASKS_WAYS 24
#define ASKS_EVERY_M 0.04f
#define SHORE_FAR_M 1.5f      /* she goes there with the step in which she kneels down */
#define SHORE_DEEP_M 0.02f    /* there it is water */
#define SHORE_STEEP_M 0.16f   /* no place to kneel */
#define WATER_LOW_M 0.35f     /* below her knees: her ladle does not reach it */
#define KNEELS_FROM_MPS 0.35f /* while she goes faster she does not */
#define SALT 0x57a1eu
#define PRESSES_M 0.48f       /* the grass under her and her things */

typedef struct {
    Vec2 at, way; /* where the water begins, and the way there from her */
    float level_m;
} Shore;

static bool water_at(const Sim *sim, Vec2 at, float *out_level_m);
static bool shore_near(const Sim *sim, Vec2 from, float faces_rad, Shore *out);
static void press_grass(Grass *grass, Vec2 at_m);

bool sim_kneel(Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO || whetstone_runs(&sim->whetstone)) {
        return false;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    Shore shore = { { 0, 0 }, { 0, 0 }, 0 };
    if (!shore_near(sim, (Vec2){ her->pos.x, her->pos.y }, sim->hero.facing_rad, &shore)) {
        return false;
    }
    const Vec2 seat = vec2_sub(shore.at, vec2_scale(shore.way, WHET_WATER_AHEAD_M));
    const Vec3 at = { seat.x, seat.y, terrain_height(&sim->terrain, seat.x, seat.y) };
    const Skeleton stands = sim->gait.body;
    entity_place(her, at);
    her->grounded = true;
    sim->hero.facing_rad = atan2f(shore.way.y, shore.way.x);
    hero_stand_still(&sim->hero);
    whetstone_begin(&sim->whetstone, at, sim->hero.facing_rad, shore.level_m - at.z,
                    hash2_u32((int32_t)sim->seed, 0, SALT));
    whet_pose_begin(&sim->whet_pose, &sim->whetstone, &stands);
    press_grass(&sim->grass, seat);
    press_grass(&sim->grass, vec2_add(seat, vec2_scale(shore.way, WHET_STAND_AT_M.x)));
    return true;
}

void sim_whet_keys(Sim *sim, const Input *in) {
    Whetstone *whet = &sim->whetstone;
    if (!whetstone_runs(whet)) {
        const bool is_free = sim->sword.move == MOVE_SHEATHED && !sim->duel.runs && !sim->sit.sits;
        if (in->pressed[ACT_SIT] && is_free) {
            const HeroMotion goes = sim_hero_motion(sim);
            const bool is_calm = vec3_len(goes.vel) < KNEELS_FROM_MPS;
            if (is_calm && !sim_kneel(sim)) {
                return; /* no water here */
            }
        }
        return;
    }
    const WhetDoing was = whet->doing;
    whetstone_step(whet, in, &sim->edge, SIM_DT_S);
    const EntitySurroundings around = { &sim->terrain, &sim->colliders };
    const HeroMotion motion = sim_hero_motion(sim);
    if (whet->doing == WHET_RISES && was != WHET_RISES) {
        HeroGait stands = { 0 };
        hero_gait_stand(&stands, &motion, &around);
        sim->whet_pose.stood = stands.body;
    } else if (whet->doing == WHET_NOT) {
        const Skeleton last = sim->gait.body;
        hero_gait_stand(&sim->gait, &motion, &around);
        memcpy(sim->gait.body.prev, last.joint, sizeof last.joint);
        hero_cloth_stand_up(&sim->outfit, 1);
        sim->sit.hands_left = 0;
    }
}

void sim_whet_body_step(Sim *sim, const SwordSurroundings *around) {
    const Whetstone *whet = &sim->whetstone;
    const WhetHer her = { &sim->gait.body, &sim->sword, &sim->sit };
    whet_pose_step(&sim->whet_pose, whet, &her, around, SIM_DT_S);
    const float left_s = whetstone_lasts_s(whet->doing) - whet->doing_s;
    const float share = fminf(SIM_DT_S / fmaxf(0.8f * left_s, SIM_DT_S), 0.999f);
    if (whet->doing == WHET_KNEELS) {
        hero_cloth_sit_down(&sim->outfit, share, whet->at.z);
    } else if (whet->doing == WHET_RISES) {
        hero_cloth_stand_up(&sim->outfit, share);
    }
}

static bool water_at(const Sim *sim, Vec2 at, float *out_level_m) {
    const KoiPond *pond = &sim->koi.pond;
    if (pond->half_m.x > 0) {
        *out_level_m = pond->surface_m;
        return koi_shore(pond, at) < 1;
    }
    if (!sim->biomes.biome) {
        return false;
    }
    *out_level_m = biomes_water_level_m(&sim->biomes, &sim->terrain, at);
    return *out_level_m > terrain_height(&sim->terrain, at.x, at.y) + SHORE_DEEP_M;
}

/* the nearest one, those before her first */
static bool shore_near(const Sim *sim, Vec2 from, float faces_rad, Shore *out) {
    float best_m = SHORE_FAR_M;
    bool is_there = false;
    for (int32_t i = 0; i < ASKS_WAYS; i++) {
        const float off_rad = TAU_F * (float)i / ASKS_WAYS;
        const Vec2 way = { cosf(faces_rad + off_rad), sinf(faces_rad + off_rad) };
        const float aside = 0.25f * (1 - cosf(off_rad));
        for (float far_m = ASKS_EVERY_M; far_m + aside < best_m; far_m += ASKS_EVERY_M) {
            const Vec2 at = vec2_add(from, vec2_scale(way, far_m));
            float level_m;
            if (!water_at(sim, at, &level_m)) {
                continue;
            }
            const Vec2 seat = vec2_sub(at, vec2_scale(way, WHET_WATER_AHEAD_M));
            const Vec2 stand = vec2_add(seat, vec2_scale(way, WHET_STAND_AT_M.x));
            const float seat_m = terrain_height(&sim->terrain, seat.x, seat.y);
            const float stand_m = terrain_height(&sim->terrain, stand.x, stand.y);
            float seat_level_m;
            if (fabsf(seat_m - stand_m) < SHORE_STEEP_M && seat_m - level_m < WATER_LOW_M &&
                !water_at(sim, seat, &seat_level_m)) {
                *out = (Shore){ at, way, level_m };
                best_m = far_m + aside;
                is_there = true;
            }
            break;
        }
    }
    return is_there;
}

/* she kneels on it: it lies, and rises again as after any tread */
static void press_grass(Grass *grass, Vec2 at_m) {
    const Vec2 half = { PRESSES_M, PRESSES_M };
    const GroundRect cells = ground_clip(
        grass->grid, ground_rect_covering(vec2_sub(at_m, half), vec2_add(at_m, half)));
    for (int32_t iy = cells.iy0; iy < cells.iy1; iy++) {
        for (int32_t ix = cells.ix0; ix < cells.ix1; ix++) {
            const Vec2 off = vec2_sub(ground_cell_centre((GroundCell){ ix, iy }), at_m);
            if (vec2_len(off) < PRESSES_M) {
                grass->lying[ground_index(grass->grid, ix, iy)] = GRASS_LEVEL_MAX;
            }
        }
    }
}
