#include "look_wood.h"

#include "look_blow_letters.h"
#include "look_scene.h"
#include "wood_lantern.h"
#include "physics_constants.h"
#include "rotation.h"

#define TEARS_STEPS 4 /* so long a tear opens */
#define CUT_STEPS 36.0f /* so long after the blade the line of the cut is seen */
#define CUT_LETTER 1.0f /* of the size of the arc's */
#define CUT_OUT_M 0.075f /* towards the eye: before the face of a post, and the paper on a board */
#define HANGS_BELOW_M 0.005f /* of the hook of a lantern */
#define HANGS_WITHIN_M 0.35f
#define EATEN_MOST 0.55f /* of the thickness of a beam, by the time it has burnt out */
#define BEAM_LONGER 3.0f /* than it is broad: anything else is only eaten as it crumbles */
#define SLAT_BROAD_M 0.15f /* both ways together: the canes and rails of a fence */
#define SLATS_GO_FROM 0.10f /* of its wood: the first slat has burnt through, */
#define SLATS_GO_UNTIL 0.75f /* and the last */
#define SLAT_GOES_IN 0.08f
#define LEANS_RAD 0.22f /* by the time its foot breaks */
#define NOTCH_PARTS 4
#define NOTCH_HALF_RAD 1.2f
#define NOTCH_LIGHT 0.7f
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
static Vec3 tilted(const WoodPose *pose, Vec3 at);
static Vec3 swung(const WoodPiece *piece, Vec3 hook, Vec3 at);
static Vec3 eaten(const WoodPiece *piece, uint8_t solid, Vec3 corner);
static void add_cut(LookScene *look, const Wood *wood, const WoodBlow *blow, float alpha);
static void add_cut_edge(LookScene *look, const Wood *wood, const WoodPiece *piece, float light);
static void add_cut_line(LookScene *look, Vec3 from, Vec3 to, float light);
static Vec3 corner_of(const Wood *wood, const WoodPiece *piece, const FacePart *face, int32_t k);
static void add_notch(LookScene *look, const WoodNotch *notch);
static void throw_up(LookScene *look, const WoodKnock *knock, uint32_t seed, float alpha);
static uint8_t lamp_of(const VillageLook *look, int32_t prop);
static void move_lamp(VillageLook *look, int32_t lamp, int32_t first_part);

void look_wood_collect(VillageLook *look, const Wood *wood, float alpha) {
    look->part_count = look->house_part_count;
    if (wood->made == 0 || !village_look_make_parts(look)) {
        return;
    }
    village_look_hide_props(look, wood->props_gone);
    for (int32_t i = 0; i < wood_count(wood); i++) {
        add_piece(look, &wood->pieces[i], vec3_sub(wood->origin, look->at), alpha);
    }
}

static void add_piece(VillageLook *look, const WoodPiece *piece, Vec3 from, float alpha) {
    WoodPose pose = look_wood_pose(piece, alpha);
    const uint8_t lamp = piece->prop == WOOD_NO_PROP ? 0 : lamp_of(look, piece->prop);
    const float black_to_m = from.z + piece->fire.foot_m + piece->fire.up_m;
    const float burnt_by = piece->is_fast ? piece->fire.burnt : 0;
    const float leans_rad =
        2 * LEANS_RAD * burnt_by * (hash_unit(piece->prop, 1, 0) < 0.5f ? -1 : 1);
    pose.tilts = vec3_add(pose.tilts, vec3_scale(pose.axes.fwd, leans_rad));
    if (piece->door > 0 && piece->is_fast) {
        from = vec3_add(from, look->screens.slid_m[piece->door - 1]);
    }
    const Vec3 hook = wood_lantern_hook(piece);
    const int32_t first_part = look->part_count;
    for (int32_t i = 0; i < piece->face_count && look->part_count < VILLAGE_PARTS_MAX; i++) {
        /* of a tree only the cut faces: look_trees.c draws the rest as it grew */
        if (piece->tree.is_there && piece->faces[i].face.stuff != FACE_FRESH) {
            continue;
        }
        FacePart *part = &look->parts[look->part_count++];
        *part = piece->faces[i];
        part->face.lamp = lamp;
        if (part->face.stuff == FACE_SHOJI || part->face.stuff == FACE_SHOJI_BACK) {
            part->face.solid = (uint8_t)piece->door;
            part->face.seed = look->screens.seed[piece->door - 1];
            /* no lamp is behind what lies on the ground */
            part->face.glow = piece->is_fast ? look->screens.glow[piece->door - 1] : 0;
        }
        part->charred = (Vec2){ piece->fire.charred, black_to_m };
        if (part->face.stuff == FACE_TORN) {
            const int32_t open = piece->torn_steps < TEARS_STEPS ? piece->torn_steps : TEARS_STEPS;
            part->face.solid = (uint8_t)(open * UINT8_MAX / TEARS_STEPS);
        }
        for (int32_t k = 0; k < 4; k++) {
            const Vec3 corner = eaten(piece, part->face.solid, part->face.corner[k]);
            const Vec3 stands =
                swung(piece, hook, vec3_add(pose.at, body_axes_vector(&pose.axes, corner)));
            part->face.corner[k] = vec3_add(from, tilted(&pose, stands));
        }
    }
    if (piece->has_flame) {
        move_lamp(look, lamp - 1, first_part);
    }
}

WoodPose look_wood_pose(const WoodPiece *piece, float alpha) {
    return (WoodPose){ .at = vec3_lerp(piece->was_at, piece->at, alpha),
                       .foot = piece->foot,
                       .tilts = piece->tilts,
                       .axes = body_axes_from(
                           vec3_lerp(piece->was_axes.left, piece->axes.left, alpha),
                           vec3_lerp(piece->was_axes.up, piece->axes.up, alpha)) };
}

static Vec3 tilted(const WoodPose *pose, Vec3 at) {
    return vec3_add(pose->foot, rotation_apply(pose->tilts, vec3_sub(at, pose->foot)));
}

Vec3 look_wood_posed(const WoodPose *pose, Vec3 on_piece) {
    return tilted(pose, vec3_add(pose->at, body_axes_vector(&pose->axes, on_piece)));
}

/* what hangs from the arm of a post that stands goes with the lantern */
static Vec3 swung(const WoodPiece *piece, Vec3 hook, Vec3 at) {
    const Vec3 from = vec3_sub(at, hook);
    const bool hangs = piece->is_fast && piece->has_flame && from.z < HANGS_BELOW_M &&
                       hypotf(from.x, from.y) < HANGS_WITHIN_M;
    return hangs ? vec3_add(hook, lantern_swing_turned(piece->swing.lean, from)) : at;
}

/* Where a corner of a board or beam is by now: fire makes it thinner, and what crumbles goes one
 * after the other, each into its own middle. */
static Vec3 eaten(const WoodPiece *piece, uint8_t solid, Vec3 corner) {
    const WoodFire *fire = &piece->fire;
    if (fire->burnt <= 0) {
        return corner;
    }
    const WoodBoard *board = NULL;
    for (int32_t i = 0; i < piece->board_count && !board; i++) {
        board = piece->boards[i].solid == solid ? &piece->boards[i] : NULL;
    }
    if (!board) {
        return corner;
    }
    const Vec3 size = vec3_sub(board->high, board->low);
    const Vec3 middle = vec3_lerp(board->low, board->high, 0.5f);
    const float longest = fmaxf(size.x, fmaxf(size.y, size.z));
    const float broad = size.x + size.y + size.z - longest;
    const float later = 0.6f * hash_unit(solid, 0, (uint32_t)piece->prop);
    const bool is_slat = piece->board_count > 1 && broad < SLAT_BROAD_M;
    const float goes_at = lerpf(SLATS_GO_FROM, SLATS_GO_UNTIL, later / 0.6f);
    const float burnt_through =
        is_slat ? smoothf(goes_at, goes_at + SLAT_GOES_IN, fire->burnt) : 0;
    const float left = (1 - smoothf(later, later + 0.4f, fire->crumbled)) * (1 - burnt_through);
    const float thin = longest > BEAM_LONGER * broad ? 1 - EATEN_MOST * fire->burnt : 1;
    const Vec3 off = vec3_sub(corner, middle);
    return (Vec3){ middle.x + off.x * left * (size.x < longest ? thin : 1),
                   middle.y + off.y * left * (size.y < longest ? thin : 1),
                   middle.z + off.z * left * (size.z < longest ? thin : 1) };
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

void look_wood_add_blow(LookScene *look, const Wood *wood, const Trees *trees, float alpha) {
    for (int32_t i = 0; i < WOOD_BLOWS; i++) {
        add_cut(look, wood, &wood->blows[i], alpha);
    }
    const int32_t notches = wood->notched < WOOD_NOTCHES ? (int32_t)wood->notched : WOOD_NOTCHES;
    for (int32_t i = 0; i < notches; i++) {
        if (!trees->items[wood->notches[i].tree].is_felled) {
            add_notch(look, &wood->notches[i]);
        }
    }
    for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
        const WoodKnock *knock = &wood->knocks[i];
        if (knock->kind == WOOD_THUD || knock->kind == WOOD_CUT || knock->kind == WOOD_CROWN ||
            knock->kind == WOOD_STONE) {
            throw_up(look, knock, (uint32_t)i, alpha);
        }
    }
}

/* The cut grows with the blade: a pale line of letters on the wood. Once it is through they stand
 * round the cut face of each half, so that one sees them slide apart, and go out. */
static void add_cut(LookScene *look, const Wood *wood, const WoodBlow *blow, float alpha) {
    const float light = 1 - ((float)blow->steps + alpha) / CUT_STEPS;
    if (blow->line_count < 2 || !blow->stays || light <= 0) {
        return;
    }
    const bool is_through = blow->is_over && blow->count > 0;
    for (int32_t i = 0; i + 1 < blow->line_count && !is_through; i++) {
        add_cut_line(look, vec3_add(wood->origin, blow->line[i]),
                     vec3_add(wood->origin, blow->line[i + 1]), light);
    }
    const WoodPiece *cut = &wood->pieces[blow->piece];
    for (int32_t i = 0; i < wood_count(wood) && is_through; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        if (piece->prop == cut->prop && piece->tree.number == cut->tree.number &&
            piece->is_parted) {
            add_cut_edge(look, wood, piece, light);
        }
    }
}

static void add_cut_edge(LookScene *look, const Wood *wood, const WoodPiece *piece, float light) {
    static const int32_t ROUND[4] = { 0, 1, 3, 2 }; /* the corners of a face, one after the other */
    for (int32_t k = 0; k < piece->face_count * 4; k++) {
        const FacePart *face = &piece->faces[k / 4];
        if (face->face.stuff != FACE_FRESH ||
            !felled_is_last_cut(&piece->tree, face_part_corner(face, 0))) {
            continue;
        }
        const Vec3 from = corner_of(wood, piece, face, ROUND[k % 4]);
        const Vec3 to = corner_of(wood, piece, face, ROUND[(k + 1) % 4]);
        const Vec3 middle = vec3_lerp(corner_of(wood, piece, face, 0),
                                      corner_of(wood, piece, face, 3), 0.5f);
        const Vec3 out = vec3_sub(vec3_lerp(from, to, 0.5f), middle);
        if (vec3_dot(out, vec3_sub(look->camera.eye, middle)) > 0) { /* not through the wood */
            add_cut_line(look, from, to, light);
        }
    }
}

static Vec3 corner_of(const Wood *wood, const WoodPiece *piece, const FacePart *face, int32_t k) {
    return vec3_add(wood->origin, wood_from_piece(piece, face_part_corner(face, k)));
}

static void add_cut_line(LookScene *look, Vec3 from, Vec3 to, float light) {
    const float high_m = CUT_LETTER * letter_height(look);
    const Vec3 out = vec3_scale(vec3_norm(vec3_sub(look->camera.eye, from)), CUT_OUT_M);
    const Vec3 way = vec3_sub(to, from);
    const int32_t count = 1 + (int32_t)(vec3_len(way) / (LETTER_BROAD * high_m));
    for (int32_t k = 0; k < count; k++) {
        const float share = ((float)k + 0.5f) / (float)count;
        const Vec3 on = vec3_add(vec3_add(from, out), vec3_scale(way, share));
        const Vec3 over = vec3_norm(vec3_cross(vec3_sub(look->camera.eye, on), way));
        add_letter(look, (BlowLetter){ .pos = on,
                                       .along = vec3_scale(way, 0.5f / (float)count),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = light,
                                       .white = BLOW_FRESH,
                                       .glyph = sign_of(CUT_SIGNS, hash2_u32(k, count, 7)) });
    }
}

/* pale wood round the side of a trunk that her blade went in on */
static void add_notch(LookScene *look, const WoodNotch *notch) {
    const float to_side = atan2f(notch->from.y, notch->from.x);
    Vec3 was = { 0, 0, 0 };
    for (int32_t i = 0; i <= NOTCH_PARTS; i++) {
        const float turn = to_side + NOTCH_HALF_RAD * (2 * (float)i / NOTCH_PARTS - 1);
        const Vec3 at = vec3_add(notch->at_m, (Vec3){ notch->radius_m * cosf(turn),
                                                      notch->radius_m * sinf(turn), 0 });
        if (i > 0) {
            add_cut_line(look, was, at, NOTCH_LIGHT);
        }
        was = at;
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
