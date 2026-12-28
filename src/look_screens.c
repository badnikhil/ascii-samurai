#include "look_screens.h"

#include <math.h>

#include "hash.h"
#include "look_scene.h"
#include "village_faces.h"

#define ROOM_LAMP 36.0f /* by eye: against 0.5 of the glow before each lit window; */
#define GLOW_LEFT 0.5f  /* so much of that is left to an eye that sees the flame's own light */
#define GLOW_EASES_S 0.8f
#define GLOW_BEFORE_M 1.2f
/* as torn_at in screens.glsl */
#define GLUED_M 0.11f
#define END_M 0.05f
#define FLAP_EVERY_M 0.03f
#define FLAPS_MAX 64       /* on one slit */
#define FLAP_FROM_M 0.008f /* a slit that opens less has none */
#define FLAP_LONGER 1.15f  /* than the gap it left; the paper is stretched as it tears */
/* TASTE: how far they stand off the door, and how they stir */
#define STANDS_OFF_RAD 1.25f
#define STIRS_RAD 0.75f
#define STIRS_HZ 1.7f
#define STIRS_ALL_MPS 5.0f
#define WET_HANGS 0.8f
#define MOVES_S 1.5f /* so long after a tear its light is worked out for every picture */

static void add_flaps(VillageLook *look, const Sim *sim, int32_t number, const ScreenTear *slit,
                      float time_s);

void look_screens_collect(VillageLook *look, const Sim *sim, float alpha) {
    const Screens *screens = &sim->screens;
    LookScreens *out = &look->screens;
    out->is_moving = false;
    out->count = screens->count;
    for (int32_t i = 0; i < screens->count; i++) {
        const Screen *screen = &screens->all[i];
        village_look_hide_door(look, screen->place.house, screen->corner, screen->along,
                               screen->wide_m);
        out->door[i] = (Vec4){ screen->wide_m, HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M, screen->wet,
                               (float)screen->tear_count };
        for (int32_t k = 0; k < screen->tear_count; k++) {
            const ScreenTear *tear = &screen->tears[k];
            const int32_t at = i * SCREEN_TEARS + k;
            out->line[at] = (Vec4){ tear->from.x, tear->from.y, tear->to.x, tear->to.y };
            out->tear[at] =
                (Vec4){ tear->opens_m, (float)tear->kind, hash_unit(i, k, 31), tear->age_s };
            out->is_moving |= tear->age_s < MOVES_S;
            if (tear->kind == TEAR_SLIT) {
                add_flaps(look, sim, i, tear, (float)sim_time_s(sim) + alpha * SIM_DT_S);
            }
        }
        out->is_moving |= screen_burns(screen);
    }
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        out->is_moving |= piece->door > 0 && !piece->is_fast && !piece->is_asleep;
    }
}

static float off_bars_m(Vec2 at, float wide_m) {
    const float pane_x = wide_m / SCREEN_PANES_X;
    const float pane_y = (HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M) / SCREEN_PANES_Y;
    const float x = at.x - floorf(at.x / pane_x) * pane_x;
    const float y = at.y - floorf(at.y / pane_y) * pane_y;
    return fminf(fminf(x, pane_x - x), fminf(y, pane_y - y));
}

static float open_at_m(const Screen *screen, const ScreenTear *slit, float share, float long_m) {
    const Vec2 at = vec2_lerp(slit->from, slit->to, share);
    const float held = smoothf(0, GLUED_M, off_bars_m(at, screen->wide_m));
    return slit->opens_m * lerpf(held, 1, screen->wet * screen->wet) *
           smoothf(0, END_M, fminf(share, 1 - share) * long_m);
}

/* What was over the gap is still there: it hangs on the edge of the slit, curled out, in strips
 * that the wind moves. */
static void add_flaps(VillageLook *look, const Sim *sim, int32_t number, const ScreenTear *slit,
                      float time_s) {
    const Screen *screen = &sim->screens.all[number];
    const Vec2 way = vec2_sub(slit->to, slit->from);
    const float long_m = vec2_len(way);
    const int32_t count = (int32_t)fminf(long_m / FLAP_EVERY_M, FLAPS_MAX);
    const float paper_m = HOUSE_DOOR_UP_M - HOUSE_LOW_BOARD_M;
    if (count < 2) {
        return;
    }
    const Vec2 across = { -way.y / long_m, way.x / long_m };
    const Vec3 corner = vec3_sub(screen->corner, look->at);
    const Vec2 wind = wind_at_ref(&sim->wind, screen->corner.x, screen->corner.y);
    const float blows = fminf(vec2_len(wind) / STIRS_ALL_MPS, 1);
    for (int32_t i = 0; i < 2 * count; i++) {
        const float side = i & 1 ? 1.0f : -1.0f;
        const float shares[2] = { (float)(i / 2) / (float)count,
                                  (float)(i / 2 + 1) / (float)count };
        const float open[2] = { open_at_m(screen, slit, shares[0], long_m),
                                open_at_m(screen, slit, shares[1], long_m) };
        const Vec2 on = vec2_lerp(slit->from, slit->to, 0.5f * (shares[0] + shares[1]));
        const Vec2 hinge = vec2_add(on, vec2_scale(across, side * (open[0] + 0.02f)));
        if (fmaxf(open[0], open[1]) < FLAP_FROM_M || hinge.y > paper_m ||
            look->part_count == VILLAGE_PARTS_MAX ||
            !wood_door_is_there(&sim->wood, number + 1, screen_to_world(screen, hinge))) {
            continue;
        }
        Vec3 corners[4]; /* two at the edge of the slit, two at the free end */
        for (int32_t k = 0; k < 2; k++) {
            const float phase = 5.0f * shares[k] + 2 * side + 1.7f * (float)number;
            const float stirs = sinf(TAU_F * STIRS_HZ * time_s + phase) +
                                0.5f * sinf(TAU_F * 2.7f * STIRS_HZ * time_s + 2.3f * phase);
            const float off_rad = (STANDS_OFF_RAD + STIRS_RAD * blows * stirs * 0.67f) *
                                  (1 - WET_HANGS * screen->wet * 0.5f);
            const Vec2 edge = vec2_add(vec2_lerp(slit->from, slit->to, shares[k]),
                                       vec2_scale(across, side * open[k]));
            const float flap_m = FLAP_LONGER * open[k];
            const Vec2 tip = vec2_add(edge, vec2_scale(across, -side * flap_m * cosf(off_rad)));
            corners[k] = vec3_add(corner, vec3_add(vec3_scale(screen->along, edge.x),
                                                   (Vec3){ 0, 0, -edge.y }));
            corners[2 + k] = vec3_add(vec3_add(corner, vec3_scale(screen->along, tip.x)),
                                      vec3_add(vec3_scale(screen->out, flap_m * sinf(off_rad)),
                                               (Vec3){ 0, 0, -tip.y }));
        }
        FacePart *part = &look->parts[look->part_count++];
        *part = (FacePart){ .face = { .corner = { corners[0], corners[1], corners[2], corners[3] },
                                      .cols = 1,
                                      .rows = 1,
                                      .stuff = FACE_FLAP,
                                      .glow = UINT8_MAX,
                                      .seed = hash2_u32(i, number, 77) },
                            .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    }
}

int32_t look_screens_lamps(LookScene *look, const Sim *sim, int32_t lamps) {
    bool has_lamp[VILLAGE_BUILDINGS_MAX] = { false };
    for (int32_t i = 0; i < sim->screens.count && lamps < LOOK_LAMPS; i++) {
        const int32_t number = sim->screens.all[i].place.house;
        if (has_lamp[number]) {
            continue;
        }
        has_lamp[number] = true;
        const House *house = &sim->village.houses[number];
        const Vec3 at = house_lamp_m(house);
        const Vec2 on = plot_to_world(&house->walls, (Vec2){ at.x, at.y });
        look->set.lamps[lamps] = (Vec4){ on.x, on.y, house->floor_m + at.z, ROOM_LAMP };
        const float eased = fminf(sim->screens.all[i].tears[0].age_s / GLOW_EASES_S, 1);
        for (int32_t k = 0; k < lamps; k++) {
            const Vec2 glows = { look->set.lamps[k].x, look->set.lamps[k].y };
            if (look->set.lamp[k].kind == LAMP_PLAIN &&
                plot_gap(&house->walls, glows) < GLOW_BEFORE_M) {
                look->set.lamps[k].w *= lerpf(1, GLOW_LEFT, eased);
            }
        }
        look->set.lamp[lamps++] = (LookLamp){ .kind = LAMP_IN_HOUSE };
    }
    return lamps;
}
