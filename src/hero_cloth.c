#include "hero_cloth.h"

#include <assert.h>
#include <string.h>

#include "clock.h"
#include "cloth_body.h"
#include "fnv.h"
#include "hero_body.h"
#include "noise.h"
#include "physics_constants.h"

/* 1/2 rho Cd / (kg of cloth per m^2) */
#define DRAG_PER_M(kg_per_m2) (0.5f * AIR_DENSITY_KGM3 * CLOTH_DRAG_COEFFICIENT / (kg_per_m2))

#define TAIL_LENGTH_M 0.45f /* below the band that holds it */
#define TAIL_KG 0.10f
#define TAIL_WIDTH_M 0.08f /* as it is drawn */
#define RIBBON_LENGTH_M 0.18f
#define SLEEVE_DROP_M 0.28f
#define SASH_LENGTH_M 0.40f
#define HAKAMA_LENGTH_M 0.90f
/* Half the width of the open hakama, forward and to the left, at the waist and at the hem. Folded
 * its pleats are HAKAMA_FOLD of that. */
#define HAKAMA_WAIST_FWD_M 0.086f
#define HAKAMA_WAIST_LEFT_M 0.114f
#define HAKAMA_HIPS_FWD_M 0.19f
#define HAKAMA_HIPS_LEFT_M 0.23f
#define HAKAMA_HEM_FWD_M 0.42f
#define HAKAMA_HEM_LEFT_M 0.42f
#define HAKAMA_FOLD 0.50f
#define HAKAMA_TOP_M 0.170f /* above the hip joints */

#define TAIL_ROWS 9 /* the first is held at the head, the second where the band ends */
#define RIBBON_ROWS 4
#define SLEEVE_COLS 4
#define SLEEVE_ROWS 3
#define SLEEVE_COL_M ((UPPER_ARM_M / 2 + FOREARM_M) / (SLEEVE_COLS - 1))
#define SASH_ROWS 4
#define SCARF_COLS 2
#define SCARF_ROWS 9
#define SCARF_WIDE_M 0.105f /* spread out; it is gathered in the knot */
#define SCARF_KNOT_WIDE 0.40f
static const float SCARF_LENGTH_M[2] = { 0.80f, 0.60f }; /* the long end and the short one */
#define HAKAMA_COLS 12
#define HAKAMA_ROWS 5

/* How far the pleats keep the cloth off the middle of a leg: they are pressed and stand by
 * themselves, more so the wider the cloth is. This is what gives it the shape of an A. */
#define LEG_M (THIGH_M + SHANK_M)
#define HAKAMA_OFF_HIP_M 0.09f
#define HAKAMA_OFF_ANKLE_M 0.12f

/* the A it is pressed into: half its width at the hips and at the hem, and from row to row */
#define PRESSED_HIPS_FWD_M 0.13f
#define PRESSED_HIPS_LEFT_M 0.16f
#define PRESSED_HEM_FWD_M 0.23f
#define PRESSED_HEM_LEFT_M 0.25f
#define PRESSED_ROW_M 0.222f
#define PLEAT_SPRING_PER_S2 20.0f

/* Sitting on her heels: down from the waist every other column, the front first and on to her left
 * as far as the back, (forward, left, up) from her hip joints. In front the cloth goes over her
 * thighs and down before her knees, at the sides and behind it lies out on the floor. Laid by eye
 * beside pictures. */
#define SEATED_FLOOR_M (-0.245f)
#define RULES_LATE 6                /* they act in every substep: a little of them is much */
#define SEATED_SPRING_PER_S2 260.0f /* pulled smooth, and her legs lie on what is under them */
/* clang-format off */
static const float SEATED[HAKAMA_COLS / 2 + 1][HAKAMA_ROWS][3] = {
    { { 0.086f, 0, 0.170f }, { 0.175f, 0, 0.030f }, { 0.290f, 0, -0.055f },
      { 0.400f, 0, -0.125f }, { 0.460f, 0, SEATED_FLOOR_M } },
    { { 0.074f, 0.057f, 0.170f }, { 0.170f, 0.100f, 0.040f }, { 0.290f, 0.125f, -0.045f },
      { 0.405f, 0.140f, -0.115f }, { 0.465f, 0.150f, SEATED_FLOOR_M } },
    { { 0.043f, 0.099f, 0.170f }, { 0.110f, 0.185f, 0.045f }, { 0.200f, 0.235f, -0.060f },
      { 0.285f, 0.265f, -0.165f }, { 0.330f, 0.290f, SEATED_FLOOR_M } },
    { { 0, 0.114f, 0.170f }, { 0, 0.200f, 0.055f }, { 0.010f, 0.255f, -0.055f },
      { 0.020f, 0.310f, -0.160f }, { 0.030f, 0.360f, SEATED_FLOOR_M } },
    { { -0.043f, 0.099f, 0.170f }, { -0.090f, 0.175f, 0.055f }, { -0.140f, 0.225f, -0.055f },
      { -0.180f, 0.270f, -0.165f }, { -0.210f, 0.310f, SEATED_FLOOR_M } },
    { { -0.074f, 0.057f, 0.170f }, { -0.150f, 0.100f, 0.065f }, { -0.215f, 0.130f, -0.045f },
      { -0.270f, 0.155f, -0.165f }, { -0.310f, 0.180f, SEATED_FLOOR_M } },
    { { -0.086f, 0, 0.170f }, { -0.165f, 0, 0.070f }, { -0.235f, 0, -0.045f },
      { -0.285f, 0, -0.165f }, { -0.330f, 0, SEATED_FLOOR_M } },
};
/* clang-format on */

#define SETTLE_STEPS 40

/* The wind field ends at gusts of 5 m; what makes a ribbon flutter are eddies of its own size. */
#define EDDY_M 0.5f
#define EDDY_SPREAD 0.25f   /* of the wind at the node */
#define NOISE_SPREAD 0.164f /* of noise2, sqrt(0.0268) */
#define EDDY_SEED 0x636C6F74u

typedef enum { KIND_TAIL, KIND_RIBBON, KIND_SLEEVE, KIND_SASH, KIND_HAKAMA, KIND_SCARF } OutfitKind;

typedef struct {
    ClothPiece piece;
    ClothUnder under;
} OutfitCloth;

#define UPPER_BODY (STUFF_BIT(STUFF_HAIR) | STUFF_BIT(STUFF_SKIN) | STUFF_BIT(STUFF_SHIRT))
#define LOWER_BODY STUFF_BIT(STUFF_LEGGINGS)
#define ARMS STUFF_BIT(STUFF_SLEEVE)

/* clang-format off */
static const OutfitCloth CLOTHS[] = {
    [KIND_TAIL] = {
        { .cols = 1, .rows = TAIL_ROWS, .held_rows = 2, .bend = 0.9f, .damping_per_s = 1.5f,
          .drag_per_m = DRAG_PER_M(TAIL_KG / (TAIL_LENGTH_M * TAIL_WIDTH_M)) },
        { UPPER_BODY, 0.02f } },
    [KIND_RIBBON] = { /* silk, sewn double */
        { .cols = 1, .rows = RIBBON_ROWS, .held_rows = 1, .bend = 0.8f, .damping_per_s = 1.5f,
          .drag_per_m = DRAG_PER_M(0.45f) },
        { UPPER_BODY, 0.02f } },
    [KIND_SLEEVE] = { /* silk of 0.12 kg/m^2, lined; a bag full of air, so it soon stops swinging */
        { .cols = SLEEVE_COLS, .rows = SLEEVE_ROWS, .held_rows = 1, .fold = 0.4f, .bend = 0.3f,
          .damping_per_s = 2.25f, .drag_per_m = DRAG_PER_M(4 * 0.12f) },
        { STUFF_BIT(STUFF_SHIRT) | LOWER_BODY, 0.04f } }, /* the hakama is under it */
    [KIND_SASH] = {
        { .cols = 1, .rows = SASH_ROWS, .held_rows = 1, .bend = 0.8f, .damping_per_s = 1.5f,
          .drag_per_m = DRAG_PER_M(0.55f) },
        { LOWER_BODY, 0.05f } },
    [KIND_HAKAMA] = { /* silk, with the depth of its pleats */
        { .cols = HAKAMA_COLS, .rows = HAKAMA_ROWS, .closed = true, .held_rows = 1,
          .fold = HAKAMA_FOLD, .bend = 0.85f, .damping_per_s = 2.0f,
          .drag_per_m = DRAG_PER_M(0.20f) },
        { LOWER_BODY, 0.02f } },
    [KIND_SCARF] = { /* light wool */
        { .cols = SCARF_COLS, .rows = SCARF_ROWS, .held_rows = 1, .fold = 0.72f, .bend = 0.6f,
          .damping_per_s = 3.0f, .drag_per_m = DRAG_PER_M(0.24f) },
        { UPPER_BODY | LOWER_BODY | ARMS, 0.058f } },
};
static const struct {
    OutfitKind kind;
    Side side;
} OUTFIT[OUTFIT_COUNT] = {
    [OUTFIT_TAIL] = { KIND_TAIL, SIDE_LEFT },
    [OUTFIT_RIBBON_LEFT] = { KIND_RIBBON, SIDE_LEFT },
    [OUTFIT_RIBBON_RIGHT] = { KIND_RIBBON, SIDE_RIGHT },
    [OUTFIT_SLEEVE_LEFT] = { KIND_SLEEVE, SIDE_LEFT },
    [OUTFIT_SLEEVE_RIGHT] = { KIND_SLEEVE, SIDE_RIGHT },
    [OUTFIT_SASH_LEFT] = { KIND_SASH, SIDE_LEFT },
    [OUTFIT_SASH_RIGHT] = { KIND_SASH, SIDE_RIGHT },
    [OUTFIT_HAKAMA] = { KIND_HAKAMA, SIDE_LEFT },
    [OUTFIT_SCARF_LONG] = { KIND_SCARF, SIDE_LEFT },
    [OUTFIT_SCARF_SHORT] = { KIND_SCARF, SIDE_RIGHT },
};
/* clang-format on */

/* The way each column of the hakama looks, (forward, left): the first forward, then on to the left,
 * 30 degrees each. */
#define COS_30 0.866025404f
static const Vec2 COLUMN_SIDES[HAKAMA_COLS] = {
    { 1, 0 },           { COS_30, 0.5f },  { 0.5f, COS_30 },  { 0, 1 },
    { -0.5f, COS_30 },  { -COS_30, 0.5f }, { -1, 0 },         { -COS_30, -0.5f },
    { -0.5f, -COS_30 }, { 0, -1 },         { 0.5f, -COS_30 }, { COS_30, -0.5f },
};

#define NODES_PER_PIECE_MAX (HAKAMA_COLS * HAKAMA_ROWS)

static void cut_out(const HeroCloth *outfit, Cloth *cloth);
static void put_on(HeroCloth *outfit, const Skeleton *body);
static Vec3 open_place(const HeroCloth *outfit, int32_t part, int32_t col, int32_t row);
static Vec3 seated_place(int32_t col, int32_t row);
static Vec3 hakama_open_place(int32_t col, int32_t row);
static Vec3 held_place(int32_t part, const BodyPose *pose, int32_t col, int32_t row);
static Vec3 sleeve_seam(const BodyPose *pose, int32_t side, int32_t col);
static const BodyRod *tail_root(void);
static void hang_on(HeroCloth *outfit, const BodyPose *pose);
static void move_origin(HeroCloth *outfit, Vec3 pelvis);
static void move_with_body(HeroCloth *outfit, const Skeleton *body, const float *ground_m,
                           float dt_s);
static void hold_to_body(HeroCloth *outfit, const BodyPose *pose);
static void feel_wind(HeroCloth *outfit, const Skeleton *body, const WindField *wind,
                      const float *ground_m);
static void find_eddies(Vec2 *eddies, const HeroCloth *outfit, const WindField *wind);
static void press_pleats(HeroCloth *outfit, const BodyPose *pose, float dt_s);
static void keep_skirt_in_order(HeroCloth *outfit, const BodyPose *pose);
static void keep_pleats_in_order(HeroCloth *outfit, const BodyPose *pose);
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose);
static LimbRound leg_at(const BodyPose *pose, int32_t side, float below_hip_m);
static void keep_above_ground(Cloth *cloth, const float *ground_m);

void hero_cloth_dress(HeroCloth *outfit, const Skeleton *body) {
    memset(outfit, 0, sizeof *outfit);
    put_on(outfit, body);
}

void hero_cloth_dress_seated(HeroCloth *outfit, const Skeleton *body, float floor_m) {
    memset(outfit, 0, sizeof *outfit);
    outfit->is_seated = true;
    outfit->floor_m = floor_m;
    put_on(outfit, body);
}

void hero_cloth_stand_up(HeroCloth *outfit, float share) {
    static Cloth stands;
    if (stands.piece_count == 0) {
        const HeroCloth standing = { .is_seated = false };
        cut_out(&standing, &stands);
    }
    outfit->risen = share < 1 ? lerpf(outfit->risen, 1, share) : 0;
    outfit->is_seated = share < 1;
    Cloth *cloth = &outfit->cloth;
    for (int32_t i = 0; i < cloth->link_count; i++) {
        ClothLink *link = &cloth->links[i];
        link->shortest_m = lerpf(link->shortest_m, stands.links[i].shortest_m, share);
        if (link->longest_m < INFINITY) {
            link->longest_m = lerpf(link->longest_m, stands.links[i].longest_m, share);
        }
    }
    for (int32_t i = 0; i < cloth->node_count; i++) {
        cloth->open_m2[i] = lerpf(cloth->open_m2[i], stands.open_m2[i], share);
        cloth->below_m[i] = lerpf(cloth->below_m[i], stands.below_m[i], share);
    }
}

static void cut_out(const HeroCloth *outfit, Cloth *cloth) {
    for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
        const ClothPiece *piece = &CLOTHS[OUTFIT[part].kind].piece;
        Vec3 open[NODES_PER_PIECE_MAX];
        for (int32_t i = 0; i < piece->cols * piece->rows; i++) {
            open[i] = open_place(outfit, part, i % piece->cols, i / piece->cols);
        }
        cloth_add(cloth, *piece, open);
    }
}

static void put_on(HeroCloth *outfit, const Skeleton *body) {
    cut_out(outfit, &outfit->cloth);
    Skeleton still = *body;
    skeleton_begin_step(&still);
    move_origin(outfit, still.joint[JOINT_PELVIS]);
    const BodyPose pose = body_pose_at(&still, 1);
    hang_on(outfit, &pose);
    for (int32_t i = 0; i < SETTLE_STEPS; i++) {
        move_with_body(outfit, &still, NULL, SIM_DT_S);
    }
    memcpy(outfit->cloth.prev, outfit->cloth.pos, sizeof outfit->cloth.prev);
    memset(outfit->cloth.vel_mps, 0, sizeof outfit->cloth.vel_mps);
}

void hero_cloth_step(HeroCloth *outfit, const Skeleton *body, const WindField *wind,
                     const Terrain *terrain, float dt_s) {
    Cloth *cloth = &outfit->cloth;
    float ground_m[CLOTH_NODES_MAX];
    move_origin(outfit, body->joint[JOINT_PELVIS]);
    for (int32_t i = 0; i < cloth->node_count; i++) {
        ground_m[i] = terrain_height(terrain, outfit->origin.x + cloth->pos[i].x,
                                     outfit->origin.y + cloth->pos[i].y) -
                      outfit->origin.z;
        if (outfit->is_seated) { /* what she sits on is wider than all that hangs from her */
            ground_m[i] = fmaxf(ground_m[i], outfit->floor_m - outfit->origin.z);
        }
    }
    feel_wind(outfit, body, wind, ground_m);
    move_with_body(outfit, body, ground_m, dt_s);
}

uint32_t hero_cloth_hash(const HeroCloth *outfit) {
    return fnv1a_bytes(cloth_hash(&outfit->cloth), &outfit->origin, sizeof outfit->origin);
}

/* The shape of a part spread out: only distances count, so it hangs anywhere. */
static Vec3 open_place(const HeroCloth *outfit, int32_t part, int32_t col, int32_t row) {
    const OutfitKind kind = OUTFIT[part].kind;
    const float down = (float)row / (float)(CLOTHS[kind].piece.rows - 1);
    switch (kind) {
    case KIND_TAIL: {
        const BodyRod *root = tail_root();
        const float band_m = vec3_len(vec3_sub(root->b.at, root->a.at));
        const float below_band_m = TAIL_LENGTH_M / (TAIL_ROWS - 2) * (float)(row - 1);
        return (Vec3){ 0, 0, row == 0 ? band_m : -below_band_m };
    }
    case KIND_SLEEVE: return (Vec3){ SLEEVE_COL_M * (float)col, 0, -SLEEVE_DROP_M * down };
    case KIND_HAKAMA:
        return outfit->is_seated ? seated_place(col, row) : hakama_open_place(col, row);
    case KIND_RIBBON: return (Vec3){ 0, 0, -RIBBON_LENGTH_M * down };
    case KIND_SCARF:
        return (Vec3){ 0, SCARF_WIDE_M * ((float)col - 0.5f),
                       -SCARF_LENGTH_M[OUTFIT[part].side] * down };
    case KIND_SASH: break;
    }
    return (Vec3){ 0, 0, -SASH_LENGTH_M * down };
}

/* Round the pelvis, forward the first column, then counter-clockwise. The pleats are sewn together
 * at the waist: from there the cloth opens at once, and then little by little to the hem. */
static Vec3 hakama_open_place(int32_t col, int32_t row) {
    const Vec2 side = COLUMN_SIDES[col];
    const float down = (float)(row - 1) / (HAKAMA_ROWS - 2);
    const float row_m = HAKAMA_LENGTH_M / (HAKAMA_ROWS - 1);
    const float fwd_m =
        row == 0 ? HAKAMA_WAIST_FWD_M : lerpf(HAKAMA_HIPS_FWD_M, HAKAMA_HEM_FWD_M, down);
    const float left_m =
        row == 0 ? HAKAMA_WAIST_LEFT_M : lerpf(HAKAMA_HIPS_LEFT_M, HAKAMA_HEM_LEFT_M, down);
    return (Vec3){ fwd_m * side.x, left_m * side.y, HAKAMA_TOP_M - row_m * (float)row };
}

static Vec3 seated_place(int32_t col, int32_t row) {
    const bool is_left = col <= HAKAMA_COLS / 2;
    const float *at = SEATED[is_left ? col : HAKAMA_COLS - col][row];
    return (Vec3){ at[0], is_left ? at[1] : -at[1], at[2] };
}

/* where the body holds a node of a held row, in the world */
static Vec3 held_place(int32_t part, const BodyPose *pose, int32_t col, int32_t row) {
    static const BodyPoint KNOT = {
        JOINT_HEAD, JOINT_HEAD, 0, TURNS_WITH_HEAD, { -0.150f, 0.056f, 0.030f }
    };
    static const BodyPoint BOW = {
        JOINT_PELVIS, JOINT_PELVIS, 0, TURNS_WITH_PELVIS, { -0.095f, 0.025f, 0.180f }
    };
    const int32_t side = OUTFIT[part].side;
    switch (OUTFIT[part].kind) {
    case KIND_TAIL: return body_point(pose, row == 0 ? &tail_root()->a : &tail_root()->b, side);
    case KIND_SLEEVE: return body_beside_trunk(pose, sleeve_seam(pose, side, col));
    case KIND_HAKAMA: {
        const BodyPoint waist = { JOINT_PELVIS, JOINT_PELVIS, 0, TURNS_WITH_PELVIS,
                                  hakama_open_place(col, 0) };
        return body_point(pose, &waist, side);
    }
    case KIND_RIBBON: return body_point(pose, &KNOT, side);
    case KIND_SCARF: { /* out of the knot, the short end beside the long one, nearer to her */
        const float aside_m = SCARF_KNOT_WIDE * SCARF_WIDE_M * ((float)col - 0.5f);
        const BodyPoint knot = { JOINT_WAIST,
                                 JOINT_WAIST,
                                 0,
                                 TURNS_WITH_CHEST,
                                 { side == SIDE_LEFT ? -0.114f : -0.100f,
                                   (side == SIDE_LEFT ? -0.050f : -0.092f) + aside_m, 0.256f } };
        return body_point(pose, &knot, SIDE_LEFT);
    }
    case KIND_SASH: break;
    }
    return body_point(pose, &BOW, side);
}

/* from the middle of the upper arm over the elbow to the wrist */
static Vec3 sleeve_seam(const BodyPose *pose, int32_t side, int32_t col) {
    const float along_m = SLEEVE_COL_M * (float)col;
    const Vec3 elbow = pose->joint[JOINT_ELBOW + side];
    const float past_elbow_m = along_m - UPPER_ARM_M / 2;
    if (past_elbow_m < 0) {
        return vec3_lerp(elbow, pose->joint[JOINT_SHOULDER + side], -past_elbow_m / UPPER_ARM_M);
    }
    return vec3_lerp(elbow, pose->joint[JOINT_WRIST + side], past_elbow_m / FOREARM_M);
}

static const BodyRod *tail_root(void) {
    int32_t i = 0;
    while (BODY_RODS[i].stuff != STUFF_TAIL) {
        i++;
        assert(i < BODY_ROD_COUNT);
    }
    return &BODY_RODS[i];
}

/* every column below the place it is held at, turned as the pelvis is */
static void hang_on(HeroCloth *outfit, const BodyPose *pose) {
    Cloth *cloth = &outfit->cloth;
    for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
        const ClothPiece *piece = &cloth->pieces[part];
        const int32_t last_held = piece->held_rows - 1;
        for (int32_t i = 0; i < piece->cols * piece->rows; i++) {
            const int32_t col = i % piece->cols, row = i / piece->cols;
            const int32_t from = row < last_held ? row : last_held;
            const Vec3 below =
                vec3_sub(open_place(outfit, part, col, row), open_place(outfit, part, col, from));
            const Vec3 at = vec3_add(held_place(part, pose, col, from),
                                     body_axes_vector(&pose->axes[TURNS_WITH_PELVIS], below));
            cloth->pos[piece->first + i] = vec3_sub(at, outfit->origin);
        }
    }
    hold_to_body(outfit, pose);
}

/* whole metres, so that the places change by an exact number */
static void move_origin(HeroCloth *outfit, Vec3 pelvis) {
    const Vec3 near = { roundf(pelvis.x), roundf(pelvis.y), roundf(pelvis.z) };
    const Vec3 moved = vec3_sub(outfit->origin, near);
    if (vec3_dot(moved, moved) < 3) { /* a metre each way: not at every half metre she sways over */
        return;
    }
    for (int32_t i = 0; i < outfit->cloth.node_count; i++) {
        outfit->cloth.pos[i] = vec3_add(outfit->cloth.pos[i], moved);
    }
    outfit->origin = near;
}

/* Everything that touches her goes with the skeleton from its last step to this one. */
static void move_with_body(HeroCloth *outfit, const Skeleton *body, const float *ground_m,
                           float dt_s) {
    Cloth *cloth = &outfit->cloth;
    BodySolids solids[2];
    BodyPose pose = body_pose_at(body, 0);
    body_solids_at(&solids[0], &pose, outfit->origin, UPPER_BODY | LOWER_BODY | ARMS);
    cloth_begin_step(cloth);
    pose = body_pose_at(body, 1);
    hold_to_body(outfit, &pose);
    press_pleats(outfit, &pose, dt_s);
    for (int32_t i = 0; i < CLOTH_SUBSTEPS; i++) {
        const BodySolids *was = &solids[i % 2];
        BodySolids *now = &solids[(i + 1) % 2];
        pose = body_pose_at(body, (float)(i + 1) / CLOTH_SUBSTEPS);
        body_solids_at(now, &pose, outfit->origin, UPPER_BODY | LOWER_BODY | ARMS);
        cloth_fall(cloth, i, dt_s);
        cloth_hold_links(cloth);
        keep_skirt_in_order(outfit, &pose);
        for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
            cloth_keep_out(cloth, &cloth->pieces[part], CLOTHS[OUTFIT[part].kind].under, was, now);
        }
        if (ground_m) {
            keep_above_ground(cloth, ground_m);
        }
        cloth_end_substep(cloth, dt_s);
    }
}

static void hold_to_body(HeroCloth *outfit, const BodyPose *pose) {
    for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
        const ClothPiece *piece = &outfit->cloth.pieces[part];
        for (int32_t i = 0; i < piece->cols * piece->held_rows; i++) {
            outfit->cloth.held_to[piece->first + i] =
                vec3_sub(held_place(part, pose, i % piece->cols, i / piece->cols), outfit->origin);
        }
    }
}

static void feel_wind(HeroCloth *outfit, const Skeleton *body, const WindField *wind,
                      const float *ground_m) {
    Cloth *cloth = &outfit->cloth;
    const Vec3 pelvis = body->joint[JOINT_PELVIS];
    const Vec2 open_wind = wind_at_ref(wind, pelvis.x, pelvis.y);
    Vec2 eddies[CLOTH_NODES_MAX];
    find_eddies(eddies, outfit, wind);
    for (int32_t i = 0; i < cloth->node_count; i++) {
        const float share =
            wind_height_factor(cloth->pos[i].z - ground_m[i], WIND_ROUGHNESS_SHORT_GRASS_M);
        const Vec2 mean = vec2_scale(open_wind, share);
        const Vec2 eddy = vec2_scale(eddies[i], EDDY_SPREAD * vec2_len(mean));
        const Vec2 at = { outfit->origin.x + cloth->pos[i].x, outfit->origin.y + cloth->pos[i].y };
        const bool is_ribbon = i >= cloth->pieces[OUTFIT_RIBBON_LEFT].first &&
                               i < cloth->pieces[OUTFIT_SLEEVE_LEFT].first;
        /* of the arm that catches: thrown open, one would look into it */
        const bool is_sleeve = i >= cloth->pieces[OUTFIT_SLEEVE_LEFT].first &&
                               i < cloth->pieces[OUTFIT_SASH_LEFT].first;
        const float gives = is_ribbon   ? 0.2f
                            : is_sleeve ? lerpf(1, 0.35f, hero_cloth_seated(outfit))
                                        : 1;
        /* it lies against her head: a gust from the front would stand it up like horns */
        const Vec2 shock = outfit->shock.is_on ? vec2_scale(shock_wind(&outfit->shock, at), gives)
                                               : (Vec2){ 0, 0 };
        cloth->air_mps[i] = (Vec3){ mean.x + eddy.x + shock.x, mean.y + eddy.y + shock.y, 0 };
    }
    /* she falls into the air under the hem */
    const float falls_mps = (body->prev[JOINT_PELVIS].z - pelvis.z) * SIM_HZ;
    cloth->caught_mps[OUTFIT_HAKAMA] = fmaxf(falls_mps, 0);
}

/* Both parts of a pattern that drifts with the air and turns over with the height, spread 1.
 * PERF: a loop each, so that gcc vectorises the noise: 2.4 us instead of 3.4. */
static void find_eddies(Vec2 *eddies, const HeroCloth *outfit, const WindField *wind) {
    const float from_x = (float)((double)outfit->origin.x - wind->drift_x_m) / EDDY_M;
    const float from_y = (float)((double)outfit->origin.y - wind->drift_y_m) / EDDY_M;
    const int32_t count = outfit->cloth.node_count;
    float x[CLOTH_NODES_MAX], y[CLOTH_NODES_MAX];
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = outfit->cloth.pos[i];
        x[i] = from_x + at.x / EDDY_M;
        y[i] = from_y + (at.y + outfit->origin.z + at.z) / EDDY_M;
    }
    for (int32_t i = 0; i < count; i++) {
        eddies[i].x = (noise2(x[i], y[i], EDDY_SEED) - 0.5f) / NOISE_SPREAD;
    }
    for (int32_t i = 0; i < count; i++) {
        eddies[i].y = (noise2(x[i], y[i], EDDY_SEED + 1) - 0.5f) / NOISE_SPREAD;
    }
}

/* Pleats are pressed: the cloth goes back into them by itself, to the same A round her every time
 * she stands. The pull is weak, a third of its weight 15 cm off: a stride or a wind does not feel
 * it. */
static void press_pleats(HeroCloth *outfit, const BodyPose *pose, float dt_s) {
    Cloth *cloth = &outfit->cloth;
    const int32_t first = cloth->pieces[OUTFIT_HAKAMA].first;
    const BodyAxes *axes = &pose->axes[TURNS_WITH_PELVIS];
    const Vec3 pelvis = vec3_sub(pose->joint[JOINT_PELVIS], outfit->origin);
    const float seated = hero_cloth_seated(outfit);
    const float spring_per_s2 = lerpf(PLEAT_SPRING_PER_S2, SEATED_SPRING_PER_S2, seated);
    for (int32_t i = HAKAMA_COLS; i < HAKAMA_COLS * HAKAMA_ROWS; i++) {
        const int32_t row = i / HAKAMA_COLS;
        const float down = (float)(row - 1) / (HAKAMA_ROWS - 2);
        const Vec2 side = COLUMN_SIDES[i % HAKAMA_COLS];
        const Vec3 a_shape = { side.x * lerpf(PRESSED_HIPS_FWD_M, PRESSED_HEM_FWD_M, down),
                               side.y * lerpf(PRESSED_HIPS_LEFT_M, PRESSED_HEM_LEFT_M, down),
                               HAKAMA_TOP_M - PRESSED_ROW_M * (float)row };
        const Vec3 pressed =
            seated > 0 ? vec3_lerp(a_shape, seated_place(i % HAKAMA_COLS, row), seated) : a_shape;
        const Vec3 place = vec3_add(pelvis, body_axes_vector(axes, pressed));
        const Vec3 off = vec3_sub(place, cloth->pos[first + i]);
        cloth->vel_mps[first + i] =
            vec3_add(cloth->vel_mps[first + i], vec3_scale(off, spring_per_s2 * dt_s));
    }
}

/* The two rules for one who stands; while she gets up they take hold little by little. */
static void keep_skirt_in_order(HeroCloth *outfit, const BodyPose *pose) {
    const float seated = hero_cloth_seated(outfit);
    if (seated >= 1) {
        return;
    }
    const float share = powf(1 - seated, RULES_LATE);
    Vec3 was[HAKAMA_COLS * HAKAMA_ROWS];
    Vec3 *skirt = &outfit->cloth.pos[outfit->cloth.pieces[OUTFIT_HAKAMA].first];
    memcpy(was, skirt, sizeof was);
    keep_pleats_in_order(outfit, pose);
    keep_legs_inside(outfit, pose); /* the links have pulled the hakama over them */
    for (int32_t i = 0; i < HAKAMA_COLS * HAKAMA_ROWS && seated > 0; i++) {
        skirt[i] = vec3_lerp(was[i], skirt[i], share);
    }
}

/* Cloth does not go through cloth: no column of the hakama gets past the next one round her. Where
 * one did, it hung from the wrong side of its neighbour for as long as she stood. */
static void keep_pleats_in_order(HeroCloth *outfit, const BodyPose *pose) {
    Cloth *cloth = &outfit->cloth;
    const int32_t first = cloth->pieces[OUTFIT_HAKAMA].first;
    const BodyAxes *axes = &pose->axes[TURNS_WITH_PELVIS];
    for (int32_t i = HAKAMA_COLS; i < HAKAMA_COLS * HAKAMA_ROWS; i++) {
        const int32_t col = i % HAKAMA_COLS, next = (col + 1) % HAKAMA_COLS;
        const Vec2 on = vec2_norm(vec2_sub(COLUMN_SIDES[next], COLUMN_SIDES[col]));
        const Vec3 way = body_axes_vector(axes, (Vec3){ on.x, on.y, 0 });
        Vec3 *here = &cloth->pos[first + i], *there = &cloth->pos[first + i - col + next];
        const float past_m = -vec3_dot(vec3_sub(*there, *here), way);
        if (past_m > 0) {
            *here = vec3_sub(*here, vec3_scale(way, past_m / 2));
            *there = vec3_add(*there, vec3_scale(way, past_m / 2));
        }
    }
}

/* A row stays round the places on her legs that it reaches when she stands: every column outside
 * both legs, as the hull of the two. So no leg can step out of it and it never gets into a
 * tangle. */
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose) {
    const ClothPiece *hakama = &outfit->cloth.pieces[OUTFIT_HAKAMA];
    for (int32_t row = 1; row < HAKAMA_ROWS; row++) {
        const float below_hip_m = HAKAMA_LENGTH_M * (float)row / (HAKAMA_ROWS - 1) - HAKAMA_TOP_M;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            LimbRound leg = leg_at(pose, side, below_hip_m);
            leg.middle = vec3_sub(leg.middle, outfit->origin);
            cloth_keep_round(&outfit->cloth, hakama, row, leg);
        }
    }
}

static LimbRound leg_at(const BodyPose *pose, int32_t side, float below_hip_m) {
    const Vec3 hip = pose->joint[JOINT_HIP + side], knee = pose->joint[JOINT_KNEE + side];
    const Vec3 ankle = pose->joint[JOINT_ANKLE + side];
    const float below_knee_m = below_hip_m - THIGH_M;
    LimbRound leg = { .sides = COLUMN_SIDES,
                      .radius_m =
                          lerpf(HAKAMA_OFF_HIP_M, HAKAMA_OFF_ANKLE_M, below_hip_m / LEG_M) };
    Vec3 up;
    if (below_knee_m < 0) {
        leg.middle = vec3_lerp(hip, knee, below_hip_m / THIGH_M);
        up = vec3_norm(vec3_sub(hip, knee));
    } else {
        leg.middle = vec3_lerp(knee, ankle, below_knee_m / SHANK_M);
        up = vec3_norm(vec3_sub(knee, ankle));
    }
    const Vec3 left = pose->axes[TURNS_WITH_PELVIS].left;
    leg.left = vec3_norm(vec3_sub(left, vec3_scale(up, vec3_dot(left, up))));
    leg.fwd = vec3_cross(leg.left, up);
    return leg;
}

static void keep_above_ground(Cloth *cloth, const float *ground_m) {
    for (int32_t i = 0; i < cloth->node_count; i++) {
        if (cloth->lightness[i] > 0 && cloth->pos[i].z < ground_m[i]) {
            Vec3 on_ground = cloth->pos[i];
            on_ground.z = ground_m[i];
            cloth_push_out(cloth, i, on_ground, (Vec3){ 0 });
        }
    }
}
