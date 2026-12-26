#include "look_house.h"

#include "hash.h"
#include "hero_shape.h"
#include "lane_house.h"
#include "lane_room.h"
#include "look_scene.h"
#include "sim.h"

#define FLAMES 90
#define EMBERS 30
#define SPARKS 5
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
static void add_fire(LookScene *look, Vec3 ash, float burns);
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
    add_fire(look, (Vec3){ fire.x, fire.y,
                           house->plan.door.z - LANE_FLOOR_M + LANE_ASH_M - look->origin.z },
             fire_burns(look));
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

/* Tongues that rise out of the embers, narrow, tear off and are gone; each sign is on its own way,
 * dense and nearly white below, thin and red at the tip. */
static void add_fire(LookScene *look, Vec3 ash, float burns) {
    const float t = look->time_s;
    for (int32_t i = 0; i < EMBERS; i++) {
        const float turn = TAU_F * draw(i, 1), far = 0.22f * sqrtf(draw(i, 2));
        const float glows = 0.5f + 0.5f * sinf(t * (0.8f + 1.7f * draw(i, 3)) + 9 * draw(i, 4));
        add_sign(look,
                 (Vec3){ ash.x + far * cosf(turn), ash.y + far * sinf(turn), ash.z + 0.05f },
                 (Vec2){ 0.055f, 0.065f }, "%#x&"[i & 3], 0.16f + 0.22f * glows, SET_FLAME);
    }
    for (int32_t i = 0; i < (int32_t)(burns * FLAMES); i++) {
        const float turns = t * (1.25f + 0.9f * draw(i, 1)) + draw(i, 2), part = turns - floorf(turns);
        const int32_t nth = i + 97 * (int32_t)fmodf(floorf(turns), 4096);
        const float turn = TAU_F * draw(nth, 3), reach = 0.35f + 0.65f * draw(nth, 5);
        const float far = 0.20f * sqrtf(draw(nth, 4)) * (1 - 0.85f * part);
        /* all of them lean and swing with the air that they draw up */
        const float sway = 0.07f * part * sinf(5.3f * t + 2.1f * part);
        const Vec3 at = { ash.x + far * cosf(turn) + sway, ash.y + far * sinf(turn) - 0.5f * sway,
                          ash.z + 0.05f + 0.80f * reach * part };
        const float wide = 1.05f - 0.45f * part;
        const char glyph = part < 0.25f ? "#@&%"[nth & 3] : part < 0.65f ? "()$*"[nth & 3]
                                                                         : "^'!~"[nth & 3];
        add_sign(look, at, (Vec2){ 0.062f * wide, 0.095f * wide }, glyph,
                 (1.10f - 0.75f * part) * (0.55f + 0.45f * draw(nth, 6)), SET_FLAME);
    }
    for (int32_t i = 0; i < (int32_t)(burns * SPARKS); i++) {
        const float turns = t * (0.33f + 0.2f * draw(i, 7)) + draw(i, 8), part = turns - floorf(turns);
        const int32_t nth = i + 31 * (int32_t)fmodf(floorf(turns), 4096);
        const float turn = TAU_F * draw(nth, 9), far = 0.08f + 0.30f * part;
        const Vec3 at = { ash.x + far * cosf(turn + 2 * part), ash.y + far * sinf(turn + 2 * part),
                          ash.z + 0.3f + 1.5f * part };
        if (part < 0.55f + 0.4f * draw(nth, 10)) {
            add_sign(look, at, (Vec2){ 0.032f, 0.046f }, '*', 0.8f * (1 - part), SET_FLAME);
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
