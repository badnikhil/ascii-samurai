#include "boat.h"

#include <math.h>

#include "fnv.h"
#include "physics_constants.h"
#include "spring.h"
#include "timestep.h"

#define WATER_KG_M3 1000.0f
#define CELLS_X 12
#define CELLS_Y 5
#define CELLS (CELLS_X * CELLS_Y)
#define SIDE_M 0.4f /* deeper than that it would run full: no cell carries more */
/* Water that has to be moved with a flat plate counts as its mass (strip theory, from memory):
 * rho pi/8 B^2 for each metre going up and down, rho pi/256 B^4 rolling. */
#define HEAVE_KG 1600.0f
#define PITCH_KGM2 1900.0f
#define ROLL_KGM2 110.0f
#define YAW_KGM2 265.0f /* of the hull and the water that turns with it */
/* the waves it sends out take the rocking away: shares of the critical damping, TASTE */
#define HEAVE_DAMPS 0.22f
#define ROCK_DAMPS 0.13f
#define HULL_UP_M 0.25f /* the middle of its own mass, over the bottom */
/* Drag: skin and waves ahead, a plate sideways; from memory of rowing boats of this size */
#define AHEAD_N_S 8.0f
#define AHEAD_N_S2 17.0f
#define ASIDE_N_S 14.0f /* for each metre of it */
#define ASIDE_N_S2 65.0f
#define AIR_FRONT_M2 0.45f
#define AIR_SIDE_M2 1.45f
#define HER_AIR_M2 0.5f
/* wet sand and mud */
#define GROUND_N_M 9000.0f /* a cell, pressed in */
#define GROUND_N_S_M 900.0f
#define GROUND_GRIPS 0.32f
#define GRIPS_FROM_MPS 0.04f

/* the oar */
#define PEG_AHEAD_M (-2.0f)
#define PEG_UP_M 0.56f
#define BLADE_AT_M 1.80f /* from the peg to the middle of what is in the water */
#define BLADE_M2 0.11f
#define BLADE_LIFTS 0.9f /* its lift coefficient: she turns her wrists so that it never stalls */
#define BLADE_DRAGS 0.05f
#define BLADE_BROADSIDE 1.3f /* for a turn: the share of a plate square to its way */
#define SWEEPS_RAD 0.27f
#define SWEEPS_WIDER 0.35f /* for a turn */
#define STROKE_HZ 0.55f
#define HARD_HZ 0.74f
#define PULLS_MOST_N 260.0f /* her arms and back, through the oar */
#define POLES_SWEEP 0.25f /* and hardly to and fro */
#define POLES_N 150.0f /* against the ground, where there is no depth for a stroke */
#define DIP_ROWS_RAD 0.37f
#define DIP_FLOATS_RAD 0.25f /* let go: the blade floats */
#define DIP_OUT_RAD 0.135f
#define TRAILS_S 1.1f /* after the last stroke, then she lifts it out */
#define DIPS_PER_S 7.0f
#define TIP_OVER_BED_M 0.03f
#define DRIPS_PER_S 34.0f
#define DRIPS_FADE_S 1.5f
#define DRIPS_LAST_S 6.0f

const BoatRib BOAT_RIB[BOAT_RIBS] = {
    { -2.05f, 0.46f, 0.05f, 0.56f, 0.50f }, { -1.20f, 0.55f, 0.00f, 0.67f, 0.44f },
    { 0.00f, 0.57f, 0.00f, 0.71f, 0.41f },  { 1.00f, 0.50f, 0.02f, 0.64f, 0.44f },
    { 1.70f, 0.35f, 0.16f, 0.48f, 0.55f },  { 2.25f, 0.17f, 0.36f, 0.26f, 0.70f },
};

typedef struct { /* what acts on the hull: ahead, left, up; and how it turns it */
    Vec3 n;
    float yaw_nm, pitch_nm, roll_nm;
} Push;

static BodyAxes axes_of(const BoatPose *pose);
static float feel_water_and_ground(const Boat *boat, const BoatAround *around, Push *push);
static void feel_drag(const Boat *boat, const BoatAround *around, Vec2 way, Push *push);
static void row(Boat *boat, const BoatAround *around, Vec2 way, float dt_s, Push *push);
static void dip(Boat *boat, const BoatAround *around, float dt_s);
static void drip(Boat *boat, float dt_s);

/* ---- its places ---- */

BoatRib boat_rib_at(float x) {
    int32_t i = 0;
    while (i < BOAT_RIBS - 2 && BOAT_RIB[i + 1].x < x) {
        i++;
    }
    const BoatRib *a = &BOAT_RIB[i], *b = &BOAT_RIB[i + 1];
    const float t = clampf((x - a->x) / (b->x - a->x), 0, 1);
    return (BoatRib){ x, lerpf(a->low_half, b->low_half, t), lerpf(a->low_z, b->low_z, t),
                      lerpf(a->rim_half, b->rim_half, t), lerpf(a->rim_z, b->rim_z, t) };
}

bool boat_has_deck(Vec2 local) {
    const BoatRib rib = boat_rib_at(local.x);
    return local.x > BOAT_RIB[0].x && local.x < BOAT_RIB[BOAT_RIBS - 1].x &&
           fabsf(local.y) < rib.rim_half;
}

static BodyAxes axes_of(const BoatPose *pose) {
    const float c = cosf(pose->heading_rad), s = sinf(pose->heading_rad);
    const float cp = cosf(pose->pitch_rad), cr = cosf(pose->roll_rad);
    const Vec3 fwd = { c * cp, s * cp, sinf(pose->pitch_rad) };
    const Vec3 left = { -s * cr, c * cr, sinf(pose->roll_rad) };
    return (BodyAxes){ fwd, left, vec3_norm(vec3_cross(fwd, left)) };
}

Vec3 boat_point(const BoatPose *pose, Vec3 on_boat) {
    const BodyAxes axes = axes_of(pose);
    return vec3_add(pose->at, body_axes_vector(&axes, on_boat));
}

Vec2 boat_local(const BoatPose *pose, Vec2 at) {
    return vec2_rot(vec2_sub(at, (Vec2){ pose->at.x, pose->at.y }), -pose->heading_rad);
}

BoatPose boat_pose_at(const Boat *boat, float alpha) {
    const BoatPose *a = &boat->prev, *b = &boat->pose;
    return (BoatPose){ vec3_lerp(a->at, b->at, alpha),
                       a->heading_rad + alpha * remainderf(b->heading_rad - a->heading_rad, TAU_F),
                       lerpf(a->pitch_rad, b->pitch_rad, alpha),
                       lerpf(a->roll_rad, b->roll_rad, alpha) };
}

OarPose boat_oar_at(const Boat *boat, float alpha) {
    return (OarPose){ lerpf(boat->oar_prev.sweep_rad, boat->oar.sweep_rad, alpha),
                      lerpf(boat->oar_prev.dip_rad, boat->oar.dip_rad, alpha) };
}

Vec3 boat_oar_point(const OarPose *oar, float along_m) {
    const float up_rad = along_m > 0 ? oar->dip_rad + OAR_BEND_RAD : oar->dip_rad;
    const float over_m = along_m * cosf(up_rad);
    return (Vec3){ PEG_AHEAD_M + over_m * cosf(oar->sweep_rad), over_m * sinf(oar->sweep_rad),
                   PEG_UP_M + along_m * sinf(up_rad) };
}

/* ---- a step ---- */

void boat_lay(Boat *boat, const Terrain *terrain, Vec2 at, float heading_rad, float level_m) {
    const float ground_m = terrain_height(terrain, at.x, at.y);
    *boat = (Boat){ .is_there = true,
                    .pose = { { at.x, at.y, fmaxf(level_m, ground_m) }, heading_rad, 0, 0 },
                    .oar = { 0, DIP_FLOATS_RAD },
                    .keeps_rad = heading_rad };
    const BoatAround calm = { .terrain = terrain, .level_m = level_m };
    for (int32_t i = 0; i < 8 * SIM_HZ; i++) {
        boat_step(boat, &calm, SIM_DT_S);
    }
    boat->dripped = 0;
}

void boat_step(Boat *boat, const BoatAround *around, float dt_s) {
    if (!boat->is_there) {
        return;
    }
    boat->prev = boat->pose;
    boat->oar_prev = boat->oar;
    boat->level_m = around->level_m;
    const float all_kg = BOAT_KG + around->load_kg;
    const Vec2 way = vec2_rot(boat->mps, -boat->pose.heading_rad); /* ahead, left */
    Push push = { { 0, 0, -all_kg * GRAVITY_MPS2 }, 0, 0, 0 };
    boat->aground = feel_water_and_ground(boat, around, &push) / (all_kg * GRAVITY_MPS2);
    feel_drag(boat, around, way, &push);
    row(boat, around, way, dt_s, &push);
    dip(boat, around, dt_s);
    drip(boat, dt_s);
    /* she weighs where she stands, and on the side to which it leans the more the higher that is */
    const float her_n = around->load_kg * GRAVITY_MPS2;
    const float up_kgm = around->load_kg * around->load_at.z + BOAT_KG * HULL_UP_M;
    push.pitch_nm += -her_n * around->load_at.x + up_kgm * GRAVITY_MPS2 * boat->pose.pitch_rad;
    push.roll_nm += -her_n * around->load_at.y + up_kgm * GRAVITY_MPS2 * boat->pose.roll_rad;
    push.roll_nm += up_kgm * way.x * boat->turns_radps; /* it leans out of a turn */

    const Vec2 gains = vec2_scale((Vec2){ push.n.x, push.n.y }, dt_s / all_kg);
    boat->mps = vec2_add(boat->mps, vec2_rot(gains, boat->pose.heading_rad));
    boat->rises_mps += push.n.z * dt_s / (all_kg + HEAVE_KG);
    const float aft2_m2 = around->load_at.x * around->load_at.x;
    boat->turns_radps += push.yaw_nm * dt_s / (YAW_KGM2 + around->load_kg * aft2_m2);
    boat->pitches_radps += push.pitch_nm * dt_s / (PITCH_KGM2 + around->load_kg * aft2_m2);
    boat->rolls_radps += push.roll_nm * dt_s / (ROLL_KGM2 + around->load_kg * 0.4f);

    BoatPose *pose = &boat->pose;
    pose->at = vec3_add(pose->at, vec3_scale((Vec3){ boat->mps.x, boat->mps.y, boat->rises_mps }, dt_s));
    pose->heading_rad = remainderf(pose->heading_rad + boat->turns_radps * dt_s, TAU_F);
    pose->pitch_rad += boat->pitches_radps * dt_s;
    pose->roll_rad += boat->rolls_radps * dt_s;
}

/* Every cell of the bottom pushes aside the water over it, and what is below the ground is pressed
 * out of that. Returns what the ground carries, newtons. */
static float feel_water_and_ground(const Boat *boat, const BoatAround *around, Push *push) {
    const float stern = BOAT_RIB[0].x, long_m = BOAT_RIB[BOAT_RIBS - 1].x - stern;
    const float cell_m = long_m / CELLS_X;
    /* critical damping, shared out over the cells */
    const float all_kg = BOAT_KG + around->load_kg + HEAVE_KG;
    const float n_m = WATER_KG_M3 * GRAVITY_MPS2 * long_m * 0.75f;
    const float slows = 2 * HEAVE_DAMPS * sqrtf(n_m * all_kg) / CELLS;
    const Vec2 turn = { cosf(boat->pose.heading_rad), sinf(boat->pose.heading_rad) };
    float ground_n = 0;
    for (int32_t i = 0; i < CELLS; i++) {
        const float x = stern + ((float)(i / CELLS_Y) + 0.5f) * cell_m;
        const BoatRib rib = boat_rib_at(x);
        const float wide_m = 2 * rib.low_half / CELLS_Y;
        const float y = ((float)(i % CELLS_Y) - 0.5f * (CELLS_Y - 1)) * wide_m;
        const Vec3 at = boat_point(&boat->pose, (Vec3){ x, y, rib.low_z });
        const float up_mps = boat->rises_mps + x * boat->pitches_radps + y * boat->rolls_radps;
        const float under_m = clampf(around->level_m - at.z, 0, SIDE_M);
        float up_n = WATER_KG_M3 * GRAVITY_MPS2 * cell_m * wide_m * under_m;
        up_n -= under_m > 0 ? slows * up_mps : 0;
        const float in_m = terrain_height(around->terrain, at.x, at.y) - at.z;
        if (in_m > 0) {
            const float holds_n = fmaxf(GROUND_N_M * in_m - GROUND_N_S_M * up_mps, 0);
            const Vec2 slides = { boat->mps.x - boat->turns_radps * (turn.y * x + turn.x * y),
                                  boat->mps.y + boat->turns_radps * (turn.x * x - turn.y * y) };
            const Vec2 local = vec2_rot(slides, -boat->pose.heading_rad);
            const float grips = -GROUND_GRIPS * holds_n / (vec2_len(local) + GRIPS_FROM_MPS);
            push->n.x += grips * local.x;
            push->n.y += grips * local.y;
            push->yaw_nm += grips * (x * local.y - y * local.x);
            ground_n += holds_n;
            up_n += holds_n;
        }
        push->n.z += up_n;
        push->pitch_nm += x * up_n;
        push->roll_nm += y * up_n;
    }
    push->pitch_nm -= 2 * ROCK_DAMPS * sqrtf(40000 * PITCH_KGM2) * boat->pitches_radps;
    push->roll_nm -= 2 * ROCK_DAMPS * sqrtf(5000 * ROLL_KGM2) * boat->rolls_radps;
    return ground_n;
}

/* of the water, by pieces along the hull, for it may turn; and of the wind */
static void feel_drag(const Boat *boat, const BoatAround *around, Vec2 way, Push *push) {
    push->n.x -= (AHEAD_N_S + AHEAD_N_S2 * fabsf(way.x)) * way.x;
    const float stern = BOAT_RIB[0].x, piece_m = (BOAT_RIB[BOAT_RIBS - 1].x - stern) / CELLS_X;
    for (int32_t i = 0; i < CELLS_X; i++) {
        const float x = stern + ((float)i + 0.5f) * piece_m;
        const float aside = way.y + x * boat->turns_radps;
        const float n = -(ASIDE_N_S + ASIDE_N_S2 * fabsf(aside)) * aside * piece_m;
        push->n.y += n;
        push->yaw_nm += x * n;
    }
    const float her_m2 = around->load_kg > 0 ? HER_AIR_M2 : 0;
    const Vec2 blows = vec2_sub(vec2_rot(around->wind_mps, -boat->pose.heading_rad), way);
    const float half = 0.5f * AIR_DENSITY_KGM3 * vec2_len(blows);
    push->n.x += half * (AIR_FRONT_M2 + her_m2) * blows.x;
    push->n.y += half * (AIR_SIDE_M2 + her_m2) * blows.y;
    push->yaw_nm += half * her_m2 * blows.y * around->load_at.x;
}

/* ---- the oar ---- */

/* She swings the blade across behind the stern and turns it so that it meets the water a little
 * aslant both ways: the lift on it, square to its way through the water, drives the boat; backing
 * she turns it the other way. For a turn she sets it broadside on every other way across. */
static void row(Boat *boat, const BoatAround *around, Vec2 way, float dt_s, Push *push) {
    BoatWish wish = around->is_rowed ? boat->wish : (BoatWish){ 0, 0, false };
    const bool is_asked = wish.ahead != 0 || wish.left != 0;
    boat->rests_s = is_asked ? 0 : boat->rests_s + dt_s;
    if (wish.left != 0 || !is_asked) {
        boat->keeps_rad = boat->pose.heading_rad;
    }
    if (is_asked && wish.left == 0) {
        const float off = remainderf(boat->keeps_rad - boat->pose.heading_rad, TAU_F);
        wish.left = clampf(2.5f * off - 1.8f * boat->turns_radps, -1, 1);
    }
    boat->works += ((is_asked ? 1.0f : 0.0f) - boat->works) * (1 - expf(-3.5f * dt_s));
    const float was = boat->stroke;
    if (boat->works > 0.03f) {
        boat->stroke += (wish.hard ? HARD_HZ : STROKE_HZ) * dt_s * fminf(2 * boat->works, 1);
        boat->strokes += floorf(2 * boat->stroke) > floorf(2 * was);
        boat->stroke -= floorf(boat->stroke);
    }
    /* the ends of its way are where `stroke` is 0 and a half */
    const float wider = 1 + SWEEPS_WIDER * fabsf(around->is_rowed ? boat->wish.left : 0);
    const float swings = SWEEPS_RAD * wider * boat->works * lerpf(POLES_SWEEP, 1, boat->in_water);
    boat->aside_rad += (around->aside_rad - boat->aside_rad) * (1 - expf(-3 * dt_s));
    const float to = boat->aside_rad - swings * cosf(TAU_F * boat->stroke);
    const float before = boat->oar.sweep_rad;
    boat->oar.sweep_rad += (to - before) * (1 - expf(-14 * dt_s));

    const float peg_z = boat_point(&boat->pose, boat_oar_point(&boat->oar, 0)).z;
    const Vec3 tip = boat_point(&boat->pose, boat_oar_point(&boat->oar, -OAR_BLADE_M));
    const float share = clampf((boat->level_m - tip.z) / 0.35f, 0, 1);
    boat->in_water += (share - boat->in_water) * (1 - expf(-4 * dt_s));
    const bool poles = around->is_rowed && peg_z > tip.z && share < 0.6f &&
                       terrain_height(around->terrain, tip.x, tip.y) > tip.z - 2 * TIP_OVER_BED_M;
    boat->push_n = 0;
    if (poles) { /* against the ground, once each way */
        const float leans = fabsf(sinf(TAU_F * boat->stroke)) * boat->works * (1 - share);
        boat->push_n += POLES_N * leans * wish.ahead;
        push->yaw_nm += POLES_N * leans * 0.8f * wish.left;
    }
    const Vec3 at = boat_oar_point(&boat->oar, -BLADE_AT_M);
    const float aside = (boat->oar.sweep_rad - before) / dt_s * -BLADE_AT_M + way.y +
                        at.x * boat->turns_radps;
    const float meets = hypotf(way.x, aside), sweeps = copysignf(1, aside);
    if (share > 0 && meets > 0.01f) {
        const float half = 0.5f * WATER_KG_M3 * BLADE_M2 * share;
        /* a push to the right behind turns the bow left; on the way back it goes edge on */
        const bool on_this_way = wish.left * aside > 0;
        const float slants = on_this_way ? 1 : 1 - fabsf(wish.left);
        const float lift = half * BLADE_LIFTS * meets * wish.ahead * boat->works * slants;
        const float drag = half * BLADE_DRAGS * meets;
        const float broad = on_this_way ? half * BLADE_BROADSIDE * 1.2f * aside * aside * fabsf(wish.left) : 0;
        const float ahead_n = clampf(lift * fabsf(aside) - drag * way.x, -PULLS_MOST_N, PULLS_MOST_N);
        const float side_n = clampf(-sweeps * (fabsf(lift * way.x) + drag * fabsf(aside) + broad),
                                    -PULLS_MOST_N, PULLS_MOST_N);
        boat->push_n += ahead_n;
        push->n.y += side_n;
        push->yaw_nm += at.x * side_n - at.y * ahead_n;
    }
    push->n.x += boat->push_n + around->shove_n;
}

/* In for a stroke, out when she rests, and never into the ground. */
static void dip(Boat *boat, const BoatAround *around, float dt_s) {
    const float to = !around->is_rowed ? DIP_FLOATS_RAD
                     : boat->rests_s > TRAILS_S ? DIP_OUT_RAD
                                                : DIP_ROWS_RAD;
    const Vec3 peg = boat_point(&boat->pose, boat_oar_point(&boat->oar, 0));
    const Vec3 tip = boat_point(&boat->pose, boat_oar_point(&boat->oar, -OAR_BLADE_M));
    const float bed_m = terrain_height(around->terrain, tip.x, tip.y) + TIP_OVER_BED_M;
    const float most = asinf(clampf((peg.z - bed_m) / OAR_BLADE_M, -0.4f, 0.9f)) - boat->pose.pitch_rad;
    spring_step(&boat->oar.dip_rad, &boat->dip_radps, fminf(to, most), DIPS_PER_S, dt_s);
    boat->oar.dip_rad = fminf(boat->oar.dip_rad, most);
}

/* What runs off the blade gathers along its lower edge and falls, less and less. */
static void drip(Boat *boat, float dt_s) {
    for (int32_t i = 0; i < BOAT_DRIPS && i < boat->dripped; i++) {
        boat->drips[i].age_s += dt_s;
    }
    const Vec3 tip = boat_point(&boat->pose, boat_oar_point(&boat->oar, -OAR_BLADE_M));
    boat->is_wet = tip.z < boat->level_m;
    boat->out_s = boat->is_wet ? 0 : boat->out_s + dt_s;
    if (boat->is_wet || boat->out_s > DRIPS_LAST_S) {
        return;
    }
    /* so many so far since it came out, now and a step ago */
    const float now = DRIPS_PER_S * DRIPS_FADE_S * (1 - expf(-boat->out_s / DRIPS_FADE_S));
    const float before =
        DRIPS_PER_S * DRIPS_FADE_S * (1 - expf(-(boat->out_s - dt_s) / DRIPS_FADE_S));
    if (floorf(now) > floorf(before)) {
        const float back_m = 0.85f * (0.5f + 0.5f * sinf(2.4f * (float)boat->dripped));
        const Vec3 from = boat_point(&boat->pose, boat_oar_point(&boat->oar, -OAR_BLADE_M + back_m));
        const float falls_m = fmaxf(from.z - boat->level_m, 0);
        boat->drips[boat->dripped++ % BOAT_DRIPS] =
            (BoatDrip){ from, 0, sqrtf(2 * falls_m / GRAVITY_MPS2) };
    }
}

uint32_t boat_hash(uint32_t hash, const Boat *boat) {
    if (!boat->is_there) {
        return hash;
    }
    const float parts[] = { boat->pose.at.x,      boat->pose.at.y,       boat->pose.at.z,
                            boat->pose.heading_rad, boat->pose.pitch_rad, boat->pose.roll_rad,
                            boat->mps.x,          boat->mps.y,           boat->turns_radps,
                            boat->oar.sweep_rad,  boat->oar.dip_rad,     boat->stroke };
    return fnv1a_bytes(hash, parts, sizeof parts);
}
