#include "look_house.h"

#include "hash.h"
#include "hero_shape.h"
#include "lane_house.h"
#include "lane_room.h"
#include "look_scene.h"
#include "sim.h"

#define FIRE_WIDE_M 0.20f
#define SMOKE_HOLE_M 2.3f /* over the ash: there it is out of the room */
#define EMBERS_BURN 0.08f
#define STEAM 22
#define FIRST_GLYPH ' '
#define ROOF_UP_M 9.0f /* there it is out of the picture: ROOF_GONE_M in cutaway.glsl */
#define ROOF_UP_BY 0.85f /* of the time that the house takes to open */
#define WEST_FROM 0.20f
#define LANTERN_OUT_UP_M 0.8f
/* the walls stay as high as a knee */
#define SOUTH_SINKS_M (LANE_DOOR_TOP_M - LANE_CUT_M)
#define WEST_SINKS_M (LANE_WALL_TOP_M - LANE_CUT_M)

static void open_house(LookScene *look, const Dwelling *house, float alpha);
static void put_out_lanterns(LookScene *look);
static float fire_burns(const LookScene *look);
static void add_steam(LookScene *look, Vec3 ash);
static void add_sign(LookScene *look, Vec3 at, Vec2 size_m, char glyph, float tone,
                     uint8_t stuff);
static float draw(int32_t i, int32_t which);

void look_house_collect(LookScene *look, const LookFrom *from) {
    const Dwelling *house = &from->sim->house;
    look->cut = (LookCut){ 0 };
    if (!house->is_there || !from->dress) {
        return;
    }
    open_house(look, house, from->alpha);
    const Vec2 fire = vec2_sub(house->plan.hearth, (Vec2){ look->origin.x, look->origin.y });
    const Vec3 ash = { fire.x, fire.y,
                       house->plan.door.z - LANE_FLOOR_M + LANE_ASH_M - look->origin.z };
    look_fires_add(&look->fires, (LookFire){ .at = ash,
                                             .wide_m = FIRE_WIDE_M,
                                             .burns = fmaxf(fire_burns(look), EMBERS_BURN),
                                             .roof_m = SMOKE_HOLE_M });
    if (fire_burns(look) > 0.5f) {
        add_steam(look, (Vec3){ fire.x, fire.y,
                                house->plan.door.z - LANE_FLOOR_M + LANE_KETTLE_M - look->origin.z });
    }
}

static void open_house(LookScene *look, const Dwelling *house, float alpha) {
    const float open = lerpf(house->prev_within, house->within, alpha);
    const Vec3 eye = look->camera.eye;
    if (open <= 0 || (look->tricks_off & LOOK_CUT) != 0 ||
        house_is_inside(house, eye)) { /* a film from within the room */
        return;
    }
    const Vec3 at = vec3_sub(look->set.at, look->origin);
    /* it is heavy: slow at first, and it comes down as softly */
    const float up = clampf(open / ROOF_UP_BY, 0, 1);
    const float low = lerpf(house->prev_low, house->low, alpha);
    look->cut.house = (Vec4){ at.x + LANE_HOUSE_WEST_M, at.y + LANE_HOUSE_SOUTH_M,
                              at.x + LANE_HOUSE_EAST_M, at.y + LANE_HOUSE_NORTH_M };
    look->cut.moves = (Vec4){ at.z, ROOF_UP_M * up * up, SOUTH_SINKS_M * shape_smooth(0, 1, low),
                              WEST_SINKS_M * shape_smooth(WEST_FROM, 1, open) };
    put_out_lanterns(look);
}

/* The air would shine round a lantern that is not there. */
static void put_out_lanterns(LookScene *look) {
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        LampLight *light = &look->lamps.lights[i];
        if (light->lamp >= 0 && look->set.lamp[light->lamp].kind == LAMP_HANGS) {
            light->now *= clampf(1 - look->cut.moves.y / LANTERN_OUT_UP_M, 0, 1);
        }
    }
}

/* out of the spout, wider and paler as it rises, lit by the fire under it */
static void add_steam(LookScene *look, Vec3 kettle) {
    const float t = look->time_s;
    for (int32_t i = 0; i < STEAM; i++) {
        const float turns = 0.42f * t + (float)i / STEAM, part = turns - floorf(turns);
        const float sway = part * (0.10f * sinf(2.1f * t - 5 * part) + 0.06f * (draw(i, 11) - 0.5f));
        const float wide = 0.026f + 0.040f * part;
        add_sign(look, (Vec3){ kettle.x + 0.12f + sway, kettle.y - 0.5f * sway, kettle.z + 0.20f + 0.75f * part },
                 (Vec2){ wide, 1.2f * wide }, "~()s"[i & 3], 1.1f * (1 - part) * fminf(8 * part, 1),
                 SET_PLASTER);
    }
}

static float fire_burns(const LookScene *look) {
    for (int32_t i = 0; i < look->set.lamp_count; i++) {
        if (look->set.lamp[i].kind == LAMP_HEARTH) {
            return look->lamps.state[i].w;
        }
    }
    return 0;
}

static float draw(int32_t i, int32_t which) {
    return hash_unit(i, which, 0xf17eu);
}

/* upright in the picture */
static void add_sign(LookScene *look, Vec3 at, Vec2 size_m, char glyph, float tone,
                     uint8_t stuff) {
    SolidMesh *mesh = &look->things;
    if (mesh->letter_count >= mesh->letter_max) {
        mesh->left_out++;
        return;
    }
    const Vec3 to_eye = vec3_scale(look->camera.fwd, -1);
    mesh->letters[mesh->letter_count++] =
        (MeshLetter){ .pos = at,
                      .normal = to_eye,
                      .grain = vec3_scale(look->camera.up, -1),
                      .half_m = vec2_scale(size_m, 0.5f),
                      .place = { (float)(glyph - FIRST_GLYPH), tone },
                      .stuff = stuff };
}
