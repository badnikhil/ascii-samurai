/* The village: what it promises on the island of the default seed, and on others; that it is solid
 * where one sees a wall and open where a path runs. */
#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "grass_sow.h"
#include "sim.h"
#include "village_look.h"

#define SEED 7u
#define CAPACITY 4000 /* solid things, more than a village has */
#define POINT_M 0.01f
#define FREE_BESIDE_WAY_M 0.6f
#define HER_WIDTH_M 0.22f
#define STEP_M 0.25f /* of the search for a way */
#define SEARCH_M (VILLAGE_REACH_M + 2)
#define SIDE 400           /* steps: twice SEARCH_M / STEP_M */
#define BEFORE_DOOR_M 0.4f /* before the lowest step */

typedef struct {
    Terrain terrain;
    Biomes biomes;
    Village village;
    Colliders colliders;
} Place;

/* what was once wrong on them: a torii on another path (173, 196), a house over a brook (110, 200),
 * barrels on a path (107, 126), too few houses (145, 389), no storehouse (131), no rack (397) */
static const uint32_t SEEDS[] = { 145, 196, 200, 107, 131, 397, 389, 110, 126, 173 };

static bool place_make(Place *place, uint32_t seed);
static void place_free(Place *place);
static bool default_setup(Place *fixture);
static void check_promises(const Place *place);
static void check_ground(const Place *place, const House *house);
static void check_ways(const Place *place);
static void check_doors(const Place *place);
static float top_at(const Place *place, Vec2 at, float width_m);
static bool is_shut(const Place *place, Vec2 at);
static uint32_t layout_hash(const Village *village);

FIXTURE(Place, default_setup, place_free)

TEST_F(Place, default_village_keeps_its_promises) {
    check_promises(fixture);
}

TEST(villages_of_other_seeds_keep_them_too) {
    const int32_t seeds = test_part((int32_t)(sizeof SEEDS / sizeof SEEDS[0]));
    uint32_t last = 0;
    for (int32_t i = 0; i < seeds; i++) {
        Place place = { 0 };
        REQUIRE(place_make(&place, SEEDS[i]));
        check_promises(&place);
        CHECK(layout_hash(&place.village) != last);
        last = layout_hash(&place.village);
        place_free(&place);
    }
}

/* a save knows only the seed */
TEST_F(Place, same_seed_gives_the_same_village) {
    CHECK_GOLDEN("village_of_seed_7", layout_hash(&fixture->village));
    Village again;
    village_make(&again, (MappedLand){ &fixture->terrain, &fixture->biomes }, SEED);
    CHECK_INT(layout_hash(&again), layout_hash(&fixture->village));
}

TEST_F(Place, land_without_a_map_has_no_village) {
    const Biomes none = { 0 };
    Village village;
    village_make(&village, (MappedLand){ &fixture->terrain, &none }, SEED);
    CHECK(!village.is_there);
    const int32_t before = fixture->colliders.count;
    village_add_colliders(&village, &fixture->terrain, &fixture->colliders);
    CHECK_INT(fixture->colliders.count, before);
    CHECK(!village_covers(&village, (Vec2){ 0, 0 }, 100));
    static VillageLook look;
    village_look_collect(&look, &village, &fixture->terrain);
    CHECK_INT(look.face_count, 0);
    village_look_free(&look);
}

/* from every side, all along the walls: what runs against a house does not come in */
TEST_F(Place, no_one_walks_through_a_wall) {
    const Village *village = &fixture->village;
    int32_t came_in = 0;
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        const Vec2 half = house->walls.half_m;
        for (float turn = 0; turn < TAU_F; turn += 0.02f) {
            const Vec2 way = { cosf(turn), sinf(turn) };
            const Vec2 to = { way.x * half.x * 0.6f, way.y * half.y * 0.6f };
            const Vec2 out = { way.x * (half.x + 3), way.y * (half.y + 3) };
            const Vec2 a = plot_to_world(&house->walls, out), b = plot_to_world(&house->walls, to);
            const ShapePath path = { { a.x, a.y, house->floor_m + 0.5f },
                                     { b.x - a.x, b.y - a.y, 0 },
                                     0.05f };
            ColliderHit hit;
            came_in += !colliders_sweep(&fixture->colliders, &path, 0, &hit);
        }
    }
    CHECK_INT(came_in, 0);
}

/* one place of each kind: she does not walk through what she sees */
TEST_F(Place, all_that_stands_there_is_solid) {
    const Village *village = &fixture->village;
    int32_t open = 0;
    for (int32_t i = 0; i < village->fence_count; i++) {
        const Fence *fence = &village->fences[i];
        for (int32_t part = 1; part < 8; part++) {
            const Vec2 at = vec2_lerp(fence->from_m, fence->to_m, (float)part / 8);
            open += top_at(fixture, at, HER_WIDTH_M) < 1;
        }
    }
    CHECK_INT(open, 0);
    for (int32_t i = 0; i < village->rack_count; i++) {
        CHECK(top_at(fixture, village->racks[i].at_m, HER_WIDTH_M) > 1.5f);
    }
    CHECK(top_at(fixture, village->well.at_m, POINT_M) > 0.7f);
    CHECK_NEAR(top_at(fixture, village->bench.at_m, POINT_M), 0.44f, 0.05f);
    CHECK(top_at(fixture, village->cart.at_m, POINT_M) > 0.7f);
    for (int32_t i = 0; i < VILLAGE_BUCKETS; i++) {
        CHECK_NEAR(top_at(fixture, village_bucket_m(village, i), POINT_M), VILLAGE_BUCKET_TALL_M,
                   0.05f);
    }
    const Vec2 post = { village->torii.half_m.x, 0 };
    CHECK(top_at(fixture, plot_to_world(&village->torii, post), POINT_M) > 3);
}

TEST_F(Place, steps_firewood_and_barrels_are_as_high_as_they_look) {
    int32_t steps = 0, stacks = 0, barrels = 0;
    for (int32_t i = 0; i < fixture->village.house_count; i++) {
        const House *house = &fixture->village.houses[i];
        const HouseParts parts = house_parts(house, &fixture->terrain);
        for (int32_t step = 0; step < parts.step_count; step++, steps++) {
            const float out = HOUSE_STEP_DEEP_M * ((float)step + 0.5f);
            const Vec2 at = plot_to_world(
                &house->walls, (Vec2){ parts.steps_from_m.x, parts.steps_from_m.y - out });
            CHECK_NEAR(top_at(fixture, at, POINT_M) + terrain_height(&fixture->terrain, at.x, at.y),
                       house->floor_m - HOUSE_STEP_UP_M * (float)(step + 1), 0.01f);
        }
        const Vec2 wood = vec2_lerp(parts.wood_low, parts.wood_high, 0.5f);
        if (parts.has_wood) {
            stacks++;
            CHECK(top_at(fixture, plot_to_world(&house->walls, wood), POINT_M) > 0.9f);
        }
        for (int32_t barrel = 0; barrel < parts.barrel_count; barrel++, barrels++) {
            CHECK_NEAR(
                top_at(fixture, plot_to_world(&house->walls, parts.barrels[barrel]), POINT_M),
                parts.barrel_tall_m[barrel], 0.01f);
        }
    }
    CHECK(steps > 10 && stacks >= VILLAGE_HOUSES_MIN && barrels >= VILLAGE_HOUSES_MIN);
}

/* without a jump, from the ground before the steps to the open floor */
TEST_F(Place, she_walks_up_to_every_veranda) {
    const SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
    int32_t climbed = 0;
    for (int32_t i = 0; i < fixture->village.house_count; i++) {
        const House *house = &fixture->village.houses[i];
        const HouseParts parts = house_parts(house, &fixture->terrain);
        if (house->veranda_m == 0) {
            continue;
        }
        const float out_m = HOUSE_STEP_DEEP_M * (float)parts.step_count + 0.6f;
        const Vec2 door = plot_to_world(
            &house->walls, (Vec2){ parts.steps_from_m.x, parts.steps_from_m.y + 0.3f });
        const Vec2 from = plot_to_world(
            &house->walls, (Vec2){ parts.steps_from_m.x, parts.steps_from_m.y - out_m });
        Hero hero;
        hero_init(&hero);
        Entity she = { .radius_m = HERO_RADIUS_M, .height_m = HERO_HEIGHT_M, .grounded = true };
        entity_place(&she,
                     (Vec3){ from.x, from.y, terrain_height(&fixture->terrain, from.x, from.y) });
        Input in = input_neutral();
        in.move = vec2_norm(vec2_sub(door, from));
        for (int32_t step = 0; step < 10 * SIM_HZ; step++) {
            hero_step_control(
                &hero, &she, &in,
                &(HeroFooting){ &fixture->terrain, &soil, SIM_DT_S, 0, &fixture->colliders });
            entity_step(&she, &(EntitySurroundings){ &fixture->terrain, &fixture->colliders },
                        SIM_DT_S);
            hero_note_motion(&hero, &she, SIM_DT_S);
        }
        CHECK_NEAR(she.pos.z, house->floor_m, 1e-3);
        climbed++;
    }
    CHECK(climbed >= 3);
}

TEST_F(Place, a_river_parts_two_banks) {
    const Vec2 middle = fixture->village.middle_m;
    CHECK(is_on_one_bank(&fixture->biomes, middle, (Vec2){ middle.x + 2, middle.y }));
    int32_t rivers = 0;
    for (float turn = 0; turn < TAU_F; turn += 0.05f) {
        for (float out = 10; out < 400; out += 1) {
            const Vec2 at = { middle.x + out * cosf(turn), middle.y + out * sinf(turn) };
            if (biomes_at(&fixture->biomes, at.x, at.y) == BIOME_RIVER) {
                const Vec2 beyond = vec2_lerp(middle, at, 1 + 30 / out);
                CHECK(!is_on_one_bank(&fixture->biomes, middle, beyond));
                rivers++;
                break;
            }
        }
    }
    CHECK(rivers > 0);
}

TEST_F(Place, roof_rises_from_the_eaves_to_the_ridge) {
    const House *house = &fixture->village.houses[0];
    const Vec2 half = house->walls.half_m;
    const float out = house->eave_out_m;
    const float ridge = house_roof_m(house, house->walls.at_m);
    const float eave =
        house_roof_m(house, plot_to_world(&house->walls, (Vec2){ 0, -half.y - out + 0.01f }));
    CHECK_NEAR(ridge - eave, (half.y + out) * house->roof_rise, 0.05f);
    CHECK(eave > house->floor_m + 1.5f); /* she looks out under it */
    const float end =
        house_roof_m(house, plot_to_world(&house->walls, (Vec2){ half.x + out - 0.01f, 0 }));
    CHECK_NEAR(end, eave, 0.05f); /* a roof to four sides */
    CHECK(house_roof_m(house, plot_to_world(&house->walls, (Vec2){ 0, half.y + out + 0.1f })) <
          -1e6f);
}

TEST_F(Place, what_is_kept_free_is_covered) {
    const Village *village = &fixture->village;
    CHECK(village_covers(village, village->middle_m, 0));
    CHECK(village_covers(village, village->houses[3].walls.at_m, 0));
    CHECK(village_covers(village, village->plots[0].at_m, 0));
    const Vec2 far_off = { village->middle_m.x + VILLAGE_REACH_M + 5, village->middle_m.y };
    CHECK(!village_covers(village, far_off, 0));
    CHECK(village_covers(village, far_off, 60));
}

/* on the real island, as the scene sets it up */
TEST_F(Place, grass_is_gone_under_the_floors_and_only_there) {
    static Sim sim;
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = SEED, .ground = SIM_GROUND_ISLAND }));
    grass_sow(&sim.grass, sim_land(&sim));
    const Village *village = &fixture->village;
    int64_t before = 0, after = 0;
    for (int32_t pass = 0; pass < 2; pass++) { /* outside of the yards it is as it was */
        for (float x = -VILLAGE_REACH_M; x < VILLAGE_REACH_M; x += 0.5f) {
            for (float y = -VILLAGE_REACH_M; y < VILLAGE_REACH_M; y += 0.5f) {
                const Vec2 at = { village->middle_m.x + x, village->middle_m.y + y };
                if (!village_covers(village, at, VILLAGE_YARD_M + 1)) {
                    *(pass ? &after : &before) +=
                        sim.grass.length_cm[ground_index_at(sim.grass.grid, at)];
                }
            }
        }
        if (pass == 0) {
            village_clear_grass(village, &sim.grass);
        }
    }
    CHECK(before > 1000);
    CHECK(before == after);
    for (int32_t i = 0; i < village->house_count; i++) {
        const Vec2 at = village->houses[i].walls.at_m;
        CHECK_INT(sim.grass.length_cm[ground_index_at(sim.grass.grid, at)], 0);
    }
    sim_shutdown(&sim);
}

TEST_F(Place, picture_has_room_for_all_of_it) {
    static VillageLook look;
    village_look_collect(&look, &fixture->village, &fixture->terrain);
    CHECK(look.face_count > 5000);
    CHECK_INT(look.left_out, 0);
    CHECK(look.lamp_count >= 8);
    CHECK(look.smoke_count > 0);
    int32_t broken = 0;
    for (int32_t i = 0; i < look.face_count; i++) {
        const VillageFace *face = &look.faces[i];
        const float across = vec3_len(vec3_sub(face->corner[1], face->corner[0])) +
                             vec3_len(vec3_sub(face->corner[3], face->corner[2]));
        broken += !(across > 0.001f && across < 80) || !face->cols || !face->rows;
    }
    CHECK_INT(broken, 0);
    const uint32_t made = look.made;
    village_look_collect(&look, &fixture->village, &fixture->terrain);
    CHECK_INT(look.made, made); /* built once */
    village_look_free(&look);
}

/* no more than the card takes, and the nearest of them: a lamp may not jump on beside her */
TEST_F(Place, lamps_are_the_nearest_and_the_farthest_is_out) {
    enum { MAX = 5 };
    static VillageLook look;
    village_look_collect(&look, &fixture->village, &fixture->terrain);
    const Vec3 near_m = { look.at.x + 3, look.at.y - 8, look.at.z };
    Vec4 lamps[MAX];
    CHECK_INT(village_look_lamps(&look, near_m, lamps, MAX), MAX);
    float farthest = 0;
    for (int32_t i = 0; i < MAX; i++) {
        const Vec3 at = { lamps[i].x, lamps[i].y, lamps[i].z };
        farthest = fmaxf(farthest, vec3_len(vec3_sub(at, near_m)));
    }
    int32_t nearer = 0;
    for (int32_t i = 0; i < look.lamp_count; i++) {
        const Vec3 at = { look.at.x + look.lamps[i].x, look.at.y + look.lamps[i].y,
                          look.at.z + look.lamps[i].z };
        nearer += vec3_len(vec3_sub(at, near_m)) < farthest - 0.001f;
    }
    CHECK(nearer < MAX);
    village_look_free(&look);
}

/* she walks across the village: none is there or gone from one step to the next */
TEST_F(Place, lamps_fade_before_they_are_left_out) {
    enum { MAX = 5 };
    static VillageLook look;
    village_look_collect(&look, &fixture->village, &fixture->terrain);
    float was[VILLAGE_LAMPS_MAX] = { 0 }, most = 0;
    int32_t seen = 0;
    for (int32_t step = 0; step < 400; step++) {
        const Vec3 near_m = { look.at.x - 40 + 0.2f * (float)step, look.at.y + 2, look.at.z };
        Vec4 lamps[MAX];
        const int32_t count = village_look_lamps(&look, near_m, lamps, MAX);
        for (int32_t i = 0; i < look.lamp_count; i++) {
            float now = 0;
            for (int32_t k = 0; k < count; k++) {
                if (fabsf(look.lamps[i].x + look.at.x - lamps[k].x) < 1e-3f &&
                    fabsf(look.lamps[i].y + look.at.y - lamps[k].y) < 1e-3f) {
                    now = lamps[k].w;
                }
            }
            most = step > 0 ? fmaxf(most, fabsf(now - was[i])) : 0;
            seen += now > 0.2f;
            was[i] = now;
        }
    }
    CHECK(seen > 100);
    CHECK(most < 0.06f); /* of 0.5: two lamps come and go by 0.2 m each in 5 m of fading */
    village_look_free(&look);
}

static bool default_setup(Place *fixture) {
    return place_make(fixture, SEED);
}

static bool place_make(Place *place, uint32_t seed) {
    const PlacesConfig config = { seed, { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } };
    if (!terrain_generate(&place->terrain, seed) ||
        !biomes_make(&place->biomes, &place->terrain, &config) ||
        !colliders_init(&place->colliders, CAPACITY)) {
        return false;
    }
    village_make(&place->village, (MappedLand){ &place->terrain, &place->biomes }, seed);
    village_add_colliders(&place->village, &place->terrain, &place->colliders);
    return true;
}

static void place_free(Place *place) {
    colliders_shutdown(&place->colliders);
    biomes_free(&place->biomes);
    terrain_shutdown(&place->terrain);
}

static void check_promises(const Place *place) {
    const Village *village = &place->village;
    REQUIRE(village->is_there);
    const int32_t homes = village->house_count - village->store_count;
    CHECK(homes >= VILLAGE_HOUSES_MIN && homes <= VILLAGE_HOUSES_MAX);
    CHECK(village->store_count >= 1);
    CHECK(village->plot_count >= 3);
    CHECK(village->rack_count >= 1);
    CHECK(village->has_well);
    CHECK(village->has_torii);
    CHECK_INT(place->colliders.dropped_adds, 0);
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        CHECK_INT(house->kind == HOUSE_LARGE, i < VILLAGE_LARGE);
        check_ground(place, house);
        for (int32_t other = i + 1; other < village->house_count; other++) {
            CHECK(!plots_meet(&house->walls, &village->houses[other].walls, 1));
        }
        for (int32_t plot = 0; plot < village->plot_count; plot++) {
            CHECK(!plots_meet(&house->walls, &village->plots[plot], 0));
        }
        CHECK(vec2_len(vec2_sub(house->walls.at_m, village->middle_m)) > VILLAGE_SQUARE_M);
    }
    check_ways(place);
    check_doors(place);
}

/* dry, and no floor under the ground */
static void check_ground(const Place *place, const House *house) {
    const Plot *plot = &house->walls;
    enum { SIDE_POINTS = 25 }; /* a brook is a metre wide */
    for (int32_t i = 0; i < SIDE_POINTS * SIDE_POINTS; i++) {
        const Vec2 local = { plot->half_m.x * ((float)(i % SIDE_POINTS) / 12 - 1),
                             plot->half_m.y * ((float)(i / SIDE_POINTS) / 12 - 1) };
        const Vec2 at = plot_to_world(plot, local);
        const Biome country = biomes_at(&place->biomes, at.x, at.y);
        CHECK(country != BIOME_RIVER && country != BIOME_SEA && country != BIOME_POND &&
              country != BIOME_BROOK);
        CHECK(terrain_height(&place->terrain, at.x, at.y) < house->floor_m);
    }
}

static void check_ways(const Place *place) {
    const Biomes *map = &place->biomes;
    int32_t blocked = 0, seen = 0;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        for (int32_t i = 0; i < 10 * (map->paths[p].count - 1); i++) { /* all along it */
            const Vec2 *from = &map->path_points[map->paths[p].first + i / 10];
            const Vec2 at = vec2_lerp(from[0], from[1], (float)(i % 10) / 10);
            if (vec2_len(vec2_sub(at, place->village.middle_m)) < VILLAGE_REACH_M) {
                ColliderId id;
                seen++;
                blocked +=
                    colliders_query_circle(&place->colliders, at, FREE_BESIDE_WAY_M, &id, 1) > 0;
            }
        }
    }
    CHECK(seen > 10);
    CHECK_INT(blocked, 0);
}

/* she can walk from the square to every door: a flood over squares as wide as she is */
static void check_doors(const Place *place) {
    static uint8_t been[SIDE * SIDE];
    static int32_t queue[SIDE * SIDE];
    memset(been, 0, sizeof been);
    const Vec2 low = { place->village.middle_m.x - SEARCH_M, place->village.middle_m.y - SEARCH_M };
    int32_t head = 0, tail = 0;
    queue[tail++] = SIDE / 2 + SIDE / 2 * SIDE;
    been[queue[0]] = 1;
    while (head < tail) {
        const int32_t at = queue[head++], x = at % SIDE, y = at / SIDE;
        static const int32_t STEPS[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int32_t i = 0; i < 4; i++) {
            const int32_t nx = x + STEPS[i][0], ny = y + STEPS[i][1], next = nx + ny * SIDE;
            if (nx < 0 || ny < 0 || nx >= SIDE || ny >= SIDE || been[next]) {
                continue;
            }
            been[next] = 1;
            const Vec2 there = { low.x + ((float)nx + 0.5f) * STEP_M,
                                 low.y + ((float)ny + 0.5f) * STEP_M };
            if (is_shut(place, there)) {
                been[next] = 2;
            } else {
                queue[tail++] = next;
            }
        }
    }
    for (int32_t i = 0; i < place->village.house_count; i++) {
        const House *house = &place->village.houses[i];
        const Vec2 half = house->walls.half_m;
        const float bay_m = 2 * half.x / (float)house->bays_x;
        const float steps_m =
            HOUSE_STEP_DEEP_M * (float)house_parts(house, &place->terrain).step_count;
        const Vec2 door = plot_to_world(
            &house->walls, (Vec2){ -half.x + bay_m * ((float)house->door + 0.5f),
                                   -half.y - house->veranda_m - steps_m - BEFORE_DOOR_M });
        const int32_t x = (int32_t)((door.x - low.x) / STEP_M);
        const int32_t y = (int32_t)((door.y - low.y) / STEP_M);
        CHECK_INT(been[x + y * SIDE], 1);
        CHECK_INT(house->bay[WALL_FRONT][house->door], BAY_DOOR);
    }
}

/* how high the highest solid thing within `width_m` is over the ground */
static float top_at(const Place *place, Vec2 at, float width_m) {
    enum { MAX = 32 };
    ColliderId ids[MAX];
    float top_m = -INFINITY;
    const int32_t count = colliders_query_circle(&place->colliders, at, width_m, ids, MAX);
    for (int32_t i = 0; i < count; i++) {
        top_m = fmaxf(top_m, colliders_get(&place->colliders, ids[i])->shape.z1);
    }
    return top_m - terrain_height(&place->terrain, at.x, at.y);
}

static bool is_shut(const Place *place, Vec2 at) {
    ColliderId id;
    return colliders_query_circle(&place->colliders, at, HER_WIDTH_M, &id, 1) > 0;
}

static uint32_t layout_hash(const Village *village) {
    uint32_t hash = FNV1A_OFFSET_BASIS;
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        hash = fnv1a_bytes(hash, &house->walls, sizeof house->walls);
        hash = fnv1a_bytes(hash, &house->floor_m, sizeof house->floor_m);
        hash = fnv1a_bytes(hash, house->bay, sizeof house->bay);
        hash = fnv1a_bytes(hash, &house->seed, sizeof house->seed);
    }
    hash = fnv1a_bytes(hash, village->plots, sizeof village->plots);
    hash = fnv1a_bytes(hash, village->racks, sizeof village->racks);
    hash = fnv1a_bytes(hash, &village->bench, sizeof village->bench);
    hash = fnv1a_bytes(hash, &village->cart, sizeof village->cart);
    hash = fnv1a_bytes(hash, village->fences, sizeof village->fences);
    return fnv1a_bytes(hash, &village->torii, sizeof village->torii);
}
