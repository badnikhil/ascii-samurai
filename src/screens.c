#include "screens.h"

#include <math.h>

#include "fnv.h"
#include "surface.h"

/* Paper of mulberry of some 40 g/m2 tears for about 1 J/m of a slit by hand and for far less under a
 * razor's edge. From memory, and it hardly counts beside the bars. */
#define PAPER_J_PER_M 0.2f
#define LOW_BOARD_THICK_M 0.012f
#define STANDS_OPEN_M 0.036f /* TASTE: a dry slit, at the middle of a pane, to each side */
#define OPENS_S 0.35f        /* the paper is glued on taut: it springs apart, and curls */
#define WET_OPENS 0.9f       /* so much wider when it is soaked */
/* TASTE: a cloudburst of 30 mm/h that blows against it soaks it in some 20 s; it dries slowly */
#define SOAKS_PER_MM 15.0f
#define DRIES_PER_S 0.004f
/* TASTE, and from memory: fire runs up a hanging sheet at some 0.2 m/s, down it far slower; the
 * picture knows which way (village.glsl) */
#define BURNS_MPS 0.17f
#define BURNS_UNTIL_M 1.9f /* then nothing of the paper is left */
#define FIRE_FROM_M 0.03f
#define WET_WONT_BURN 0.45f
#define SAME_HOLE_M 0.03f

/* cedar of 380 kg/m3, as the other light wood of the village */
const Timber SCREEN_TIMBER = { .share = 1, .kg_per_m3 = 380, .thick_m = SCREEN_FRAME_M };

int32_t screen_leaves(const House *house, HouseWall wall) {
    return 2 * house_line(house, wall).bays;
}

bool screen_at(const Village *village, ScreenPlace place, Screen *out) {
    const House *house = &village->houses[place.house];
    const HouseWall wall = (HouseWall)place.wall;
    const uint8_t bay = house->bay[wall][place.leaf / 2];
    if (house->kind == HOUSE_STORE || (bay != BAY_PAPER && bay != BAY_DOOR)) {
        return false;
    }
    const HouseLine line = house_line(house, wall);
    const float wide_m = 0.5f * line.bay_m, turn = house->walls.turn_rad;
    const Vec2 corner = plot_to_world(
        &house->walls,
        vec2_add(line.left, vec2_scale(line.along, wide_m * (float)place.leaf)));
    const Vec2 along = vec2_rot(line.along, turn), away = vec2_rot(line.out, turn);
    *out = (Screen){ .place = place,
                     .corner = { corner.x, corner.y, house->floor_m + HOUSE_DOOR_UP_M },
                     .along = { along.x, along.y, 0 },
                     .out = { away.x, away.y, 0 },
                     .wide_m = wide_m,
                     .is_boards = bay == BAY_DOOR };
    return true;
}

int32_t screens_take(Screens *screens, const Screen *door) {
    for (int32_t i = 0; i < screens->count; i++) {
        const ScreenPlace *place = &screens->all[i].place;
        if (place->house == door->place.house && place->wall == door->place.wall &&
            place->leaf == door->place.leaf) {
            return i;
        }
    }
    if (screens->count == SCREENS_MAX) {
        return -1;
    }
    screens->all[screens->count] = *door;
    return screens->count++;
}

Vec3 screen_from_world(const Screen *screen, Vec3 at) {
    const Vec3 off = vec3_sub(at, screen->corner);
    return (Vec3){ vec3_dot(off, screen->along), -off.z, vec3_dot(off, screen->out) };
}

Vec3 screen_to_world(const Screen *screen, Vec2 on) {
    const Vec3 at = vec3_add(screen->corner, vec3_scale(screen->along, on.x));
    return (Vec3){ at.x, at.y, at.z - on.y };
}

/* how many of `count` lines, evenly between 0 and long_m, lie between a and b */
static int32_t lines_between(float a, float b, float long_m, int32_t count) {
    int32_t crossed = 0;
    for (int32_t i = 1; i < count; i++) {
        const float at = long_m * (float)i / (float)count;
        crossed += (a < at) != (b < at);
    }
    return crossed;
}

float screen_costs_j(const Screen *screen, Vec2 a, Vec2 b, int32_t *bars) {
    const float paper_m = screen->is_boards ? 0 : HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M;
    const float long_m = vec2_len(vec2_sub(b, a));
    const float edge = 0.5f * SCREEN_FRAME_M;
    const int32_t across = screen->is_boards
                               ? 0
                               : lines_between(a.x, b.x, screen->wide_m, SCREEN_PANES_X) +
                                     lines_between(a.y, b.y, paper_m, SCREEN_PANES_Y);
    /* the four beams round it */
    const int32_t beams = ((a.x < edge) != (b.x < edge)) +
                          ((a.x > screen->wide_m - edge) != (b.x > screen->wide_m - edge)) +
                          ((a.y < edge) != (b.y < edge)) +
                          ((a.y > HOUSE_DOOR_UP_M - edge) != (b.y > HOUSE_DOOR_UP_M - edge));
    const float board_m = long_m * (0.5f * (a.y + b.y) > paper_m ? 1.0f : 0.0f);
    Timber bar = SCREEN_TIMBER, board = SCREEN_TIMBER;
    bar.thick_m = SCREEN_BAR_DEEP_M;
    board.thick_m = LOW_BOARD_THICK_M;
    *bars += across;
    return PAPER_J_PER_M * long_m +
           (float)across * SCREEN_BAR_WIDE_M * SCREEN_BAR_DEEP_M *
               surface_of_timber(&bar).cut_j_per_m2 +
           (float)beams * SCREEN_FRAME_M * SCREEN_FRAME_M *
               surface_of_timber(&SCREEN_TIMBER).cut_j_per_m2 +
           board_m * LOW_BOARD_THICK_M * surface_of_timber(&board).cut_j_per_m2;
}

bool screen_tear(Screens *screens, int32_t number, const ScreenTear *tear) {
    Screen *screen = &screens->all[number];
    for (int32_t i = 0; i < screen->tear_count && tear->kind == TEAR_HOLE; i++) {
        const ScreenTear *old = &screen->tears[i];
        if (old->kind == TEAR_HOLE &&
            vec2_len(vec2_sub(old->from, tear->from)) < SAME_HOLE_M) {
            return false;
        }
    }
    if (screen->tear_count == SCREEN_TEARS) {
        return false;
    }
    screen->tears[screen->tear_count++] = *tear;
    screens->changed++;
    return true;
}

bool screen_burns(const Screen *screen) {
    bool burns = false;
    for (int32_t i = 0; i < screen->tear_count; i++) {
        const ScreenTear *tear = &screen->tears[i];
        burns = burns || (tear->kind == TEAR_FIRE && tear->opens_m < BURNS_UNTIL_M);
    }
    return burns;
}

static void step_tear(const Screen *screen, ScreenTear *tear, float dt_s) {
    tear->age_s += dt_s;
    if (tear->kind == TEAR_SLIT) {
        const float share = fminf(tear->age_s / OPENS_S, 1), left = 1 - share;
        tear->opens_m = STANDS_OPEN_M * (1 + WET_OPENS * screen->wet) * (1 - left * left);
    } else if (tear->kind == TEAR_FIRE) {
        const float dry = screen->wet < WET_WONT_BURN ? 1 - screen->wet : 0;
        const float next_m = tear->opens_m + BURNS_MPS * dry * dt_s;
        tear->opens_m = clampf(next_m, FIRE_FROM_M, BURNS_UNTIL_M);
    }
}

void screens_step(Screens *screens, const Village *village, float rain_mm_h, float dt_s) {
    for (int32_t i = 0; i < screens->count; i++) {
        Screen *screen = &screens->all[i];
        /* the eaves keep off the more, the farther they reach */
        const float eaves_m = village->houses[screen->place.house].eave_out_m +
                              (screen->place.wall == WALL_FRONT
                                   ? village->houses[screen->place.house].veranda_m
                                   : 0);
        const float falls_mm_s = rain_mm_h / 3600 / (1 + eaves_m);
        screen->wet = clampf(screen->wet + (rain_mm_h > 0 ? SOAKS_PER_MM * falls_mm_s
                                                          : -DRIES_PER_S) * dt_s, 0, 1);
        for (int32_t k = 0; k < screen->tear_count; k++) {
            step_tear(screen, &screen->tears[k], dt_s);
        }
    }
}

uint32_t screens_hash(uint32_t hash, const Screens *screens) {
    for (int32_t i = 0; i < screens->count; i++) {
        const Screen *screen = &screens->all[i];
        const int32_t place[] = { screen->place.house, screen->place.wall, screen->place.leaf,
                                  screen->tear_count };
        hash = fnv1a_bytes(hash, place, sizeof place);
        hash = fnv1a_bytes(hash, &screen->wet, sizeof screen->wet);
        for (int32_t k = 0; k < screen->tear_count; k++) {
            const ScreenTear *tear = &screen->tears[k];
            const float all[] = { tear->from.x, tear->from.y, tear->to.x, tear->to.y,
                                  tear->opens_m };
            hash = fnv1a_bytes(hash, all, sizeof all);
        }
    }
    return hash;
}
