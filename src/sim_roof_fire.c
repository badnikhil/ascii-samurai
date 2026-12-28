#include "sim_roof_fire.h"

#include "hash.h"
#include "sim_grass_fire.h"
#include "village_faces.h"

#define TICK_STEPS 4 /* as roof_fire.c */
#define EAVES_TRIED 3 /* PERF: places at the eaves of each house in a tick */
#define FROM_BELOW_M 1.4f /* so far beside a flame its sparks get into the eaves */
#define DROPS_PER_TICK 0.03f /* the luck that burning straw falls from a cell at the eaves */

/* what falls in */
#define TIMBER_KG_PER_M3 420.0f /* cedar, dry and black with smoke */
#define UPPER_END_FALLS_MPS 1.1f
#define STRAW_WIDE_M 0.95f
#define STRAW_THICK_M 0.24f
#define STRAW_FROM 0.25f /* of the way up the timber, */
#define STRAW_TO 0.70f

static RoofFireAround around_of(Sim *sim);
static void catch_from_below(Sim *sim, const RoofFireAround *around);
static void drop_straw(Sim *sim);
static void fall_in(Sim *sim, const RoofFall *fall);
static WoodPiece *drop(Sim *sim, const VillageLook *built);
static void add_straw(Site3 *site, const RoofTimber *timber);

void sim_roof_fire_step(Sim *sim) {
    RoofFires *fires = &sim->roof_fires;
    const RoofFireAround around = around_of(sim);
    const uint32_t fell = fires->fell;
    roof_fires_step(fires, &around);
    if (fires->steps % TICK_STEPS != 0) {
        return;
    }
    catch_from_below(sim, &around);
    drop_straw(sim);
    const uint32_t first = fires->fell - fell > ROOF_FALLS ? fires->fell - ROOF_FALLS : fell;
    for (uint32_t i = first; i != fires->fell; i++) {
        fall_in(sim, &fires->falls[i % ROOF_FALLS]);
    }
}

void sim_roof_touch(Sim *sim, Vec3 at, float dt_s) {
    const RoofFireAround around = around_of(sim);
    roof_fires_touch(&sim->roof_fires, &around, at, dt_s);
}

void sim_light_roof(Sim *sim, Vec2 at_m) {
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const float roof_m = house_roof_m(&sim->village.houses[i], at_m);
        if (isfinite(roof_m)) {
            sim_roof_touch(sim, (Vec3){ at_m.x, at_m.y, roof_m }, 1);
        }
    }
}

static RoofFireAround around_of(Sim *sim) {
    return (RoofFireAround){ .village = &sim->village,
                             .wind = &sim->wind,
                             .grass = &sim->grass_fire,
                             .wet = sim->wetness.open.soft };
}

/* a place on the edge of the roof, in the world */
static Vec2 eave_at(const House *house, float round) {
    const Vec2 half = { house->walls.half_m.x + house->eave_out_m,
                        house->walls.half_m.y + house->eave_out_m };
    const float side = floorf(4 * round), along = 2 * (4 * round - side) - 1;
    const Vec2 at = side < 1   ? (Vec2){ along, -1 }
                    : side < 2 ? (Vec2){ along, 1 }
                    : side < 3 ? (Vec2){ -1, along }
                               : (Vec2){ 1, along };
    return plot_to_world(&house->walls, (Vec2){ at.x * half.x, at.y * half.y });
}

static void catch_from_below(Sim *sim, const RoofFireAround *around) {
    static const RoofFires NO_HOUSES;
    Flames low = sim_flames(sim);
    low.roofs = &NO_HOUSES;
    for (int32_t i = 0; i < sim->village.house_count * EAVES_TRIED && flames_any(&low); i++) {
        const int32_t house = i / EAVES_TRIED;
        const float round = hash_unit(i, 6, sim->roof_fires.steps);
        const Vec2 at = eave_at(&sim->village.houses[house], round);
        if (sim->village.houses[house].kind != HOUSE_STORE &&
            vec2_len(flames_way_off(&low, at, FROM_BELOW_M)) > 0) {
            roof_fires_spark(&sim->roof_fires, around, house, at);
        }
    }
}

/* burning straw comes down at the eaves and lights the grass there */
static void drop_straw(Sim *sim) {
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const RoofFire *roof = &sim->roof_fires.all[i];
        if (roof->burning == 0) {
            continue;
        }
        for (int32_t k = 0; k < ROOF_CELLS; k++) {
            const Vec3 at = roof_place(&roof->house, roof_cell_middle(roof, k));
            const Vec2 below = { at.x, at.y };
            if (roof->cells[k].burns && plot_gap(&roof->house.walls, below) > 0 &&
                hash_unit(k, 7, sim->roof_fires.steps) < DROPS_PER_TICK) {
                (void)sim_light_grass(sim, below, false);
            }
        }
    }
}

/* The upper end of a rafter goes first: its foot still rests on the wall. */
static void fall_in(Sim *sim, const RoofFall *fall) {
    const RoofFire *roof = &sim->roof_fires.all[fall->house];
    const RoofTimber *timber = &roof->timbers[fall->timber];
    const Vec3 middle = vec3_lerp(timber->low, timber->high, 0.5f);
    const Vec2 at = plot_to_world(&roof->house.walls, (Vec2){ middle.x, middle.y });
    VillageFace faces[WOOD_FACES_MAX];
    VillageLook built = { .faces = faces,
                          .room = WOOD_FACES_MAX,
                          .at = { at.x, at.y, middle.z } };
    Site3 site = { .look = &built,
                   .plot = roof->house.walls,
                   .seed = roof->house.seed + (uint32_t)fall->timber };
    add_beam(&site, timber->low, timber->high, ROOF_TIMBER_HALF_M, FACE_WOOD);
    WoodPiece *beam = drop(sim, &built);
    const Vec2 high = plot_to_world(&roof->house.walls, (Vec2){ timber->high.x, timber->high.y });
    const Vec3 arm = { high.x - at.x, high.y - at.y, timber->high.z - middle.z };
    const Vec3 down = { 0, 0, -0.25f * UPPER_END_FALLS_MPS * beam->mass_kg };
    if (timber->high.z > timber->low.z + ROOF_TIMBER_HALF_M) {
        wood_push(beam, down, vec3_cross(arm, down));
    }
    if (fall->with_straw) {
        built.face_count = 0;
        add_straw(&site, timber);
        (void)drop(sim, &built);
    }
}

static WoodPiece *drop(Sim *sim, const VillageLook *built) {
    const Timber timber = { .share = 1,
                            .kg_per_m3 = TIMBER_KG_PER_M3,
                            .thick_m = 2 * ROOF_TIMBER_HALF_M };
    return wood_drop_burning(&sim->wood, built, timber, &sim->colliders);
}

/* what is left of it, in one slab that lies on the timber */
static void add_straw(Site3 *site, const RoofTimber *timber) {
    const Vec3 low = vec3_lerp(timber->low, timber->high, STRAW_FROM);
    const Vec3 high = vec3_lerp(timber->low, timber->high, STRAW_TO);
    const Vec2 up = vec2_norm((Vec2){ high.x - low.x, high.y - low.y });
    const Vec3 side = { 0.5f * STRAW_WIDE_M * up.y, -0.5f * STRAW_WIDE_M * up.x, 0 };
    const Vec3 over = { 0, 0, ROOF_TIMBER_HALF_M + 1.5f * STRAW_THICK_M };
    const Vec3 above = vec3_add(high, over), below = vec3_add(low, over);
    add_board(site,
              (Vec3[4]){ vec3_sub(above, side), vec3_add(above, side), vec3_sub(below, side),
                         vec3_add(below, side) },
              STRAW_THICK_M, FACE_THATCH_END);
}
