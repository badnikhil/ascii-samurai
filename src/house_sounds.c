#include "house_sounds.h"

#include "struck.h"

/* TASTE: a wall of thin wood and paper under a roof of tiles takes some 14 dB and all that is
 * bright. The rain on the roof is what one hears best inside. */
#define WALL_LEAVES 0.20f
#define WALL_ROOF_LEAVES 0.55f
#define WALL_HZ 750.0f
#define OPEN_LEAVES 0.62f /* and with the door wide open */
#define OPEN_HZ 5200.0f
/* TASTE: the fire at 1 m: a soft flutter of 40 dB (55 in the open), and cracks of 50 to 68 */
#define FIRE_DB 40.0f
#define OPEN_FIRE_DB 55.0f /* so wide a one in the open, */
#define FIRE_DB_WIDE_M 0.40f
#define GRASS_FIRE_WIDE_M 0.45f
#define GRASS_FIRE_BURNS 0.6f /* of one cell in full flames */
#define GRASS_FIRE_MOST 5.0f
#define WOOD_AS_CELLS 2.0f /* a thing of wood sounds as so many of them, */
#define ROOF_AS_CELLS 5.0f /* and a cell of a roof */
#define HISS_DB 12.0f /* and so much more in hard rain */
#define CRACKS_PER_S 2.2f
#define CRACKLES_PER_S 26.0f
#define CRACKLE_LASTS_S 0.35f
#define FIRE_UP_M 0.3f
/* the groove at the speed of a hand */
#define ROLL_DB 57.0f
#define ROLL_TABLE_MPS 0.8f
#define KNOCK_TABLE_MPS 0.4f

static const StruckSound CRACK = { 0, 0.01f, 0, 0.0004f, 0.007f, 58, { 900, 9000, 48000 } };
static const StruckSound POP = { 310, 0.012f, 54, 0.0005f, 0.012f, 62, { 500, 6000, 48000 } };
/* light wood on a post, paper rattling in its lattice */
static const StruckSound KNOCK = { 185, 0.045f, 66, 0.001f, 0.030f, 66, { 250, 3600, 48000 } };
static const StruckSound RATTLE = { 0, 0.01f, 0, 0.002f, 0.060f, 54, { 900, 5000, 2600 } };

static void dulled(SoundBed *bed, float leaves, float most_hz);
static void shut_out(const Dwelling *house, SoundStep *out);
static float loose_flames(const Sim *sim);
static Fire heard_in_grass(const Sim *sim);
static void hear_open_fire(HouseSounds *sounds, const Sim *sim, const Ears *ears,
                           SoundStep *out);
static void hear_fire(HouseSounds *sounds, const Sim *sim, const Ears *ears, bool inside,
                      SoundStep *out);
static void crackle(HouseSounds *sounds, const Ears *ears, Vec3 at, float burns, SoundStep *out);
static void hear_door(HouseSounds *sounds, const Dwelling *house, const Ears *ears,
                      SoundStep *out);
static void add(HouseSounds *sounds, const StruckSound *what, float hardness, const Ears *ears,
                Vec3 at, SoundStep *out);

void house_sounds_init(HouseSounds *sounds, const Sim *sim) {
    *sounds = (HouseSounds){ 0 };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 40));
}

void house_sounds_hear(HouseSounds *sounds, const HearingFrom *from, SoundStep *out) {
    const Dwelling *house = &from->sim->house;
    const Ears ears = hearing_ears(from);
    if (from->sim->fires.count > 0 || loose_flames(from->sim) > 0) {
        hear_open_fire(sounds, from->sim, &ears, out);
    }
    if (!house->is_there) {
        return;
    }
    if (house->within > 0) {
        shut_out(house, out);
    }
    hear_fire(sounds, from->sim, &ears, house->within > 0.5f, out);
    hear_door(sounds, house, &ears, out);
}

static float through(const Dwelling *house, float wall, float open) {
    return lerpf(wall, open, sqrtf(house_open_share(house)));
}

static void dulled(SoundBed *bed, float leaves, float most_hz) {
    bed->pa.left *= leaves;
    bed->pa.right *= leaves;
    bed->noise.high_hz = fminf(bed->noise.high_hz, most_hz);
    bed->noise.low_hz = fminf(bed->noise.low_hz, 0.5f * most_hz);
}

/* What sounds out there. Her own steps, her sword and what is struck in the room stay as they are:
 * drops and animals alone are of the choir. */
static void shut_out(const Dwelling *house, SoundStep *out) {
    const float within = house->within;
    const float leaves = lerpf(1, through(house, WALL_LEAVES, OPEN_LEAVES), within);
    const float roof = lerpf(1, through(house, WALL_ROOF_LEAVES, OPEN_LEAVES), within);
    const float most_hz = lerpf(SOUND_HZ / 2, through(house, WALL_HZ, OPEN_HZ), within);
    for (int32_t kind = 0; kind < SOUND_BEDS; kind++) {
        dulled(&out->bed[kind], kind == SOUND_BED_RAIN_HARD ? roof : leaves, most_hz);
    }
    for (int32_t i = 0; i < out->strike_count; i++) {
        SoundStrike *strike = &out->strikes[i];
        if (strike->is_choir) {
            strike->gain.left *= leaves;
            strike->gain.right *= leaves;
            strike->air_hz = strike->air_hz > 0 ? fminf(strike->air_hz, most_hz) : most_hz;
        }
    }
}

/* of all houses; when one burns, *at is moved to the middle of the largest fire */
static float roof_flames(const Sim *sim, Vec3 *at) {
    float sum = 0, most = 0;
    for (int32_t i = 0; i < sim->village.house_count && sim->roof_fires.burning > 0; i++) {
        const RoofFire *roof = &sim->roof_fires.all[i];
        sum += roof->flames;
        if (roof->flames > most) {
            most = roof->flames;
            *at = roof->middle_m;
        }
    }
    return sum;
}

/* in cells of the grass */
static float loose_flames(const Sim *sim) {
    return sim->grass_fire.flames + WOOD_AS_CELLS * (float)sim->wood.burning;
}

/* A fire in the grass, and on wood and houses, as one fire of wood in the middle of its flames:
 * it sounds four times as loud when sixteen times as much burns, and crackles more. */
static Fire heard_in_grass(const Sim *sim) {
    const GrassFire *grass = &sim->grass_fire;
    const Vec2 on = grass->middle_m;
    Vec3 at = { on.x, on.y, terrain_height(&sim->terrain, on.x, on.y) + FIRE_UP_M };
    const float flames = loose_flames(sim) + ROOF_AS_CELLS * roof_flames(sim, &at);
    return (Fire){ .at = at,
                   .wide_m = GRASS_FIRE_WIDE_M,
                   .burns = fminf(GRASS_FIRE_BURNS * sqrtf(flames), GRASS_FIRE_MOST),
                   .hisses = flames > 0 ? grass->hisses : 0 };
}

/* the one that is loudest at her ears */
static void hear_open_fire(HouseSounds *sounds, const Sim *sim, const Ears *ears,
                           SoundStep *out) {
    const Fire grass = heard_in_grass(sim);
    const Fire *loudest = &grass;
    float most_pa = 0;
    for (int32_t i = 0; i <= sim->fires.count; i++) {
        const Fire *fire = i < sim->fires.count ? &sim->fires.all[i] : &grass;
        const float far_m = fmaxf(vec3_len(vec3_sub(fire->at, ears->at)), 0.5f);
        const float db = OPEN_FIRE_DB + HISS_DB * fire->hisses;
        const float pa = sound_pascals(db) * fire->wide_m / FIRE_DB_WIDE_M * fire->burns / far_m;
        if (pa > most_pa) {
            most_pa = pa;
            loudest = fire;
        }
    }
    const SoundSides sides = ears_sides(ears, vec3_sub(loudest->at, ears->at));
    out->bed[SOUND_BED_FIRE] = (SoundBed){
        .pa = { most_pa * sides.left, most_pa * sides.right },
        .noise = { lerpf(90, 1800, loudest->hisses), lerpf(900, 9000, loudest->hisses),
                   lerpf(3000, SOUND_HZ, loudest->hisses) },
        .unrest = 0.5f,
        .unrest_hz = 6,
    };
    crackle(sounds, ears, loudest->at, loudest->burns, out);
}

static void hear_fire(HouseSounds *sounds, const Sim *sim, const Ears *ears, bool inside,
                      SoundStep *out) {
    const Dwelling *house = &sim->house;
    const Vec3 at = { house->plan.hearth.x, house->plan.hearth.y, house->plan.door.z + FIRE_UP_M };
    const Vec3 way = vec3_sub(at, ears->at);
    const SoundSides sides = ears_sides(ears, way);
    const float leaves = inside ? 1 : through(house, WALL_LEAVES, OPEN_LEAVES);
    const float most_hz = inside ? 0 : through(house, WALL_HZ, OPEN_HZ);
    const float pa = sound_pascals(FIRE_DB) * leaves / fmaxf(vec3_len(way), 0.5f);
    out->bed[SOUND_BED_FIRE] = (SoundBed){
        .pa = { pa * sides.left, pa * sides.right },
        .noise = { 90, inside ? 900 : fminf(900, most_hz), 3000 },
        .unrest = 0.5f,
        .unrest_hz = 6,
    };
    const int32_t first = out->strike_count;
    crackle(sounds, ears, at, 1, out);
    for (int32_t i = first; i < out->strike_count && !inside; i++) {
        out->strikes[i].gain.left *= leaves;
        out->strikes[i].gain.right *= leaves;
        out->strikes[i].air_hz = most_hz;
    }
}

static void crackle(HouseSounds *sounds, const Ears *ears, Vec3 at, float burns, SoundStep *out) {
    sounds->cracks_s = fmaxf(sounds->cracks_s - SIM_DT_S, 0);
    if (rng_unit(&sounds->rng) < CRACKS_PER_S * burns * SIM_DT_S) {
        const float hard = rng_range(&sounds->rng, 0.3f, 1.0f);
        add(sounds, hard > 0.75f ? &POP : &CRACK, 1.6f * hard * hard, ears, at, out);
        sounds->cracks_s = hard > 0.6f ? CRACKLE_LASTS_S * hard : sounds->cracks_s;
    } else if (sounds->cracks_s > 0 && rng_unit(&sounds->rng) < CRACKLES_PER_S * SIM_DT_S) {
        add(sounds, &CRACK, rng_range(&sounds->rng, 0.1f, 0.45f), ears, at, out);
    }
}

static void hear_door(HouseSounds *sounds, const Dwelling *house, const Ears *ears,
                      SoundStep *out) {
    Vec3 at = house->plan.door;
    at.x -= house->open_m;
    const float mps = fabsf(house->door_mps);
    if (mps > 0) {
        const Vec3 way = vec3_sub(at, ears->at);
        const SoundSides sides = ears_sides(ears, way);
        const float share = mps / ROLL_TABLE_MPS;
        const float pa = sound_pascals(ROLL_DB) * share / fmaxf(vec3_len(way), 0.5f);
        out->bed[SOUND_BED_DOOR] = (SoundBed){
            .pa = { pa * sides.left, pa * sides.right },
            .noise = { 160, 700 + 1300 * share, 700 + 2600 * share }, /* grains of the groove */
            .unrest = 0.35f,
            .unrest_hz = 14,
        };
    }
    if (house->knock_mps > 0.03f) {
        const float hard = house->knock_mps / KNOCK_TABLE_MPS;
        add(sounds, &KNOCK, hard, ears, at, out);
        add(sounds, &RATTLE, hard, ears, at, out);
    }
}

static void add(HouseSounds *sounds, const StruckSound *what, float hardness, const Ears *ears,
                Vec3 at, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, what, hardness);
        ears_place(ears, at, strike);
    }
}
