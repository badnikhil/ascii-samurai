#include "river_sound.h"

#include "footing.h"
#include "hearing.h"

/* Every square metre of running water sounds alike, and gets weaker with the square of the way.
 * How fast it runs is not asked. */
#define SQUARE_M 1.5f
#define ROWS 61 /* and columns: out to 45 m, all of them once a second */

#define POND_REACHES 1.3f /* its shore is no circle; the nearest river lies at 1.7 */

/* TASTE, all below: by eye and by numbers only */
#define METRE_DB 50.0f /* one square metre of it, 1 m away */
#define LOUDEST 4.0f   /* both ears together, against that: beside the broadest river */
#define FOAM_SHARE 0.6f
#define RUSH_LOW_HZ 220.0f
#define RUSH_HIGH_HZ 1300.0f
#define FOAM_LOW_HZ 1500.0f
#define FOAM_FAR_HZ 3000.0f /* the air and the banks take the brightest from afar */
#define FOAM_NEAR_HZ 7000.0f
#define BUBBLES_PER_S 32.0f
#define LAKE_SHARE 0.1f /* of the power: still water only washes along its shore */

void river_sound_init(RiverSound *river, uint32_t seed) {
    *river = (RiverSound){ 0 };
    rng_seed(&river->rng, seed);
}

bool river_runs_at(const Sim *sim, Vec2 at_m) {
    const MappedLand land = sim_land(sim);
    if (!land.biomes->biome) {
        return false;
    }
    const NamedPlace *pond = &land.biomes->places[PLACE_POND];
    return terrain_height(land.terrain, at_m.x, at_m.y) > land.terrain->sea_level_m &&
           vec2_len(vec2_sub(at_m, pond->at_m)) > POND_REACHES * pond->radius_m && footing_is_wet(sim, at_m);
}

/* the pond of the island */
static bool is_lake_at(const Sim *sim, Vec2 at_m) {
    const Terrain *t = &sim->terrain;
    return terrain_height(t, at_m.x, at_m.y) > t->sea_level_m && footing_is_wet(sim, at_m);
}

static void ask_a_row(RiverSound *river, const Sim *sim, const Ears *ears) {
    if (river->next_row == 0) {
        river->middle_m = (Vec2){ ears->at.x, ears->at.y };
        river->sum = (SoundSides){ 0 };
    }
    for (int32_t col = 0; col < ROWS; col++) {
        const Vec2 at = { river->middle_m.x + (float)(col - ROWS / 2) * SQUARE_M,
                          river->middle_m.y + (float)(river->next_row - ROWS / 2) * SQUARE_M };
        const bool runs = river_runs_at(sim, at);
        if (!runs && !is_lake_at(sim, at)) {
            continue;
        }
        const Vec3 way = { at.x - ears->at.x, at.y - ears->at.y, STATURE_M };
        const SoundSides sides = ears_sides(ears, way);
        const float power = (runs ? 1 : LAKE_SHARE) * SQUARE_M * SQUARE_M / vec3_dot(way, way);
        river->sum.left += power * sides.left * sides.left;
        river->sum.right += power * sides.right * sides.right;
    }
    river->next_row = (river->next_row + 1) % ROWS;
    if (river->next_row == 0) {
        river->pa_at_1_m = (SoundSides){ sqrtf(river->sum.left), sqrtf(river->sum.right) };
    }
}

static void add_bubble(RiverSound *river, float near, SoundStep *out) {
    SoundStrike *bubble = sound_step_add(out);
    if (!bubble) {
        return;
    }
    const float hz = rng_range(&river->rng, 380, 1500);
    const SoundSides heard = river->pa_at_1_m;
    const float both = heard.left + heard.right;
    *bubble = (SoundStrike){
        .is_choir = true,
        .rise_s = 0.006f,
        .tone_pa = rng_range(&river->rng, 0.5f, 1.8f) * sound_pascals(METRE_DB) * near,
        .tone_hz = hz,
        .tone_to_hz = hz * rng_range(&river->rng, 1.1f, 1.5f),
        .hold_s = 0.025f,
        .tone_fade_s = 0.025f,
        .gain = { 1.3f * heard.left / both, 1.3f * heard.right / both },
    };
}

void river_sound_hear(RiverSound *river, const Sim *sim, const Ears *ears, SoundStep *out) {
    ask_a_row(river, sim, ears);
    const SoundSides heard = river->pa_at_1_m;
    const float near = fminf((heard.left + heard.right) / LOUDEST, 1);
    const float pa = sound_pascals(METRE_DB);
    out->bed[SOUND_BED_RIVER_LOW] = (SoundBed){ .pa = { pa * heard.left, pa * heard.right },
                                                .noise = { RUSH_LOW_HZ, RUSH_HIGH_HZ, SOUND_HZ },
                                                .unrest = 0.22f,
                                                .unrest_hz = 2.2f };
    out->bed[SOUND_BED_RIVER_HIGH] = (SoundBed){
        .pa = { FOAM_SHARE * pa * heard.left, FOAM_SHARE * pa * heard.right },
        .noise = { FOAM_LOW_HZ, lerpf(FOAM_FAR_HZ, FOAM_NEAR_HZ, near), 9000 },
        .unrest = 0.4f,
        .unrest_hz = 5,
    };
    if (rng_unit(&river->rng) < BUBBLES_PER_S * near * SIM_DT_S) {
        add_bubble(river, near, out);
    }
}
