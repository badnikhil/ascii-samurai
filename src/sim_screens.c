#include "sim_screens.h"

#include <math.h>

#include "sim_grass_fire.h"
#include "sim_wood.h"
#include "village_faces.h"

#define NEAR_HOUSE_M 3.0f /* PERF: only walls so near to the blade are asked */
#define LOOKS_PER_SWEEP 4
#define PAPER_THICK_M 0.003f /* the sheet and its lattice as one board: a door weighs some 3 kg */
#define LOW_BOARD_THICK_M 0.012f
#define REACHED_EVERY_M 0.04f /* a cut ends where the blade did, to so much */
#define TEARS_ON_M 0.16f       /* so little left to the edge of a door goes along; estimated */
#define TIPS_OUT_MPS 0.55f    /* TASTE: the blade, drawn back, takes a loose corner along */
#define SETTLES_M 0.007f      /* what still hangs above a cut sinks by the breadth of the cut */
#define STONE_FROM_MPS 2.0f
#define STONE_TEARS_M 0.065f
#define FEELS_FIRE_EVERY 12 /* PERF: steps */
#define FIRE_REACH_M 4.0f
#define CHARS_FROM_M 0.3f /* a fire so wide begins to blacken the frame, */
#define CHARS_TO_M 1.5f   /* and one so wide has done it */

static int32_t take_door(Sim *sim, const Screen *door);
static void build_door(VillageLook *built, const Sim *sim, const Screen *door);
static void cut_doors(Sim *sim);
static void cut_wall(Sim *sim, const House *house, int32_t number, HouseWall wall);
static void cut_on(Sim *sim, ScreenPlace place, Vec2 from, Vec2 to);
static void end_cut(Sim *sim, int32_t number);
static void part_piece(Sim *sim, int32_t piece, const Screen *screen);
static void throw_stones(Sim *sim);
static void catch_fire(Sim *sim);
static void blacken(Sim *sim);
static bool find_leaf(const Sim *sim, Vec3 at, float near_m, Screen *out);

void sim_screens_step(Sim *sim) {
    if (!sim->village.is_there) {
        return;
    }
    if (sim->hero_entity != SIM_NO_HERO && !sim->duel.runs) {
        cut_doors(sim);
    }
    throw_stones(sim);
    if (sim->clock.step % FEELS_FIRE_EVERY == 0) {
        catch_fire(sim);
    }
    screens_step(&sim->screens, &sim->village, sim->rain.rate_mm_h, SIM_DT_S);
    blacken(sim);
}

/* From now on it is a list of tears and a piece of wood that stands in its grooves. */
static int32_t take_door(Sim *sim, const Screen *door) {
    const int32_t had = sim->screens.count, number = screens_take(&sim->screens, door);
    if (number < had) { /* also when there is no room */
        return number;
    }
    VillageFace faces[WOOD_FACES_MAX];
    VillageLook built = { .faces = faces, .room = WOOD_FACES_MAX, .at = door->corner };
    build_door(&built, sim, door);
    wood_stand_door(&sim->wood, &built, SCREEN_TIMBER, number + 1, door->along, &sim->colliders);
    return number;
}

/* across it, over the floor, and in behind its face */
static Vec3 on_leaf(const HouseLine *leaf, float across_m, float up_m, float in_m) {
    const Vec2 at = vec2_add(vec2_add(leaf->left, vec2_scale(leaf->along, across_m)),
                             vec2_scale(leaf->out, -in_m));
    return (Vec3){ at.x, at.y, up_m };
}

/* up: from where to where over the floor */
static void add_sheet(Site3 *site, const HouseLine *leaf, float wide_m, Vec2 up, float thick_m,
                      FaceStuff stuff) {
    const Vec3 corners[4] = { on_leaf(leaf, 0, up.y, 0), on_leaf(leaf, wide_m, up.y, 0),
                              on_leaf(leaf, 0, up.x, 0), on_leaf(leaf, wide_m, up.x, 0) };
    add_board(site, corners, thick_m, stuff);
}

static void build_door(VillageLook *built, const Sim *sim, const Screen *door) {
    const House *house = &sim->village.houses[door->place.house];
    const HouseLine line = house_line(house, (HouseWall)door->place.wall);
    Site3 site = { .look = built,
                   .terrain = &sim->terrain,
                   .plot = house->walls,
                   .base_m = house->floor_m,
                   .seed = house->seed + (uint32_t)(door->place.wall * 64 + door->place.leaf) };
    const Vec2 left = vec2_add(line.left,
                               vec2_scale(line.along, door->wide_m * (float)door->place.leaf));
    const HouseLine leaf = { .left = left, .along = line.along, .out = line.out };
    const float w = door->wide_m, top = HOUSE_DOOR_UP_M, low = HOUSE_LOW_BOARD_M;
    if (door->is_boards) {
        add_sheet(&site, &leaf, w, (Vec2){ 0, top }, LOW_BOARD_THICK_M, FACE_DOOR);
    } else {
        add_sheet(&site, &leaf, w, (Vec2){ low, top }, PAPER_THICK_M, FACE_SHOJI);
        built->faces[1].stuff = FACE_SHOJI_BACK;
        for (int32_t i = 2; i < 6; i++) { /* its thin edges */
            built->faces[i].stuff = FACE_WOOD;
        }
        add_sheet(&site, &leaf, w, (Vec2){ 0, low }, LOW_BOARD_THICK_M, FACE_BOARDS);
    }
    /* the frame is behind the paper, which is glued on outside */
    const float half = 0.5f * SCREEN_FRAME_M, in = PAPER_THICK_M + half;
    const Vec2 beams[4][2] = { { { half, 0 }, { half, top } },
                               { { w - half, 0 }, { w - half, top } },
                               { { 0, top - half }, { w, top - half } },
                               { { 0, half }, { w, half } } };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 from = beams[i][0], to = beams[i][1];
        add_beam(&site, on_leaf(&leaf, from.x, from.y, in), on_leaf(&leaf, to.x, to.y, in), half,
                 FACE_WOOD);
    }
}

/* The blade is a line and a door is a plane: where they meet is a point, and its way over the door
 * is the cut. */
static void cut_doors(Sim *sim) {
    const BladeCut *cut = &sim->sword.cut;
    const Vec3 tip = sim->sword.sweep.tip;
    for (int32_t i = 0; i < sim->village.house_count && cut->count > 0; i++) {
        const House *house = &sim->village.houses[i];
        if (house->kind != HOUSE_STORE &&
            plot_gap(&house->walls, (Vec2){ tip.x, tip.y }) < NEAR_HOUSE_M) {
            for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
                cut_wall(sim, house, i, (HouseWall)wall);
            }
        }
    }
    for (int32_t i = 0; i < sim->screens.count; i++) {
        Screen *screen = &sim->screens.all[i];
        if (screen->is_cut_now && screen->cut_step != sim->clock.step) {
            end_cut(sim, i);
        }
    }
}

static void cut_wall(Sim *sim, const House *house, int32_t number, HouseWall wall) {
    const BladeCut *cut = &sim->sword.cut;
    const HouseLine line = house_line(house, wall);
    const float turn = house->walls.turn_rad;
    const Vec2 corner = plot_to_world(&house->walls, line.left);
    const Vec2 along = vec2_rot(line.along, turn), out = vec2_rot(line.out, turn);
    /* a frame like that of a door, for the whole wall */
    const Screen whole = { .corner = { corner.x, corner.y, house->floor_m + HOUSE_DOOR_UP_M },
                           .along = { along.x, along.y, 0 },
                           .out = { out.x, out.y, 0 } };
    bool was_in = false;
    Vec2 was = { 0, 0 };
    for (int32_t i = 0; i < cut->count * LOOKS_PER_SWEEP + 1; i++) {
        const int32_t piece = i / LOOKS_PER_SWEEP < cut->count ? i / LOOKS_PER_SWEEP
                                                               : cut->count - 1;
        const float share =
            (float)(i - piece * LOOKS_PER_SWEEP) / LOOKS_PER_SWEEP;
        const CutSweep *sweep = &cut->sweep[piece];
        const Vec3 base = screen_from_world(
            &whole, vec3_lerp(sweep->from.base, sweep->to.base, share));
        const Vec3 tip =
            screen_from_world(&whole, vec3_lerp(sweep->from.tip, sweep->to.tip, share));
        const bool is_in = (base.z > 0) != (tip.z > 0);
        if (is_in) {
            const Vec3 at = vec3_lerp(base, tip, base.z / (base.z - tip.z));
            const Vec2 now = { at.x, at.y };
            if (was_in) {
                cut_on(sim, (ScreenPlace){ number, wall, 0 }, was, now);
            }
            was = now;
        }
        was_in = is_in;
    }
}

/* the way of the blade over a wall, door by door */
static void cut_on(Sim *sim, ScreenPlace place, Vec2 from, Vec2 to) {
    const House *house = &sim->village.houses[place.house];
    const float wide_m = 0.5f * house_line(house, (HouseWall)place.wall).bay_m;
    const Vec2 by = vec2_sub(to, from);
    const int32_t leaves = screen_leaves(house, (HouseWall)place.wall);
    for (place.leaf = 0; place.leaf < leaves; place.leaf++) {
        const float low = wide_m * (float)place.leaf;
        float enters = 0, leaves_at = 1;
        const float starts[2] = { from.x - low, from.y }, goes[2] = { by.x, by.y };
        const float most[2] = { wide_m, HOUSE_DOOR_UP_M };
        for (int32_t axis = 0; axis < 2; axis++) {
            if (fabsf(goes[axis]) < 1e-6f) {
                leaves_at = starts[axis] < 0 || starts[axis] > most[axis] ? -1 : leaves_at;
                continue;
            }
            const float a = -starts[axis] / goes[axis];
            const float b = (most[axis] - starts[axis]) / goes[axis];
            enters = fmaxf(enters, fminf(a, b));
            leaves_at = fminf(leaves_at, fmaxf(a, b));
        }
        Screen door;
        if (enters >= leaves_at || !screen_at(&sim->village, place, &door)) {
            continue;
        }
        const int32_t number = take_door(sim, &door);
        if (number < 0) {
            continue;
        }
        Screen *screen = &sim->screens.all[number];
        const Vec2 a = { starts[0] + enters * by.x, starts[1] + enters * by.y };
        const Vec2 b = { starts[0] + leaves_at * by.x, starts[1] + leaves_at * by.y };
        if (!screen->is_cut_now) {
            screen->is_cut_now = true;
            screen->is_stopped = false;
            screen->cut_from = a;
            screen->cut_j = 0;
            const ScreenTear slit = { .kind = TEAR_SLIT, .from = a, .to = b };
            screen->cut_tear = screen_tear(&sim->screens, number, &slit)
                                   ? screen->tear_count - 1
                                   : SCREEN_TEARS;
        }
        screen->cut_step = sim->clock.step;
        int32_t bars = 0;
        const float needs_j = screen_costs_j(screen, a, b, &bars);
        if (screen->is_stopped || cut_claim(&sim->sword.cut, needs_j) < needs_j) {
            screen->is_stopped = true;
            continue;
        }
        screen->bars_cut += bars;
        screen->cut_j += needs_j;
        screen->cut_to = b;
        if (screen->cut_tear < SCREEN_TEARS) {
            screen->tears[screen->cut_tear].to = b;
            sim->screens.changed++;
        }
        sim->wood.is_struck = true;
    }
}

/* from `at` on along `way` to the edge of the door, if that is near */
static Vec2 torn_on(const Screen *screen, Vec2 at, Vec2 way) {
    const float to_x = way.x > 0 ? screen->wide_m - at.x : at.x;
    const float to_y = way.y > 0 ? HOUSE_DOOR_UP_M - at.y : at.y;
    const float goes_m =
        fminf(to_x / fmaxf(fabsf(way.x), 1e-4f), to_y / fmaxf(fabsf(way.y), 1e-4f));
    return goes_m > 0 && goes_m < TEARS_ON_M ? vec2_add(at, vec2_scale(way, goes_m)) : at;
}

/* The blade is out of it: what is parted all through is two pieces now. */
static void end_cut(Sim *sim, int32_t number) {
    Screen *screen = &sim->screens.all[number];
    screen->is_cut_now = false;
    const Vec2 way = vec2_sub(screen->cut_to, screen->cut_from);
    if (vec2_len(way) < REACHED_EVERY_M) {
        return;
    }
    screen->cut_from = torn_on(screen, screen->cut_from, vec2_scale(vec2_norm(way), -1));
    screen->cut_to = torn_on(screen, screen->cut_to, vec2_norm(way));
    if (screen->cut_tear < SCREEN_TEARS) {
        screen->tears[screen->cut_tear].from = screen->cut_from;
        screen->tears[screen->cut_tear].to = screen->cut_to;
    }
    const Vec3 from = screen_to_world(screen, screen->cut_from);
    const Vec3 to = screen_to_world(screen, screen->cut_to);
    wood_tell(&sim->wood, &(WoodKnock){ .kind = WOOD_PAPER, .at_m = from, .to_m = to,
                                        .hard = screen->cut_j });
    const int32_t before = wood_count(&sim->wood);
    for (int32_t i = 0; i < before; i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        if (piece->door == number + 1 && piece->is_fast && piece->face_count > 0) {
            part_piece(sim, i, screen);
        }
    }
    screen->pieces_cut += wood_count(&sim->wood) - before;
}

static void part_piece(Sim *sim, int32_t number, const Screen *screen) {
    enum { PARTS_MAX = 4, REACHED_MAX = 64 };
    Wood *wood = &sim->wood;
    const WoodPiece from = wood->pieces[number];
    const Vec2 way = vec2_sub(screen->cut_to, screen->cut_from);
    const float long_m = vec2_len(way);
    const int32_t count = (int32_t)fminf(2 + long_m / REACHED_EVERY_M, REACHED_MAX);
    Vec3 reached[REACHED_MAX];
    for (int32_t i = 0; i < count; i++) {
        const float share = (float)i / (float)(count - 1);
        const Vec3 at = vec3_sub(screen_to_world(screen, vec2_add(screen->cut_from,
                                                                  vec2_scale(way, share))),
                                 vec3_scale(screen->out, 0.5f * SCREEN_FRAME_M));
        reached[i] = wood_to_piece(&from, vec3_sub(at, wood->origin));
    }
    /* unit: along the door, square to the cut */
    const Vec3 up = { 0, 0, 1 };
    const Vec3 across = vec3_add(vec3_scale(screen->along, way.y / long_m),
                                 vec3_scale(up, way.x / long_m));
    const Vec3 on_piece = wood_along_piece(&from, across);
    const WoodPlane cut = { { on_piece, vec3_dot(on_piece, reached[0]) }, reached, count,
                            REACHED_EVERY_M + SCREEN_FRAME_M };
    WoodPiece parts[PARTS_MAX];
    const int32_t made = wood_split(&from, &cut, parts, PARTS_MAX);
    if (made < 2) {
        return;
    }
    const HeroSword *sword = &sim->sword;
    const Vec3 tip_mps = vec3_scale(vec3_sub(sword->sweep.tip, sword->sweep.prev_tip), SIM_HZ);
    const Vec3 middle =
        vec3_sub(screen_to_world(screen, vec2_lerp(screen->cut_from, screen->cut_to, 0.5f)),
                 wood->origin);
    const WoodShove shove = wood_shove_by(tip_mps, middle, screen->cut_j);
    (void)sim_wood_leave_parts(sim, number, parts, made, &shove);
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        if (piece->door == from.door && !piece->is_fast && piece->still_steps == 0) {
            piece->vel_mps = vec3_add(piece->vel_mps, vec3_scale(screen->out, TIPS_OUT_MPS));
        }
        const bool is_over = vec3_dot(across, vec3_sub(piece->at, middle)) * across.z > 0;
        if (piece->door == from.door && piece->is_fast && is_over && piece->is_parted) {
            piece->at.z -= SETTLES_M;
        }
    }
}

bool sim_screens_pierce(Sim *sim, Vec3 at, float radius_m, bool burns) {
    Screen door;
    if (!find_leaf(sim, at, 0.1f, &door) || door.is_boards) {
        return false;
    }
    const Vec3 on = screen_from_world(&door, at);
    const int32_t number = take_door(sim, &door);
    if (number < 0 || on.y > HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M ||
        !wood_door_is_there(&sim->wood, number + 1, at)) {
        return false;
    }
    const ScreenTear hole = { .kind = burns ? TEAR_FIRE : TEAR_HOLE,
                              .from = { on.x, on.y },
                              .to = { on.x, on.y },
                              .opens_m = radius_m };
    return screen_tear(&sim->screens, number, &hole);
}

/* the door whose plane is within near_m of a place */
static bool find_leaf(const Sim *sim, Vec3 at, float near_m, Screen *out) {
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const House *house = &sim->village.houses[i];
        if (fabsf(plot_gap(&house->walls, (Vec2){ at.x, at.y })) > near_m) {
            continue;
        }
        const Vec2 local = plot_to_local(&house->walls, (Vec2){ at.x, at.y });
        for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
            const HouseLine line = house_line(house, (HouseWall)wall);
            const Vec2 off = vec2_sub(local, line.left);
            const float across = vec2_dot(off, line.along) / (0.5f * line.bay_m);
            const float up_m = at.z - house->floor_m;
            if (fabsf(vec2_dot(off, line.out)) < near_m && across > 0 &&
                across < 2 * (float)line.bays && up_m > 0 && up_m < HOUSE_DOOR_UP_M &&
                screen_at(&sim->village, (ScreenPlace){ i, wall, (int32_t)across }, out)) {
                return true;
            }
        }
    }
    return false;
}

/* The lattice holds it back: it drops before the door, and a ragged hole is left. */
static void throw_stones(Sim *sim) {
    const Bodies *bodies = &sim->bodies;
    const int32_t count = sim->stones.thrown < STONES_MAX ? sim->stones.thrown : STONES_MAX;
    for (int32_t i = 0; i < count; i++) {
        const BodyId id = sim->stones.ids[i];
        const Vec3 vel = { bodies->vel_x[id], bodies->vel_y[id], bodies->vel_z[id] };
        const Vec3 at = { bodies->pos_x[id], bodies->pos_y[id], bodies->pos_z[id] };
        const float ahead_m = bodies->radius_m[id] + 1.5f * SIM_DT_S * vec3_len(vel);
        Screen door;
        if (vec3_len(vel) < STONE_FROM_MPS || !find_leaf(sim, at, ahead_m, &door) ||
            -vec3_dot(vel, door.out) < STONE_FROM_MPS) {
            continue;
        }
        const float off_m = screen_from_world(&door, at).z;
        const Vec3 meets = vec3_sub(at, vec3_scale(door.out, off_m));
        if (off_m > 0 && sim_screens_pierce(sim, meets, STONE_TEARS_M, false)) {
            wood_tell(&sim->wood, &(WoodKnock){ .kind = WOOD_PAPER, .at_m = meets, .to_m = meets,
                                                .hard = 1 });
        }
    }
}

/* grass, fences or a cart that burn before a wall */
static void catch_fire(Sim *sim) {
    const Flames flames = sim_flames(sim);
    if (!flames_any(&flames)) {
        return;
    }
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const House *house = &sim->village.houses[i];
        const Vec2 off = flames_way_off(&flames, house->walls.at_m,
                                        vec2_len(house->walls.half_m) + FIRE_REACH_M);
        if (house->kind == HOUSE_STORE || vec2_len(off) == 0) {
            continue;
        }
        for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
            for (int32_t leaf = 0; leaf < screen_leaves(house, (HouseWall)wall); leaf++) {
                Screen door;
                if (!screen_at(&sim->village, (ScreenPlace){ i, wall, leaf }, &door)) {
                    continue;
                }
                const Vec3 at = screen_to_world(
                    &door, (Vec2){ 0.5f * door.wide_m,
                                   HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M - 0.1f });
                if (flames_touch(&flames, &sim->terrain, vec3_add(at, vec3_scale(door.out, 0.1f)))) {
                    const int32_t number = take_door(sim, &door);
                    if (number >= 0 && !screen_burns(&sim->screens.all[number])) {
                        (void)sim_screens_pierce(sim, at, 0, true);
                    }
                }
            }
        }
    }
}

static void blacken(Sim *sim) {
    for (int32_t i = 0; i < sim->screens.count; i++) {
        const Screen *screen = &sim->screens.all[i];
        float widest_m = 0;
        for (int32_t k = 0; k < screen->tear_count; k++) {
            widest_m = screen->tears[k].kind == TEAR_FIRE
                           ? fmaxf(widest_m, screen->tears[k].opens_m)
                           : widest_m;
        }
        if (widest_m > CHARS_FROM_M) {
            wood_char_door(&sim->wood, i + 1, smoothf(CHARS_FROM_M, CHARS_TO_M, widest_m));
        }
    }
}
