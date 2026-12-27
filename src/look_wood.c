#include "look_wood.h"

#include "look_blow_letters.h"
#include "look_scene.h"
#include "physics_constants.h"
#include "rotation.h"

#define CUT_STEPS 24.0f /* so long after the blade the line of the cut is seen */
#define CUT_LETTER 0.6f /* of the size of the arc's */
#define CUT_OUT_M 0.075f /* towards the eye: before the face of a post, and the paper on a board */
#define THROWS_FROM_NS 9.0f /* kg m/s, as WoodKnock.hard */
#define THROWS_MOST_NS 30.0f
#define CHIPS_MOST_J 40.0f
/* chips leave a cut fast, and the air soon stops things so light */
#define CHIPS_FASTER 7.0f
#define CHIPS_SLOW_S 0.07f
#define THROWN_MOST 110
#define THROWN_S 1.4f
#define LIES_UP_M 0.012f
#define CHIP_HALF_M 0.028f
#define DOT_HALF_M 0.016f

static const char CUT_SIGNS[] = "=#=%", DOT_SIGNS[] = ":;,'";

static void add_piece(VillageLook *look, const WoodPiece *piece, Vec3 from, float alpha);
static void add_cut(LookScene *look, const Wood *wood, const WoodBlow *blow, float alpha);
static void throw_up(LookScene *look, const WoodKnock *knock, uint32_t seed, float alpha);
static uint8_t lamp_of(const VillageLook *look, int32_t prop);
static void move_lamp(VillageLook *look, int32_t lamp, int32_t first_part);

void look_wood_collect(VillageLook *look, const Wood *wood, float alpha) {
    look->part_count = 0;
    if (wood->made == 0) {
        return;
    }
    village_look_hide_props(look, wood->props_gone);
    for (int32_t i = 0; i < wood_count(wood); i++) {
        add_piece(look, &wood->pieces[i], vec3_sub(wood->origin, look->at), alpha);
    }
}

static void add_piece(VillageLook *look, const WoodPiece *piece, Vec3 from, float alpha) {
    const Vec3 at = vec3_add(from, vec3_lerp(piece->was_at, piece->at, alpha));
    const Vec3 foot = vec3_add(from, piece->foot);
    const BodyAxes axes =
        body_axes_from(vec3_lerp(piece->was_axes.left, piece->axes.left, alpha),
                       vec3_lerp(piece->was_axes.up, piece->axes.up, alpha));
    const uint8_t lamp = lamp_of(look, piece->prop);
    const int32_t first_part = look->part_count;
    for (int32_t i = 0; i < piece->face_count && look->part_count < VILLAGE_PARTS_MAX; i++) {
        FacePart *part = &look->parts[look->part_count++];
        *part = piece->faces[i];
        part->face.lamp = lamp;
        for (int32_t k = 0; k < 4; k++) {
            const Vec3 stands = vec3_add(at, body_axes_vector(&axes, part->face.corner[k]));
            const Vec3 off = rotation_apply(piece->tilts, vec3_sub(stands, foot));
            part->face.corner[k] = vec3_add(foot, off);
        }
    }
    if (piece->has_flame) {
        move_lamp(look, lamp - 1, first_part);
    }
}

/* to the middle of the paper round it */
static void move_lamp(VillageLook *look, int32_t lamp, int32_t first_part) {
    Vec3 sum = { 0, 0, 0 };
    float corners = 0;
    for (int32_t i = first_part; i < look->part_count; i++) {
        const VillageFace *face = &look->parts[i].face;
        const bool is_paper = face->stuff == FACE_LANTERN || face->stuff == FACE_TORN;
        for (int32_t k = 0; k < 4 && is_paper; k++) {
            sum = vec3_add(sum, face->corner[k]);
            corners++;
        }
    }
    if (lamp >= 0 && corners > 0) {
        const Vec4 at = look->lamps[lamp];
        look->lamps_moved_m[lamp] =
            vec3_sub(vec3_scale(sum, 1 / corners), (Vec3){ at.x, at.y, at.z });
    }
}

/* as VillageFace.lamp: the one behind the paper of a prop */
static uint8_t lamp_of(const VillageLook *look, int32_t prop) {
    uint8_t lamp = 0;
    for (int32_t i = look->prop_faces[prop]; i < look->prop_faces[prop + 1] && lamp == 0; i++) {
        lamp = look->faces[i].lamp;
    }
    return lamp;
}

void look_wood_add_blow(LookScene *look, const Wood *wood, float alpha) {
    for (int32_t i = 0; i < WOOD_BLOWS; i++) {
        add_cut(look, wood, &wood->blows[i], alpha);
    }
    for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
        const WoodKnock *knock = &wood->knocks[i];
        if (knock->kind == WOOD_THUD || knock->kind == WOOD_CUT) {
            throw_up(look, knock, (uint32_t)i, alpha);
        }
    }
}

/* The cut grows with the blade: a pale line of letters on the wood. Later it is the edge of what
 * still stands, and goes out. */
static void add_cut(LookScene *look, const Wood *wood, const WoodBlow *blow, float alpha) {
    const float age = (float)blow->steps + alpha, light = 1 - age / CUT_STEPS;
    if (blow->line_count < 2 || !blow->stays || light <= 0) {
        return;
    }
    const float high_m = CUT_LETTER * letter_height(look);
    const Vec3 to_eye_side = vec3_sub(look->camera.eye, vec3_add(wood->origin, blow->line[0]));
    const Vec3 out = vec3_scale(vec3_norm(to_eye_side), CUT_OUT_M);
    for (int32_t i = 0; i + 1 < blow->line_count; i++) {
        const Vec3 from = vec3_add(vec3_add(wood->origin, out), blow->line[i]);
        const Vec3 way = vec3_sub(blow->line[i + 1], blow->line[i]);
        const int32_t count = 1 + (int32_t)(vec3_len(way) / (LETTER_BROAD * high_m));
        for (int32_t k = 0; k < count; k++) {
            const Vec3 on = vec3_add(from, vec3_scale(way, ((float)k + 0.5f) / (float)count));
            const Vec3 to_eye = vec3_sub(look->camera.eye, on);
            const Vec3 over = vec3_norm(vec3_cross(to_eye, way));
            add_letter(look, (BlowLetter){ .pos = on,
                                           .along = vec3_scale(way, 0.5f / (float)count),
                                           .over = vec3_scale(over, 0.5f * high_m),
                                           .light = light,
                                           .white = BLOW_FRESH,
                                           .glyph = sign_of(CUT_SIGNS, hash2_u32(i, k, 7)) });
        }
    }
}

/* Dots of earth and chips of wood along the edge that lands, or chips alone out of a cut. They fly,
 * fall, lie there and go. */
static void throw_up(LookScene *look, const WoodKnock *knock, uint32_t seed, float alpha) {
    const float t = ((float)knock->steps + alpha) * SIM_DT_S;
    const bool is_cut = knock->kind == WOOD_CUT;
    const float hard = fminf(knock->hard / (is_cut ? CHIPS_MOST_J : THROWS_MOST_NS), 1);
    if (t > THROWN_S || knock->hard < THROWS_FROM_NS) {
        return;
    }
    const uint32_t own = hash_u32(seed);
    for (int32_t i = 0; i < (int32_t)(THROWN_MOST * hard); i++) {
        const bool is_chip = is_cut || i % 3 == 0;
        const float turn = TAU_F * hash_unit(i, 1, own);
        const float out_mps = (0.2f + 0.9f * hash_unit(i, 2, own)) * hard;
        const float bursts_s = CHIPS_FASTER * CHIPS_SLOW_S * (1 - expf(-t / CHIPS_SLOW_S));
        const float up_mps = (0.6f + 1.6f * hash_unit(i, 3, own)) * hard;
        const Vec3 from = vec3_lerp(knock->at_m, knock->to_m, hash_unit(i, 4, own));
        const float ground_m = terrain_height(look->terrain, from.x, from.y);
        const float high_m = is_cut ? fmaxf(from.z - ground_m, 0) : 0;
        const float lands_mps = sqrtf(up_mps * up_mps + 2 * GRAVITY_MPS2 * high_m);
        const float s = fminf(t, (up_mps + lands_mps) / GRAVITY_MPS2);
        const float out_m = out_mps * (s + (is_cut ? bursts_s : 0));
        Vec3 pos = { from.x + out_m * cosf(turn), from.y + out_m * sinf(turn), 0 };
        pos.z = terrain_height(look->terrain, pos.x, pos.y) + LIES_UP_M + high_m +
                s * (up_mps - 0.5f * GRAVITY_MPS2 * s);
        const float whirls = TAU_F * (hash_unit(i, 5, own) + (is_chip ? 3 * s : 0));
        const Vec3 along = vec3_add(vec3_scale(look->camera.right, cosf(whirls)),
                                    vec3_scale(look->camera.up, sinf(whirls)));
        const float half_m = is_chip ? CHIP_HALF_M : DOT_HALF_M;
        const float white = is_cut ? BLOW_FRESH : BLOW_SOIL + (is_chip ? 0.9f : 0);
        const float dot = sign_of(DOT_SIGNS, hash2_u32(i, 6, own));
        const Vec3 over = vec3_norm(vec3_cross(vec3_sub(look->camera.eye, pos), along));
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(along, half_m),
                                       .over = vec3_scale(over, is_chip ? 0.5f * half_m : half_m),
                                       .light = 1 - t / THROWN_S,
                                       .white = white,
                                       .glyph = is_chip ? '-' - ' ' : dot });
    }
}
