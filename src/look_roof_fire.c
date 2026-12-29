#include "look_roof_fire.h"

#include <math.h>

#include "sim.h"
#include "village_faces.h"

#define PART_M 0.55f      /* a face is drawn in parts so large */
#define POSTS_STAY 0.5f   /* of a post no more than this is burnt: black, and whole */
#define CANES_APART_M 0.7f /* across the rafters, and out from the wall to the eaves */
#define CANE_WIDE_M 0.055f
#define OVER_WALL_M 0.1f   /* what is higher over the walls belongs to the roof, */
#define CEILING_OVER_M 0.02f /* boards so far over the doors are the ceiling of the room */
#define EAVES_HANG_M 1.2f  /* and canes from so far below: the eaves come down lower */
#define DARK_FROM 0.25f    /* so much of the walls is burnt when no lamp is left behind them */
#define LAMP_FALLS 0.5f    /* so much of the straw over the lamp of a room is burnt when that is gone */
#define FRAME_FACES_MAX 700
#define SKY_COMES_IN_BY 12 /* PERF: cells; then the shade below is drawn anew */

typedef struct {
    VillageLook *look;
    const RoofFire *roof;
    Vec2 along; /* the front of the house */
} Burning;

static void add_house(const Burning *of, int32_t house);
static void add_in_parts(const Burning *of, const VillageFace *face, float whole_burnt);
static uint8_t burnt_at(const Burning *of, const VillageFace *face, Vec3 at);
static float straw_burnt_at(const RoofFire *roof, Vec2 local_m);
static float wall_burnt_at(const RoofFire *roof, Vec3 local);
static void add_frame(const Burning *of);
static void add_canes(Site3 *site, const House *house);
static void put_lamps_out(VillageLook *look, const RoofFire *roof);

/* PERF: ten thousand parts take 0.9 ms, and fire eats on only fifteen times a second. When it has,
 * they wait for a picture without a new step of the simulation, which has the time: before the
 * next tick at the latest. */
static bool are_as_they_were(VillageLook *look, uint32_t steps) {
    const bool has_new_step = steps != look->houses_of.steps_seen;
    look->houses_of.steps_seen = steps;
    if (look->houses_of.changes != look->changes) {
        return false;
    }
    const uint32_t ticks = steps / ROOF_TICK_STEPS - look->houses_of.tick;
    const bool can_wait = has_new_step && steps % ROOF_TICK_STEPS < ROOF_TICK_STEPS - 1;
    return ticks == 0 || (ticks == 1 && can_wait);
}

void look_roof_fire_collect(VillageLook *look, const Sim *sim) {
    if (!look->parts || !look->of_houses) {
        return;
    }
    look->straw_gone = roof_fires_open(&sim->roof_fires) / SKY_COMES_IN_BY;
    if (are_as_they_were(look, sim->roof_fires.steps)) {
        return;
    }
    look->part_count = 0;
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const RoofFire *roof = &sim->roof_fires.all[i];
        if (roof->has_burnt) {
            const float turn = roof->house.walls.turn_rad;
            const Burning of = { look, roof, { cosf(turn), sinf(turn) } };
            village_look_hide_house(look, i, &roof->house.walls);
            add_house(&of, i);
            add_frame(&of);
            put_lamps_out(look, roof);
        }
    }
    look->house_part_count = look->part_count;
    look->houses_made++;
    look->houses_of.tick = sim->roof_fires.steps / ROOF_TICK_STEPS;
    look->houses_of.changes = look->changes;
}

static bool took_lamp(const RoofFire *roof) {
    const Vec3 lamp = house_lamp_m(&roof->house);
    return straw_burnt_at(roof, (Vec2){ lamp.x, lamp.y }) > LAMP_FALLS;
}

bool look_roof_fire_took_lamp(const Sim *sim, int32_t house) {
    const RoofFire *roof = &sim->roof_fires.all[house];
    return roof->has_burnt && took_lamp(roof);
}

static void add_house(const Burning *of, int32_t house) {
    const VillageLook *look = of->look;
    const bool has_no_lamp = took_lamp(of->roof);
    for (int32_t i = look->house_faces[house]; i < look->house_faces[house + 1]; i++) {
        VillageFace face = look->of_houses[i];
        const float over_wall_m = look->at.z + face.corner[0].z - of->roof->house.wall_top_m;
        const bool is_ceiling = face.stuff == FACE_DARK && over_wall_m > -EAVES_HANG_M;
        if (face.stuff == FACE_WOOD && over_wall_m > OVER_WALL_M) {
            face.stuff = FACE_CANE; /* what holds the ridge down goes with it, as canes do */
        }
        const bool is_gone = face.stuff == FACE_LANTERN && has_no_lamp;
        if (!is_ceiling && !is_gone) { /* it kept the light of the sky out: now one sees the frame */
            add_in_parts(of, &face, -1);
        }
    }
}

/* whole_burnt: 0..1, all of it alike; below 0: as the cells there are */
static void add_in_parts(const Burning *of, const VillageFace *face, float whole_burnt) {
    VillageLook *look = of->look;
    const Vec3 *c = face->corner;
    const bool is_alike = whole_burnt >= 0;
    const float wide_m = fmaxf(vec3_len(vec3_sub(c[1], c[0])), vec3_len(vec3_sub(c[3], c[2])));
    const float tall_m = fmaxf(vec3_len(vec3_sub(c[2], c[0])), vec3_len(vec3_sub(c[3], c[1])));
    const int32_t cols = is_alike ? 1 : (int32_t)ceilf(wide_m / PART_M);
    const int32_t rows = is_alike ? 1 : (int32_t)ceilf(tall_m / PART_M);
    for (int32_t i = 0; i < cols * rows && look->part_count < VILLAGE_HOUSE_PARTS_MAX; i++) {
        FacePart *part = &look->parts[look->part_count++];
        *part = (FacePart){ .face = *face };
        for (int32_t k = 0; k < 4; k++) {
            part->part[k] = (Vec2){ (float)(i % cols + (k & 1)) / (float)cols,
                                    (float)(i / cols + (k >> 1)) / (float)rows };
            part->burnt[k] = is_alike ? (uint8_t)fmaxf(UINT8_MAX * whole_burnt, 1)
                                      : burnt_at(of, face, face_part_corner(part, k));
        }
    }
}

/* never 0: the shader knows by it that the house is open */
static uint8_t burnt_at(const Burning *of, const VillageFace *face, Vec3 at) {
    const House *house = &of->roof->house;
    const Vec2 off = { of->look->at.x + at.x - house->walls.at_m.x,
                       of->look->at.y + at.y - house->walls.at_m.y };
    const Vec2 across = { -of->along.y, of->along.x };
    const Vec3 local = { vec2_dot(off, of->along), vec2_dot(off, across), of->look->at.z + at.z };
    const bool is_straw = face->stuff == FACE_THATCH || face->stuff == FACE_THATCH_END ||
                          face->stuff == FACE_BUNDLE;
    const float over_wall_m = local.z - house->wall_top_m;
    const bool is_eave = face->stuff == FACE_CANE && over_wall_m > -EAVES_HANG_M;
    const bool is_ceiling = face->stuff == FACE_BOARDS &&
                            local.z > house->floor_m + HOUSE_DOOR_UP_M + CEILING_OVER_M;
    const bool is_on_roof = is_straw || is_eave || is_ceiling || over_wall_m > OVER_WALL_M;
    float burnt = is_on_roof ? straw_burnt_at(of->roof, (Vec2){ local.x, local.y })
                             : wall_burnt_at(of->roof, local);
    if (!is_on_roof && face->stuff == FACE_WOOD) {
        burnt = fminf(burnt, POSTS_STAY);
    }
    return (uint8_t)fmaxf(UINT8_MAX * burnt, 1);
}

/* 0: outside the roof */
static const RoofCell *roof_cell(const RoofFire *roof, int32_t col, int32_t row) {
    static const RoofCell NONE;
    const bool is_there = col >= 0 && row >= 0 && col < roof->cols && row < roof->rows;
    return is_there ? &roof->cells[row * ROOF_COLS + col] : &NONE;
}

static float straw_burnt_at(const RoofFire *roof, Vec2 at) {
    const float x = clampf(at.x / ROOF_CELL_M + 0.5f * (float)(roof->cols - 1), 0,
                           (float)(roof->cols - 1) - 1e-3f);
    const float y = clampf(at.y / ROOF_CELL_M + 0.5f * (float)(roof->rows - 1), 0,
                           (float)(roof->rows - 1) - 1e-3f);
    const int32_t col = (int32_t)x, row = (int32_t)y;
    const float in_x = x - (float)col, in_y = y - (float)row;
    const RoofCell *front = roof_cell(roof, col, row), *back = roof_cell(roof, col, row + 1);
    const RoofCell *front_right = roof_cell(roof, col + 1, row);
    const RoofCell *back_right = roof_cell(roof, col + 1, row + 1);
    return lerpf(lerpf(front->burnt, front_right->burnt, in_x),
                 lerpf(back->burnt, back_right->burnt, in_x), in_y);
}

/* It burns from the top down: its foot goes when its head has long been gone. */
static float wall_burnt_at(const RoofFire *roof, Vec3 at) {
    const House *house = &roof->house;
    const int32_t col = floor_to_i32(at.x / ROOF_CELL_M + 0.5f * (float)(roof->cols - 1));
    const int32_t row = floor_to_i32(at.y / ROOF_CELL_M + 0.5f * (float)(roof->rows - 1));
    float most = 0;
    for (int32_t i = 0; i < 4; i++) {
        most = fmaxf(most, roof_cell(roof, col + i % 2, row + i / 2)->wall);
    }
    const float up = (at.z - house->floor_m) / (house->wall_top_m - house->floor_m);
    return clampf(2 * most - (1 - clampf(up, 0, 1)), 0, 1);
}

/* the timbers that still stand, and the canes that the straw is tied to */
static void add_frame(const Burning *of) {
    static VillageFace faces[FRAME_FACES_MAX];
    const RoofFire *roof = of->roof;
    VillageLook built = { .faces = faces, .room = FRAME_FACES_MAX, .at = of->look->at };
    Site3 site = { .look = &built, .plot = roof->house.walls };
    for (int32_t i = 0; i < roof->timber_count; i++) {
        const RoofTimber *timber = &roof->timbers[i];
        built.face_count = site.first_face = 0;
        site.seed = roof->house.seed + (uint32_t)i;
        if (!timber->has_fallen) {
            add_beam(&site, timber->low, timber->high, ROOF_TIMBER_HALF_M, FACE_WOOD);
        }
        for (int32_t f = 0; f < built.face_count; f++) {
            add_in_parts(of, &faces[f], fminf(timber->burnt, POSTS_STAY));
        }
    }
    built.face_count = 0;
    add_canes(&site, &roof->house);
    for (int32_t f = 0; f < built.face_count; f++) {
        add_in_parts(of, &faces[f], -1);
    }
}

/* a flat strip just under the straw */
static void add_cane(Site3 *site, const House *house, Vec2 from, Vec2 to) {
    const Vec2 along = vec2_norm(vec2_sub(to, from));
    const Vec3 side = { -along.y * CANE_WIDE_M, along.x * CANE_WIDE_M, 0 };
    const float under_m = house->roof_thick_m;
    const Vec3 a = { from.x, from.y, house_slopes_m(house, from) - under_m };
    const Vec3 b = { to.x, to.y, house_slopes_m(house, to) - under_m };
    add_face(site, (Vec3[4]){ vec3_add(a, side), vec3_add(b, side), a, b }, FACE_CANE);
}

static void add_canes(Site3 *site, const House *house) {
    const Vec2 reach = { house->walls.half_m.x + house->eave_out_m,
                         house->walls.half_m.y + house->eave_out_m };
    const float hip_m = fminf(house->gable_in_m, reach.y);
    for (float in_m = 0.1f; in_m < reach.y; in_m += CANES_APART_M) { /* round the roof */
        const float x = reach.x - fminf(in_m, hip_m), y = reach.y - in_m;
        add_cane(site, house, (Vec2){ -x, -y }, (Vec2){ x, -y });
        add_cane(site, house, (Vec2){ x, y }, (Vec2){ -x, y });
        if (in_m < hip_m) {
            add_cane(site, house, (Vec2){ x, -y }, (Vec2){ x, y });
            add_cane(site, house, (Vec2){ -x, y }, (Vec2){ -x, -y });
        }
    }
    const float out_m = house->eave_out_m;
    for (float x = -reach.x + out_m; x < reach.x - out_m; x += CANES_APART_M) {
        add_cane(site, house, (Vec2){ x, -reach.y }, (Vec2){ x, -reach.y + out_m });
        add_cane(site, house, (Vec2){ x, reach.y }, (Vec2){ x, reach.y - out_m });
    }
    for (float y = -reach.y + out_m; y < reach.y - out_m && hip_m > 0; y += CANES_APART_M) {
        add_cane(site, house, (Vec2){ -reach.x, y }, (Vec2){ -reach.x + out_m, y });
        add_cane(site, house, (Vec2){ reach.x, y }, (Vec2){ reach.x - out_m, y });
    }
}

static void put_lamps_out(VillageLook *look, const RoofFire *roof) {
    for (int32_t i = 0; i < look->lamp_count; i++) {
        Vec4 *lamp = &look->lamps[i];
        const Vec2 at = plot_to_local(
            &roof->house.walls, (Vec2){ look->at.x + lamp->x, look->at.y + lamp->y });
        const Vec2 half = roof->house.walls.half_m;
        const bool is_its_own = !look->is_on_post[i] && fabsf(at.x) < half.x + 1 &&
                                fabsf(at.y) < half.y + 1;
        const Vec3 behind = { clampf(at.x, -half.x, half.x), clampf(at.y, -half.y, half.y),
                              look->at.z + lamp->z };
        if (is_its_own && wall_burnt_at(roof, behind) > DARK_FROM) {
            lamp->w = 0;
        }
    }
}
