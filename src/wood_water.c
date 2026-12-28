/* A piece of wood in water: what is under the surface is carried by the water it pushes aside, the
 * current takes it along, and as it goes in it splashes. Its corners stand for all of it, each for
 * the same share. */
#include "physics_constants.h"
#include "river_flow.h"
#include "sim.h"
#include "wood.h"

#define WATER_KG_M3 1000.0f
#define SOFT_M 0.05f        /* a corner goes under over so much of its way: it stands for the wood round it */
#define ASKS_EVERY 8        /* PERF: steps, for the level and the current */
#define DRAG 1.0f           /* coefficient of a round beam across the stream */
#define CLINGS_N_S_M3 60.0f /* the slow part of the drag, for each m2 and m/s */
#define FULL_FLOW_DEPTH_M 0.5f /* the river runs slower where it is shallower, */
#define SLOWEST_FLOW 0.2f      /* down to this share */
#define ENTERS_STEPS 6      /* a splash is told when so much of the way in is over */
#define ENTERS_AGAIN_STEPS 25
#define SPLASH_LEAST_NS 0.8f
#define PUTS_OUT_AT 0.12f   /* of it under water: a flame is out */

static float under(const WoodPiece *piece, Vec3 at) {
    return clampf((piece->water.level_m - at.z) / SOFT_M + 0.5f, 0, 1);
}

void wood_water_look(Wood *wood, WoodPiece *piece, const WoodAround *around) {
    WoodWater *water = &piece->water;
    const uint32_t turn = around->sim->clock.step + (uint32_t)(piece - wood->pieces);
    if (turn % ASKS_EVERY != 0 && water->is_known) {
        return;
    }
    water->is_known = true;
    /* one end of it may lie on the bank */
    const Vec3 middle = vec3_add(wood->origin, piece->at);
    const Vec3 ahead = body_axes_vector(&piece->axes, (Vec3){ 0, 0, 0.8f * piece->reach_m });
    float level_m = -INFINITY;
    for (int32_t i = -1; i <= 1; i++) {
        const Vec3 at = vec3_add(middle, vec3_scale(ahead, (float)i));
        level_m = fmaxf(level_m, skim_water_at_m(around->sim, (Vec2){ at.x, at.y }));
    }
    water->level_m = level_m - wood->origin.z;
    water->flow_mps = (Vec2){ 0, 0 };
    if (water->share > 0 && around->sim->biomes.biome) {
        const Vec2 at = { middle.x, middle.y };
        const float deep_m = level_m - terrain_height(around->terrain, at.x, at.y);
        const float part = cbrtf(clampf(deep_m / FULL_FLOW_DEPTH_M, 0, 1));
        water->flow_mps = vec2_scale(river_flow_near(around->terrain, at),
                                     fmaxf(part * part, SLOWEST_FLOW));
    }
}

/* on one place that stands for so much wood */
static float push_at(WoodPiece *piece, Vec3 at, float kg, float dt_s) {
    const float share = under(piece, at);
    if (share <= 0) {
        return 0;
    }
    const float m3 = share * kg / piece->timber.kg_per_m3, thick_m = piece->timber.thick_m;
    const Vec3 arm = vec3_sub(at, piece->at);
    const Vec3 vel =
        vec3_add(piece->vel_mps, vec3_cross(wood_spin_of(piece, piece->momentum), arm));
    const Vec2 flow = piece->water.flow_mps;
    const Vec3 past = { flow.x - vel.x, flow.y - vel.y, -vel.z };
    const float across_m2 = m3 / (0.25f * PI_F * thick_m); /* of a beam as thick as that */
    const float drags = across_m2 * (0.5f * WATER_KG_M3 * DRAG * vec3_len(past) + CLINGS_N_S_M3);
    Vec3 force = vec3_scale(past, fminf(drags, 0.5f * kg / dt_s));
    force.z += WATER_KG_M3 * GRAVITY_MPS2 * m3;
    const Vec3 impulse_ns = vec3_scale(force, dt_s);
    wood_push(piece, impulse_ns, vec3_cross(arm, impulse_ns));
    return share * kg;
}

void wood_water_push(WoodPiece *piece, float dt_s) {
    if (piece->water.level_m < piece->at.z - piece->reach_m - SOFT_M) {
        piece->water.share = 0;
        return;
    }
    float trunk_kg = piece->mass_kg, wet_kg = 0;
    for (int32_t i = 0; i < piece->tree.bough_count; i++) {
        const FelledBough *bough = &piece->tree.boughs[i];
        trunk_kg -= bough->kg;
        wet_kg += push_at(piece, wood_from_piece(piece, bough->at), bough->kg, dt_s);
    }
    const float each_kg = trunk_kg / (float)piece->corner_count;
    for (int32_t i = 0; i < piece->corner_count; i++) {
        wet_kg += push_at(piece, wood_from_piece(piece, piece->corners[i]), each_kg, dt_s);
    }
    const float was = piece->water.share, share = wet_kg / piece->mass_kg;
    piece->water.share = share;
    if (share > was) {
        piece->water.enters_kg += (share - was) * piece->mass_kg;
        piece->water.enters_mps = fmaxf(piece->water.enters_mps, vec3_len(piece->vel_mps));
    }
}

/* the two wet corners that lie farthest apart, or nearly */
static void find_line(WoodPiece *piece) {
    Vec3 *line[2] = { &piece->water.enters_from, &piece->water.enters_to };
    Vec3 from = piece->at;
    for (int32_t end = 0; end < 2; end++) {
        float far_m = -1;
        for (int32_t i = 0; i < piece->corner_count; i++) {
            const Vec3 at = wood_from_piece(piece, piece->corners[i]);
            const float m = vec3_len(vec3_sub(at, from));
            if (under(piece, at) > 0 && m > far_m) {
                far_m = m;
                *line[end] = at;
            }
        }
        from = *line[0];
    }
}

void wood_water_end_step(Wood *wood, WoodPiece *piece) {
    WoodWater *water = &piece->water;
    if (water->share <= 0) {
        water->enters_steps = 0;
        water->enters_kg = water->enters_mps = 0;
        return;
    }
    water->enters_steps++;
    if (water->enters_steps == ENTERS_STEPS) {
        const float ns = water->enters_kg * water->enters_mps;
        if (ns > SPLASH_LEAST_NS) {
            find_line(piece);
            wood_tell(wood, &(WoodKnock){ .kind = WOOD_SPLASH,
                                          .at_m = vec3_add(wood->origin, water->enters_from),
                                          .to_m = vec3_add(wood->origin, water->enters_to),
                                          .kg = water->enters_kg,
                                          .hard = ns });
        }
    } else if (water->enters_steps > ENTERS_AGAIN_STEPS) { /* the rest of it may fall in later */
        water->enters_steps = 0;
        water->enters_kg = water->enters_mps = 0;
    }
    if ((piece->fire.burns || piece->has_flame) && water->share > PUTS_OUT_AT) {
        piece->fire.burns = piece->has_flame = false;
        piece->fire.heat = piece->fire.flames = 0;
        const Vec3 at = vec3_add(wood->origin, piece->at);
        wood_tell(wood, &(WoodKnock){ .kind = WOOD_HISS, .at_m = at, .to_m = at });
    }
}
