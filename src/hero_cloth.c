#include "hero_cloth.h"

#include <assert.h>
#include <string.h>

#include "clock.h"
#include "cloth_body.h"
#include "fnv.h"
#include "hakama_cloth.h"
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

#define TAIL_OVER_BAND_M 0.06f /* there the brim of her hat is */
#define TAIL_ROWS 9            /* the first is held at the head, the second where the band ends */
#define RIBBON_ROWS 4
#define SLEEVE_COLS 4
#define SLEEVE_ROWS 3
#define SLEEVE_COL_M ((UPPER_ARM_M / 2 + FOREARM_M) / (SLEEVE_COLS - 1))
#define SASH_ROWS 4
#define SCARF_COLS 2
#define SCARF_ROWS 9
#define SCARF_WIDE_M 0.105f /* spread out; it is gathered in the knot */
#define SCARF_KNOT_WIDE 0.40f
#define SCARF_KG_M2 2.4f /* its folds shelter each other: at a walk it hangs, a run lifts it */
static const float SCARF_LENGTH_M[2] = { 0.90f, 0.70f }; /* the long end and the short one */

#define SETTLE_STEPS 40

/* The wind field ends at gusts of 5 m; what makes a ribbon flutter are eddies of its own size. */
#define EDDY_M 0.5f
#define EDDY_SPREAD 0.25f /* of the wind at the node */
#define GUST_M 3.0f       /* and what makes a skirt or a scarf swing are gusts of a body's size */
#define GUST_SPREAD 0.22f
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
        { .cols = 1, .rows = TAIL_ROWS, .held_rows = 2, .bend = 0.9f, .damping_per_s = 1.3f,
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
          .fold = HAKAMA_FOLD, .bend = 0.6f, .damping_per_s = 2.0f,
          .drag_per_m = DRAG_PER_M(0.24f) },
        { LOWER_BODY, 0.02f } },
    [KIND_SCARF] = { /* wool, laid double */
        { .cols = SCARF_COLS, .rows = SCARF_ROWS, .held_rows = 1, .fold = 0.72f, .bend = 0.6f,
          .damping_per_s = 1.5f, .drag_per_m = DRAG_PER_M(SCARF_KG_M2) },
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

#define NODES_PER_PIECE_MAX (HAKAMA_COLS * HAKAMA_ROWS)

static void cut_out(const HeroCloth *outfit, Cloth *cloth);
static void go_over(Cloth *cloth, const Cloth *to, float share);
static void put_on(HeroCloth *outfit, const Skeleton *body);
static Vec3 open_place(const HeroCloth *outfit, int32_t part, int32_t col, int32_t row);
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
static void keep_scarf_low(Cloth *cloth);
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
        cut_out(&(HeroCloth){ .is_seated = false }, &stands);
    }
    outfit->risen = share < 1 ? lerpf(outfit->risen, 1, share) : 0;
    outfit->is_seated = share < 1;
    go_over(&outfit->cloth, &stands, share);
}

void hero_cloth_sit_down(HeroCloth *outfit, float share, float floor_m) {
    static Cloth seated;
    if (seated.piece_count == 0) {
        cut_out(&(HeroCloth){ .is_seated = true }, &seated);
    }
    outfit->risen = lerpf(outfit->is_seated ? outfit->risen : 1, 0, share);
    outfit->is_seated = true;
    outfit->floor_m = floor_m;
    go_over(&outfit->cloth, &seated, share);
}

/* its links and its cut, a share of the way to those of another one */
static void go_over(Cloth *cloth, const Cloth *to, float share) {
    for (int32_t i = 0; i < cloth->link_count; i++) {
        ClothLink *link = &cloth->links[i];
        link->shortest_m = lerpf(link->shortest_m, to->links[i].shortest_m, share);
        if (link->longest_m < INFINITY) {
            link->longest_m = lerpf(link->longest_m, to->links[i].longest_m, share);
        }
    }
    for (int32_t i = 0; i < cloth->node_count; i++) {
        cloth->open_m2[i] = lerpf(cloth->open_m2[i], to->open_m2[i], share);
        cloth->below_m[i] = lerpf(cloth->below_m[i], to->below_m[i], share);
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
                      outfit->origin.z - outfit->bed_lower_m;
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
        return outfit->is_seated ? hakama_cloth_seated_place(col, row)
                                 : hakama_cloth_open_place(col, row);
    case KIND_RIBBON: return (Vec3){ 0, 0, -RIBBON_LENGTH_M * down };
    case KIND_SCARF:
        return (Vec3){ 0, SCARF_WIDE_M * ((float)col - 0.5f),
                       -SCARF_LENGTH_M[OUTFIT[part].side] * down };
    case KIND_SASH: break;
    }
    return (Vec3){ 0, 0, -SASH_LENGTH_M * down };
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
                                  hakama_cloth_open_place(col, 0) };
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

/* The brim of her hat is over it: as she comes down it flies up no higher. */
static void keep_tail_under_hat(HeroCloth *outfit, const BodyPose *pose) {
    Vec3 *tail = &outfit->cloth.pos[outfit->cloth.pieces[OUTFIT_TAIL].first];
    const Vec3 up = pose->axes[TURNS_WITH_HEAD].up;
    for (int32_t i = 2; i < TAIL_ROWS; i++) {
        const float over_m = vec3_dot(vec3_sub(tail[i], tail[1]), up);
        tail[i] = vec3_sub(tail[i], vec3_scale(up, fmaxf(over_m - TAIL_OVER_BAND_M, 0)));
    }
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
    hakama_cloth_press_pleats(outfit, &pose, dt_s);
    for (int32_t i = 0; i < CLOTH_SUBSTEPS; i++) {
        const BodySolids *was = &solids[i % 2];
        BodySolids *now = &solids[(i + 1) % 2];
        pose = body_pose_at(body, (float)(i + 1) / CLOTH_SUBSTEPS);
        body_solids_at(now, &pose, outfit->origin, UPPER_BODY | LOWER_BODY | ARMS);
        cloth_fall(cloth, i, dt_s);
        cloth_hold_links(cloth);
        hakama_cloth_keep_in_order(outfit, &pose);
        for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
            cloth_keep_out(cloth, &cloth->pieces[part], CLOTHS[OUTFIT[part].kind].under, was, now);
        }
        if (outfit->tail_low) {
            keep_tail_under_hat(outfit, &pose);
        }
        keep_scarf_low(cloth);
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
    const Vec3 rides_mps = vec3_scale(vec3_sub(pelvis, body->prev[JOINT_PELVIS]), SIM_HZ * outfit->astride);
    Vec2 eddies[CLOTH_NODES_MAX];
    find_eddies(eddies, outfit, wind);
    for (int32_t i = 0; i < cloth->node_count; i++) {
        const float share =
            wind_height_factor(cloth->pos[i].z - ground_m[i], WIND_ROUGHNESS_SHORT_GRASS_M);
        const Vec2 mean = vec2_scale(open_wind, share);
        /* on the horse she runs through the air so fast that it is torn round her */
        const float past_mps = vec2_len(vec2_sub(mean, (Vec2){ rides_mps.x, rides_mps.y }));
        const Vec2 eddy = vec2_scale(eddies[i], past_mps);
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
        eddies[i].x = (noise2(x[i], y[i], EDDY_SEED) - 0.5f) * (EDDY_SPREAD / NOISE_SPREAD);
    }
    for (int32_t i = 0; i < count; i++) {
        eddies[i].y = (noise2(x[i], y[i], EDDY_SEED + 1) - 0.5f) * (EDDY_SPREAD / NOISE_SPREAD);
    }
    /* not her sleeves: a gust drew them off her forearms */
    const int32_t below = outfit->cloth.pieces[OUTFIT_SASH_LEFT].first;
    const float larger = EDDY_M / GUST_M;
    for (int32_t i = below; i < count; i++) {
        eddies[i].x += (noise2(x[i] * larger, y[i] * larger, EDDY_SEED + 2) - 0.5f) *
                       (GUST_SPREAD / NOISE_SPREAD);
    }
    for (int32_t i = below; i < count; i++) {
        eddies[i].y += (noise2(x[i] * larger, y[i] * larger, EDDY_SEED + 3) - 0.5f) *
                       (GUST_SPREAD / NOISE_SPREAD);
    }
}

/* The ends of the scarf never rise over their knot, or from the camera they stand on her head. */
static void keep_scarf_low(Cloth *cloth) {
    for (int32_t part = OUTFIT_SCARF_LONG; part <= OUTFIT_SCARF_SHORT; part++) {
        const ClothPiece *piece = &cloth->pieces[part];
        const float knot_m = cloth->pos[piece->first].z;
        for (int32_t i = piece->first + piece->cols; i < piece->first + piece->cols * piece->rows;
             i++) {
            cloth->pos[i].z = fminf(cloth->pos[i].z, knot_m);
        }
    }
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
