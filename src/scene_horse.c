/* scene horse: a meadow by a stream of the island in the evening sun, with a path that crosses it on
 * a wooden bridge and a stretch of shallows to ride through. A saddled horse grazes beside the way
 * and knows her already. */
#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"
#include "set_build.h"

#define DAY 172
#define HOUR 16.6
#define HOME_M { 352.5f, 402.5f }
#define TRUST 0.6f
#define PATH_FROM_X 318
#define PATH_TO_X 432
#define PATH_HALF_M 1
/* over the stream, that runs from north to south here */
#define BRIDGE_M { 368.0f, 387.0f }
#define BRIDGE_HALF_X_M 3.6f
#define BRIDGE_HALF_Y_M 1.3f
#define BRIDGE_UP_M 0.38f /* over its bank: a horse takes no higher step */
#define BRIDGE_STEPS 4
#define STEP_LONG_M 0.42f
/* bamboo beside the path to cut from the saddle, on both sides: she cuts to her right */
#define CULMS 5
#define CULMS_FROM_X 354.0f
#define CULMS_APART_M 5.0f
#define CULM_ASIDE_M 1.15f
#define CULM_HANGS_RAD 0.30f
#define PLANK_WIDE_M 0.24f
#define PLANKS_OVER_M 0.03f /* over the beam they are nailed to */
#define PASSES_M 24.0f /* to each side of her, showing its paces */
#define PASSES_AHEAD_M 3.0f

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static void dress(LookSet *set);

const SceneDef scene_horse = {
    .name = "horse",
    .summary = "a horse by a stream: H whistles, E mounts and gets down, Shift: faster, back: slower",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "the meadow", { 350.0f, 397.0f } },
                { "the bridge", { 361.0f, 387.0f } },
                { "the shallows", { 366.0f, 409.0f } } },
    .on_key = on_key,
    .key_names = { "it walks past", "it trots past", "it canters past", "it gallops past" },
    .dress = dress,
};

/* where the path runs, y for each x: a little to and fro */
static int32_t path_y(int32_t x) {
    return 387 + (int32_t)roundf(3.0f * sinf((float)(x - 368) * 0.075f));
}

static void lay_path(Sim *sim) {
    const Biomes *map = &sim->biomes;
    for (int32_t x = PATH_FROM_X; x <= PATH_TO_X; x++) {
        for (int32_t off = -PATH_HALF_M; off <= PATH_HALF_M; off++) {
            uint8_t *there = &map->biome[biomes_post(map, (float)x, (float)(path_y(x) + off))];
            *there = *there == BIOME_MEADOW ? BIOME_PATH : *there;
        }
    }
}

/* boards from bank to bank, and at each end low steps up to them */
static void build_bridge(Sim *sim) {
    const Vec2 middle = BRIDGE_M;
    const float bank_m = terrain_height(&sim->terrain, middle.x - BRIDGE_HALF_X_M, middle.y);
    const Vec3 foot = { middle.x, middle.y, bank_m + 0.6f * BRIDGE_UP_M };
    const Shape deck = shape_wall(foot, (Vec2){ BRIDGE_HALF_X_M, BRIDGE_HALF_Y_M }, 0.4f * BRIDGE_UP_M);
    colliders_add(&sim->colliders, &deck, &SURFACE_WOOD);
    for (int32_t i = 1; i < BRIDGE_STEPS; i++) {
        for (int32_t side = -1; side <= 1; side += 2) {
            const float x = middle.x + (float)side * (BRIDGE_HALF_X_M + ((float)i - 0.5f) * STEP_LONG_M);
            const Vec3 at = { x, middle.y, bank_m - 0.3f };
            const float up_m = BRIDGE_UP_M * (float)(BRIDGE_STEPS - i) / BRIDGE_STEPS;
            const Shape step = shape_wall(at, (Vec2){ 0.5f * STEP_LONG_M, BRIDGE_HALF_Y_M }, 0.3f + up_m);
            colliders_add(&sim->colliders, &step, &SURFACE_WOOD);
        }
    }
}

/* a beam that lies from west to east, from the middle of the bridge */
static void add_beam(LookSet *set, Vec3 middle, Vec3 half, const SetWeave *weave) {
    enum { ENDS = 2, ROUND = 4 };
    static const Vec2 CORNER[ROUND] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    Vec3 points[ENDS * ROUND];
    for (int32_t i = 0; i < ENDS * ROUND; i++) {
        points[i] = (Vec3){ middle.x + (i < ROUND ? half.x : -half.x),
                            middle.y + CORNER[i % ROUND].x * half.y,
                            middle.z + CORNER[i % ROUND].y * half.z };
    }
    set_net(set, points, ROUND, ENDS, true, weave);
}

/* Planks across the bridge, from its middle_x so far to each side, each with a tone of its own. Seen
 * flat from far off their signs are too small to be seen: so they lie on SET_WARM_STONE, the one stuff
 * whose body has light and small signs of its own. */
static void lay_planks(LookSet *set, float middle_x, float half_m, float up_m) {
    const float gap_m = 0.03f, wide_m = 2 * half_m / roundf(2 * half_m / PLANK_WIDE_M);
    const int32_t count = (int32_t)roundf(2 * half_m / wide_m);
    for (int32_t i = 0; i < count; i++) {
        const SetWeave plank = { "|!|l|:", SET_WOOD, { 0.052f, 0.115f }, 1.2f + 0.7f * hash_unit(i, count, 5), 0.3f };
        const SetFace top = set_face_up(middle_x - half_m + (float)i * wide_m, BRIDGE_HALF_Y_M, up_m);
        const Vec2 size_m = { wide_m - gap_m, 2 * BRIDGE_HALF_Y_M };
        set_body(set, &top, size_m, SET_WARM_STONE);
        set_signs(set, &top, size_m, &plank);
    }
}

static void dress(LookSet *set) {
    static const SetWeave BOARDS = { "==-=", SET_WOOD, { 0.080f, 0.105f }, 1.5f, 0.25f };
    static const SetWeave RAILS = { "#=H%", SET_BEAM, { 0.046f, 0.062f }, 1.35f, 0.30f };
    static const Vec2 POST[] = { { 0.02f, 0.92f }, { 0.07f, 0.88f }, { 0.055f, 0.80f }, { 0.055f, -0.9f } };
    set->at = (Vec3){ 368.0f - BRIDGE_HALF_X_M, 387.0f, 0 }; /* it takes the height of the bank */
    set->is_in_the_wild = true;
    const float middle_x = BRIDGE_HALF_X_M;
    add_beam(set, (Vec3){ middle_x, 0, 0.8f * BRIDGE_UP_M },
             (Vec3){ BRIDGE_HALF_X_M, BRIDGE_HALF_Y_M, 0.2f * BRIDGE_UP_M }, &BOARDS);
    lay_planks(set, middle_x, BRIDGE_HALF_X_M, BRIDGE_UP_M + PLANKS_OVER_M);
    for (int32_t side = -1; side <= 1; side += 2) {
        for (int32_t i = 1; i < BRIDGE_STEPS; i++) {
            const float off_m = BRIDGE_HALF_X_M + ((float)i - 0.5f) * STEP_LONG_M;
            const float up_m = BRIDGE_UP_M * (float)(BRIDGE_STEPS - i) / BRIDGE_STEPS;
            add_beam(set, (Vec3){ middle_x + (float)side * off_m, 0, up_m - 0.1f },
                     (Vec3){ 0.5f * STEP_LONG_M, BRIDGE_HALF_Y_M, 0.1f }, &BOARDS);
            lay_planks(set, middle_x + (float)side * off_m, 0.5f * STEP_LONG_M, up_m + PLANKS_OVER_M);
        }
        const float y = (float)side * (BRIDGE_HALF_Y_M + 0.05f);
        add_beam(set, (Vec3){ middle_x, y, BRIDGE_UP_M + 0.78f },
                 (Vec3){ BRIDGE_HALF_X_M + 0.1f, 0.045f, 0.045f }, &RAILS);
        add_beam(set, (Vec3){ middle_x, y, BRIDGE_UP_M + 0.40f },
                 (Vec3){ BRIDGE_HALF_X_M, 0.03f, 0.03f }, &RAILS);
        for (int32_t i = -2; i <= 2; i++) {
            set_turned(set, (Vec3){ middle_x + 0.5f * (float)i * BRIDGE_HALF_X_M, y, BRIDGE_UP_M }, POST, 4,
                       6, &RAILS);
        }
    }
}

/* every other one stands north of the path */
static void plant_bamboo(Sim *sim) {
    bool ok = true;
    for (int32_t i = 0; i < CULMS && ok; i++) {
        const float side = i % 2 ? -1.0f : 1.0f, x = CULMS_FROM_X - CULMS_APART_M * (float)i;
        BambooCulm culm = { .x_m = x,
                            .y_m = (float)path_y((int32_t)x) + side * CULM_ASIDE_M,
                            .height_m = 5.2f + 0.3f * (float)i,
                            .radius_m = 0.036f,
                            .leaf_from = 0.42f,
                            .seed = hash_u32((uint32_t)i) };
        culm.ground_m = terrain_height(&sim->terrain, culm.x_m, culm.y_m);
        ok = bamboo_add(&sim->bamboo, &culm, (Vec2){ 0, side * CULM_HANGS_RAD }, &sim->colliders);
    }
    bamboo_settle(&sim->bamboo);
}

static void setup(Sim *sim) {
    sim_set_calendar(sim, DAY, HOUR * CLOCK_HOUR_S);
    lay_path(sim);
    grass_sow(&sim->grass, sim_land(sim));
    build_bridge(sim);
    plant_bamboo(sim);
    wind_set_mean(&sim->wind, (Vec2){ 1.6f, 0.5f });
    horse_settle(&sim->horse, &sim->bodies, sim_land(sim), (Vec2)HOME_M, 2.6f);
    sim->horse.trust = TRUST;
}

static void on_key(Sim *sim, int32_t key) {
    if (sim->hero_entity == SIM_NO_HERO || ride_carries(&sim->ride)) {
        return;
    }
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 before_her = { her.x, her.y + PASSES_AHEAD_M };
    horse_show(&sim->horse, sim_land(sim), vec2_sub(before_her, (Vec2){ PASSES_M, 0 }),
               vec2_add(before_her, (Vec2){ PASSES_M, 0 }), (HorsePace)key);
}
