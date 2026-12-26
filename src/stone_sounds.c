#include "stone_sounds.h"

#include <math.h>

#include "physics_constants.h"
#include "struck.h"

/* The pool tells of blows against the ground only, so a blow is what changes a stone's speed by
 * more than this in one step. Lying, rolling and flying change it by less. */
#define BLOW_MPS 0.5f
/* The table holds for a stone of this mass and size that is stopped from this speed. */
#define TABLE_NS (1.4f * 4.0f)
#define TABLE_RADIUS_M 0.05f
#define REACH_M 0.25f /* so far from its middle may be what it hit in the step that is over */
#define REACH_MAX 8
#define DULLER_PER_GRASS_M 8.0f /* as under her feet */
#define ROLLS_FROM_MPS 0.15f
#define ROLL_EVERY_STEPS 3
#define ROLL_PART 0.05f /* of a blow at that speed */
#define ROLL_RISE_S 0.02f
#define ROLL_FADE_S 0.05f

/* A stone of 5 cm on another touches it for 0.3 ms at 2 m/s (Hertz), so it clicks at some 1.5 kHz
 * and above; its own tones are above 20 kHz. Soft ground holds it for longer: a thud. The levels
 * are TASTE: no measurements were found. */
/* clang-format off */
static const StruckSound STONE_ON[FOOTING_KINDS] = {
    [FOOTING_SOIL]     = {   98, 0.030f, 64, 0.002f, 0.024f, 68, {  250, 2400,  9000 } },
    [FOOTING_SAND]     = {   70, 0.028f, 56, 0.008f, 0.050f, 63, {  400, 3500, 20000 } },
    [FOOTING_WET_SAND] = {   85, 0.028f, 62, 0.004f, 0.035f, 65, {  250, 2400, 12000 } },
    [FOOTING_STONE]    = { 1700, 0.005f, 69, 0.000f, 0.006f, 74, { 1200, 9000, 48000 } },
    [FOOTING_PEBBLES]  = { 1500, 0.005f, 64, 0.001f, 0.060f, 70, { 1500, 8500,   900 } },
    [FOOTING_WOOD]     = {  290, 0.040f, 70, 0.001f, 0.012f, 68, {  400, 4000, 48000 } },
    /* the hole that closes over it, some 9 mm of air: 3.26 m/s over the radius (Minnaert) */
    [FOOTING_WATER]    = {  360, 0.060f, 68, 0.010f, 0.110f, 66, {  400, 4500,  4000 } },
    [FOOTING_SNOW]     = {   75, 0.020f, 48, 0.014f, 0.050f, 54, {  250, 2000,  2500 } },
};
/* clang-format on */

typedef struct { /* a stone after the step */
    BodyId id;
    Vec3 at, vel_mps;
    float radius_m, mass_kg;
} Stone;

static Stone stone_of(const Bodies *bodies, BodyId id);
static bool blade_hit(const HeroSword *sword, BodyId id);
static bool what_it_hit(const Sim *sim, const Stone *stone, PavedAt paved_at, Footing *out_thing);
static float stone_gap_m(const Sim *sim, const Stone *stone);
static void add_stone(StoneSounds *sounds, const Stone *stone, const Footing *thing, float hardness,
                      const Ears *ears, SoundStep *out);
static void add_roll(StoneSounds *sounds, const Stone *stone, const Footing *ground,
                     const Ears *ears, SoundStep *out);

void stone_sounds_init(StoneSounds *sounds, const Sim *sim) {
    *sounds = (StoneSounds){ .thrown = sim->stones.thrown };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 3));
}

void stone_sounds_hear(StoneSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                       SoundStep *out) {
    const Stones *stones = &sim->stones;
    const int32_t first = stones->thrown > STONES_MAX ? stones->thrown - STONES_MAX : 0;
    Stone rolling[STONES_MAX];
    int32_t roll_count = 0;
    sounds->roll_in_steps =
        sounds->roll_in_steps > 0 ? sounds->roll_in_steps - 1 : ROLL_EVERY_STEPS - 1;
    for (int32_t n = first; n < stones->thrown; n++) {
        const int32_t place = n % STONES_MAX;
        const Stone stone = stone_of(&sim->bodies, stones->ids[place]);
        const Vec3 was_mps = sounds->vel_mps[place];
        sounds->vel_mps[place] = stone.vel_mps;
        if (n >= sounds->thrown || (sim->bodies.flags[stone.id] & BODY_ASLEEP) ||
            blade_hit(&sim->sword, stone.id)) {
            continue;
        }
        Vec3 blow_mps = vec3_sub(stone.vel_mps, was_mps);
        blow_mps.z += GRAVITY_MPS2 * SIM_DT_S;
        const float by_mps = vec3_len(blow_mps);
        Footing thing;
        if (by_mps > BLOW_MPS && what_it_hit(sim, &stone, paved_at, &thing)) {
            add_stone(sounds, &stone, &thing, stone.mass_kg * by_mps / TABLE_NS, ears, out);
        } else if (sounds->roll_in_steps == 0 && bodies_is_grounded(&sim->bodies, stone.id) &&
                   vec3_len(stone.vel_mps) > ROLLS_FROM_MPS) {
            rolling[roll_count++] = stone;
        }
    }
    for (int32_t i = 0; i < roll_count; i++) { /* a full step leaves out these, not the blows */
        const Footing under = footing_of_ground(sim, paved_at, rolling[i].at);
        add_roll(sounds, &rolling[i], &under, ears, out);
    }
    sounds->thrown = stones->thrown;
}

static Stone stone_of(const Bodies *b, BodyId id) {
    return (Stone){ id,
                    { b->pos_x[id], b->pos_y[id], b->pos_z[id] },
                    { b->vel_x[id], b->vel_y[id], b->vel_z[id] },
                    b->radius_m[id],
                    b->mass_kg[id] };
}

/* that is heard in sword_sounds.c */
static bool blade_hit(const HeroSword *sword, BodyId id) {
    return sword->steps_since_strike == 0 && sword->last_strike.body == id;
}

/* The ground if the pool says so, else the nearest solid thing or other stone. Of two stones that
 * meet both sound. */
static bool what_it_hit(const Sim *sim, const Stone *stone, PavedAt paved_at, Footing *out_thing) {
    const Bodies *b = &sim->bodies;
    for (int32_t i = 0; i < b->impact_count; i++) {
        if (b->impacts[i].body == stone->id) {
            *out_thing = footing_of_ground(sim, paved_at, b->impacts[i].pos);
            return true;
        }
    }
    ColliderId near[REACH_MAX];
    const float reach_m = stone->radius_m + REACH_M;
    const int32_t count = colliders_query_circle(
        &sim->colliders, (Vec2){ stone->at.x, stone->at.y }, reach_m, near, REACH_MAX);
    float nearest_m = reach_m;
    for (int32_t i = 0; i < count; i++) {
        const Collider *thing = colliders_get(&sim->colliders, near[i]);
        const float gap_m = shape_gap(&thing->shape, stone->at).gap_m;
        if (gap_m < nearest_m) {
            nearest_m = gap_m;
            *out_thing = (Footing){ footing_of_surface(&thing->surface), 0 };
        }
    }
    if (stone_gap_m(sim, stone) < nearest_m) {
        *out_thing = (Footing){ FOOTING_STONE, 0 };
        return true;
    }
    return nearest_m < reach_m;
}

/* from its middle to the nearest other stone */
static float stone_gap_m(const Sim *sim, const Stone *stone) {
    const int32_t lying = sim->stones.thrown < STONES_MAX ? sim->stones.thrown : STONES_MAX;
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < lying; i++) {
        const Stone other = stone_of(&sim->bodies, sim->stones.ids[i]);
        if (other.id != stone->id) {
            const float apart_m = vec3_len(vec3_sub(other.at, stone->at));
            nearest_m = fminf(nearest_m, apart_m - other.radius_m);
        }
    }
    return nearest_m;
}

/* a bigger one sounds lower */
static void add_stone(StoneSounds *sounds, const Stone *stone, const Footing *thing, float hardness,
                      const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const float higher = TABLE_RADIUS_M / stone->radius_m;
    *strike = struck(&sounds->rng, &STONE_ON[thing->kind], hardness);
    strike->tone_hz *= higher;
    strike->noise.high_hz *= higher;
    strike->noise_pa /= 1 + DULLER_PER_GRASS_M * thing->grass_m;
    ears_place(ears, stone->at, strike);
}

static void add_roll(StoneSounds *sounds, const Stone *stone, const Footing *ground,
                     const Ears *ears, SoundStep *out) {
    const float hardness = ROLL_PART * stone->mass_kg * vec3_len(stone->vel_mps) / TABLE_NS;
    const int32_t first = out->strike_count;
    add_stone(sounds, stone, ground, hardness, ears, out);
    for (int32_t i = first; i < out->strike_count; i++) {
        out->strikes[i].tone_pa = 0;
        out->strikes[i].rise_s = ROLL_RISE_S;
        out->strikes[i].noise_fade_s = ROLL_FADE_S;
    }
}
