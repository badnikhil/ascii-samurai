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
#define FIRST_GLYPH ' '
#define OVER_ROOF_M (LANE_RIDGE_TOP_M + 0.1f)
#define LANE_RIDGE_TOP_M 5.3f
#define OVER_DOORS_M (LANE_DOOR_TOP_M + 0.05f)
#define ROOF_GONE 0.30f /* of the way that the picture opens */
#define WALLS_SINK 0.62f
#define GOES_OUT_M 0.3f /* the cut is so far over its hook when a lantern begins to go out */
#define EAVES_M 0.85f /* the roof and the lanterns reach so far beyond the house */

static void open_house(LookScene *look, const Dwelling *house, float alpha);
static void put_out_lanterns(LookScene *look);
static void add_fire(LookScene *look, Vec3 ash, float burns);
static float fire_burns(const LookScene *look);
static void add_sign(LookScene *look, Vec3 at, Vec2 size_m, char glyph, float tone);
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
}

static void open_house(LookScene *look, const Dwelling *house, float alpha) {
    const float open = lerpf(house->prev_within, house->within, alpha);
    if (open <= 0 || (look->tricks_off & LOOK_CUT) != 0) {
        return;
    }
    const Vec3 at = vec3_sub(look->set.at, look->origin);
    /* First the roof goes, so that it never hides her; then for a moment the paper stands with her
     * shadow on it and her head over it; then the two walls sink. */
    const float cut_m = lerpf(lerpf(OVER_ROOF_M, OVER_DOORS_M, shape_smooth(0, ROOF_GONE, open)),
                              LANE_CUT_M, shape_smooth(WALLS_SINK, 1, open));
    look->cut.in = (Vec4){ at.x + LANE_HOUSE_WEST_M + LANE_WALL_M + 0.03f,
                           at.y + LANE_HOUSE_SOUTH_M + LANE_WALL_M + 0.03f,
                           at.x + LANE_HOUSE_EAST_M + EAVES_M, at.z + cut_m };
    look->cut.room = (Vec4){ at.x + LANE_HOUSE_EAST_M - LANE_WALL_M,
                             at.y + LANE_HOUSE_NORTH_M - LANE_WALL_M, at.z + LANE_FLOOR_M, 0 };
    look->cut.out = (Vec4){ at.x + LANE_HOUSE_WEST_M - EAVES_M,
                            at.y + LANE_HOUSE_SOUTH_M - LANE_DECK_M - 0.2f,
                            at.y + LANE_HOUSE_NORTH_M + EAVES_M, at.z + LANE_WALL_TOP_M + 0.001f };
    put_out_lanterns(look);
}

/* Those under the eaves go with the eaves: the air would shine round a lantern that is not there. */
static void put_out_lanterns(LookScene *look) {
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        LampLight *light = &look->lamps.lights[i];
        if (light->lamp >= 0 && look->set.lamp[light->lamp].kind == LAMP_HANGS) {
            const float hook = look->lamps.state[light->lamp].z;
            light->now *= clampf((look->cut.in.w - hook) / GOES_OUT_M, 0, 1);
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
                 (Vec2){ 0.055f, 0.065f }, "%#x&"[i & 3], 0.16f + 0.22f * glows);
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
                 (1.10f - 0.75f * part) * (0.55f + 0.45f * draw(nth, 6)));
    }
    for (int32_t i = 0; i < (int32_t)(burns * SPARKS); i++) {
        const float turns = t * (0.33f + 0.2f * draw(i, 7)) + draw(i, 8), part = turns - floorf(turns);
        const int32_t nth = i + 31 * (int32_t)fmodf(floorf(turns), 4096);
        const float turn = TAU_F * draw(nth, 9), far = 0.08f + 0.30f * part;
        const Vec3 at = { ash.x + far * cosf(turn + 2 * part), ash.y + far * sinf(turn + 2 * part),
                          ash.z + 0.3f + 1.5f * part };
        if (part < 0.55f + 0.4f * draw(nth, 10)) {
            add_sign(look, at, (Vec2){ 0.032f, 0.046f }, '*', 0.8f * (1 - part));
        }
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
static void add_sign(LookScene *look, Vec3 at, Vec2 size_m, char glyph, float tone) {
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
                      .stuff = SET_FLAME };
}
