/* scene fire: a campfire in a meadow by night, two torches and a brazier before a torii behind it,
 * and a stone for her blade. A headless run shows a gust, a log and then rain on them. */
#include <math.h>

#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"
#include "set_build.h"

#define NIGHT_DAY 262
#define NIGHT_S (21.0 * 3600)
#define BREEZE_MPS { 1.6f, 0.9f }
#define GUST_MPS { 8.5f, 3.0f }
#define RAIN_MM_H 14.0f

/* all places from the campfire: to the right in the picture, away from the camera, up */
#define CAMP_AT_M { 60.0f, 60.0f }
#define CAMP_WIDE_M 0.40f
#define TORII_M { 1.1f, 4.6f, 0 }
#define TORII_HALF_M 1.35f
#define TORII_UP_M 2.7f
#define BRAZIER_M { -0.75f, 3.4f, 0.92f } /* its embers */
#define BRAZIER_WIDE_M 0.24f
#define TORCH_WIDE_M 0.09f
#define TORCH_UP_M 1.55f
#define ROCK_ROWS 6
#define ROCK_COLS 9
#define STONE_M { 3.3f, 0.5f, 0 }

static const Vec3 TORCHES_M[2] = { { -2.6f, 1.2f, TORCH_UP_M }, { 3.9f, 2.6f, TORCH_UP_M } };

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static void script(Input *in, uint32_t step);
static void dress(LookSet *set);
static Vec3 placed(Vec3 at);
static void add_rod(LookSet *set, Vec3 from, Vec3 to, Vec2 half_m, const SetWeave *weave);
static void add_camp(LookSet *set);
static void add_brazier(LookSet *set);
static void add_torch(LookSet *set, Vec3 at);
static void add_torii(LookSet *set);
static void add_rock(LookSet *set, Vec3 foot);
static void strew_signs(LookSet *set, int32_t first);

const SceneDef scene_fire = {
    .name = "fire",
    .summary = "a campfire by night, torches and a brazier; best with --view world",
    .setup = setup,
    .script = script,
    .places = { { "by the fire", { 61.35f, 59.4f } }, { "at the stone", { 62.0f, 59.05f } } },
    .seen_from = { 60, 20, 17 },
    .on_key = on_key,
    .key_names = { "a gust, and calm again", "one more log", "rain, and dry again" },
    .dress = dress,
};

static void setup(Sim *sim) {
    const Vec2 camp = CAMP_AT_M;
    grass_sow(&sim->grass, sim_land(sim));
    grass_clear(&sim->grass, (Vec2){ camp.x - 1.9f, camp.y - 1.9f },
                (Vec2){ camp.x + 3.6f, camp.y + 1.9f });
    sim_hold_weather(sim, REGIME_CLEAR);
    wind_set_mean(&sim->wind, (Vec2)BREEZE_MPS);
    sim_set_calendar(sim, NIGHT_DAY, NIGHT_S);
    const float ground_m = terrain_height(&sim->terrain, camp.x, camp.y);
    const struct {
        Vec3 at;
        float wide_m;
    } FIRES[] = { { { 0, 0, 0.05f }, CAMP_WIDE_M },
                  { BRAZIER_M, BRAZIER_WIDE_M },
                  { TORCHES_M[0], TORCH_WIDE_M },
                  { TORCHES_M[1], TORCH_WIDE_M } };
    for (size_t i = 0; i < sizeof FIRES / sizeof FIRES[0]; i++) {
        const Vec3 at = vec3_add(placed(FIRES[i].at), (Vec3){ camp.x, camp.y, ground_m });
        fires_add(&sim->fires, at, FIRES[i].wide_m);
        const Shape round = shape_post((Vec3){ at.x, at.y, ground_m }, FIRES[i].wide_m,
                                       at.z - ground_m + 0.3f);
        colliders_add(&sim->colliders, &round, &SURFACE_STONE);
    }
    const Vec3 stone = vec3_add(placed((Vec3)STONE_M), (Vec3){ camp.x, camp.y, ground_m });
    const Shape rock = shape_post(stone, 0.30f, 1.25f);
    colliders_add_prop(&sim->colliders, &rock, &SURFACE_STONE);
}

static void on_key(Sim *sim, int32_t key) {
    const Vec2 breeze = BREEZE_MPS, gust = GUST_MPS;
    if (key == 0) {
        const bool blows = vec2_len(sim->wind.mean_mps) > 0.5f * vec2_len(gust);
        wind_set_mean(&sim->wind, blows ? breeze : gust);
    } else if (key == 1) {
        fire_feed(&sim->fires.all[0]);
    } else {
        sim_hold_rain(sim, sim->rain.rate_mm_h > 0 ? 0 : RAIN_MM_H);
        wind_set_mean(&sim->wind, breeze);
    }
}

/* a gust from 3 s to 5 s, a log at 7 s, rain from 9 s to 17 s */
static void script(Input *in, uint32_t step) {
    *in = input_neutral();
    in->pressed[ACT_DEBUG_SCENE_1] = step == 3 * SIM_HZ || step == 5 * SIM_HZ;
    in->pressed[ACT_DEBUG_SCENE_2] = step == 7 * SIM_HZ;
    in->pressed[ACT_DEBUG_SCENE_3] = step == 9 * SIM_HZ || step == 17 * SIM_HZ;
}

/* right, away, up -> east, north, up */
static Vec3 placed(Vec3 at) {
    const float c = cosf(LOOK_YAW_RAD), s = sinf(LOOK_YAW_RAD);
    return (Vec3){ at.x * s + at.y * c, -at.x * c + at.y * s, at.z };
}

static void dress(LookSet *set) {
    const Vec2 camp = CAMP_AT_M;
    set->at = (Vec3){ camp.x, camp.y, 0 };
    set->is_in_the_wild = true;
    add_camp(set);
    add_brazier(set);
    for (int32_t i = 0; i < 2; i++) {
        add_torch(set, TORCHES_M[i]);
    }
    add_torii(set);
    add_rock(set, placed((Vec3)STONE_M));
}

/* half_m: its thickness at both ends */
static void add_rod(LookSet *set, Vec3 from, Vec3 to, Vec2 half_m, const SetWeave *weave) {
    const Vec3 along = vec3_norm(vec3_sub(to, from));
    const Vec3 any = fabsf(along.z) > 0.9f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 aside = vec3_norm(vec3_cross(any, along)), over = vec3_cross(aside, along);
    const MeshRing rings[2] = {
        { from, vec3_scale(aside, half_m.x), vec3_scale(over, half_m.x) },
        { to, vec3_scale(aside, half_m.y), vec3_scale(over, half_m.y) },
    };
    Vec3 points[2 * 8];
    mesh_net_round(rings, 2, 8, points);
    set_net(set, points, 8, 2, true, weave);
}

/* logs that lean together over the embers, in a ring of stones */
static void add_camp(LookSet *set) {
    static const SetWeave CHAR = { "%#=%", SET_BEAM, { 0.045f, 0.055f }, 1.1f, 0.35f };
    static const SetWeave GREY = { "%#&8", SET_STONE, { 0.036f, 0.032f }, 1.0f, 0.40f };
    static const Vec2 PEBBLE[] = { { 0.01f, 0.15f }, { 0.07f, 0.135f }, { 0.10f, 0.08f }, { 0.10f, 0 } };
    for (int32_t i = 0; i < 6; i++) {
        const float turn = TAU_F * ((float)i + 0.2f) / 6;
        const Vec3 foot = { 0.40f * cosf(turn), 0.40f * sinf(turn), 0.03f };
        const Vec3 tip = { -0.06f * cosf(turn), -0.06f * sinf(turn), 0.34f + 0.03f * (float)(i % 3) };
        add_rod(set, foot, tip, (Vec2){ 0.050f, 0.035f }, &CHAR);
    }
    const int32_t first = set->mesh.letter_count;
    for (int32_t i = 0; i < 11; i++) {
        const float turn = TAU_F * (float)i / 11;
        set_turned(set, (Vec3){ 0.60f * cosf(turn), 0.60f * sinf(turn), 0 }, PEBBLE, 4, 8, &GREY);
    }
    strew_signs(set, first);
}

/* an iron bowl on three legs */
static void add_brazier(LookSet *set) {
    static const SetWeave IRON = { "%#H", SET_BEAM, { 0.040f, 0.050f }, 2.0f, 0.15f };
    static const Vec2 BOWL[] = { { 0.29f, 0.10f }, { 0.30f, 0.05f }, { 0.25f, -0.08f }, { 0.12f, -0.16f }, { 0.01f, -0.18f } };
    const Vec3 at = placed((Vec3)BRAZIER_M);
    set_turned(set, at, BOWL, 5, 12, &IRON);
    for (int32_t i = 0; i < 3; i++) {
        const float turn = TAU_F * ((float)i + 0.35f) / 3, c = cosf(turn), s = sinf(turn);
        add_rod(set, (Vec3){ at.x + 0.36f * c, at.y + 0.36f * s, 0 },
                (Vec3){ at.x + 0.24f * c, at.y + 0.24f * s, at.z }, (Vec2){ 0.022f, 0.022f }, &IRON);
    }
}

/* a pole with an iron basket; at: its embers */
static void add_torch(LookSet *set, Vec3 at) {
    static const SetWeave POLE = { "|H|I", SET_BEAM, { 0.040f, 0.090f }, 1.6f, 0.20f };
    static const SetWeave IRON = { "#", SET_BEAM, { 0.035f, 0.040f }, 2.2f, 0.10f };
    const Vec3 top = placed(at);
    add_rod(set, (Vec3){ top.x, top.y, 0 }, (Vec3){ top.x, top.y, top.z - 0.1f }, (Vec2){ 0.040f, 0.032f }, &POLE);
    add_rod(set, (Vec3){ top.x, top.y, top.z - 0.12f }, (Vec3){ top.x, top.y, top.z + 0.03f }, (Vec2){ 0.03f, 0.11f }, &IRON);
}

/* rough: no two of its corners lie equally far out or equally high */
static void add_rock(LookSet *set, Vec3 foot) {
    static const SetWeave GREY = { "%x&#", SET_STONE, { 0.050f, 0.042f }, 1.5f, 0.45f };
    static const Vec2 PROFILE[ROCK_ROWS] = { { 0.03f, 1.20f }, { 0.20f, 1.12f }, { 0.31f, 0.86f },
                                             { 0.35f, 0.55f }, { 0.41f, 0.25f }, { 0.46f, -0.08f } };
    Vec3 points[ROCK_ROWS * ROCK_COLS];
    for (int32_t i = 0; i < ROCK_ROWS * ROCK_COLS; i++) {
        const int32_t row = i / ROCK_COLS, col = i % ROCK_COLS;
        const float turn = TAU_F * (float)col / ROCK_COLS;
        const float out = PROFILE[row].x * (0.78f + 0.44f * hash_unit(row, col, 5));
        points[i] = (Vec3){ foot.x + out * cosf(turn), foot.y + out * sinf(turn),
                            foot.z + PROFILE[row].y + 0.14f * (hash_unit(row, col, 6) - 0.5f) };
    }
    const int32_t first = set->mesh.letter_count;
    set_net(set, points, ROCK_COLS, ROCK_ROWS, true, &GREY);
    strew_signs(set, first);
}

/* rough stone: its signs lie any way, one over the other, and not in rows */
static void strew_signs(LookSet *set, int32_t first) {
    for (int32_t i = first; i < set->mesh.letter_count; i++) {
        MeshLetter *sign = &set->mesh.letters[i];
        const float turn = TAU_F * hash_unit(i, 1, 7);
        const Vec3 aside = vec3_cross(sign->normal, sign->grain);
        sign->grain = vec3_add(vec3_scale(sign->grain, cosf(turn)), vec3_scale(aside, sinf(turn)));
        sign->half_m = vec2_scale(sign->half_m, 1.45f);
    }
}

/* it faces the camera */
static void add_torii(LookSet *set) {
    static const SetWeave RED = { "%H#H", SET_RED, { 0.050f, 0.050f }, 2.6f, 0.20f };
    static const SetWeave DARK = { "=#", SET_BEAM, { 0.070f, 0.070f }, 1.6f, 0.15f };
    const Vec3 at = TORII_M;
    for (int32_t side = -1; side <= 1; side += 2) {
        const float x = at.x + (float)side * TORII_HALF_M;
        add_rod(set, placed((Vec3){ x, at.y, 0 }),
                placed((Vec3){ x - 0.08f * (float)side, at.y, TORII_UP_M }), (Vec2){ 0.13f, 0.11f }, &RED);
        add_rod(set, placed((Vec3){ x, at.y, 0 }), placed((Vec3){ x, at.y, 0.35f }), (Vec2){ 0.18f, 0.16f }, &DARK);
        /* the two halves of the top beam rise to their ends */
        const Vec3 middle = { at.x, at.y, TORII_UP_M + 0.02f };
        const Vec3 end = { at.x + 1.45f * (float)side * TORII_HALF_M, at.y, TORII_UP_M + 0.20f };
        add_rod(set, placed(middle), placed(end), (Vec2){ 0.12f, 0.14f }, &RED);
        add_rod(set, placed(vec3_add(middle, (Vec3){ 0, 0, 0.16f })), placed(vec3_add(end, (Vec3){ 0, 0, 0.18f })), (Vec2){ 0.09f, 0.11f }, &DARK);
    }
    add_rod(set, placed((Vec3){ at.x - 1.2f * TORII_HALF_M, at.y, TORII_UP_M - 0.55f }),
            placed((Vec3){ at.x + 1.2f * TORII_HALF_M, at.y, TORII_UP_M - 0.55f }), (Vec2){ 0.09f, 0.09f }, &RED);
}
