#include "hanging.h"

#include <assert.h>
#include <math.h>
#include <string.h>

#include "clock.h"
#include "cloth_body.h"
#include "hanging_burn.h"
#include "hanging_cut.h"
#include "hero_hat.h"
#include "noise.h"
#include "physics_constants.h"

/* The air between houses. Over such ground the wind near the ground is not only slower: it comes
 * and goes by 1 / ln(z / z0), a third and more of itself, and turns. The wind field ends at gusts
 * of 5 m and has a sixth, so the rest is added here: two patterns that drift with the air. */
#define YARD_ROUGHNESS_M 0.1f
#define YARD_GUST_M 9.0f
#define YARD_GUST_SPREAD 0.38f
#define YARD_PUFF_M 3.2f
#define YARD_PUFF_SPREAD 0.20f
#define YARD_TURN_RAD 0.30f
#define YARD_TURNS_BELOW_MPS 3.5f /* light air wanders so, a strong wind keeps its way */
#define NOISE_SPREAD 0.164f /* of noise2, sqrt(0.0268) */
#define GUST_SEED 0x67757374u
#define EDDY_SEED 0x68616e67u

/* 1/2 rho Cd / (kg of cloth per m^2) */
#define DRAG_PER_M(kg_per_m2) (0.5f * AIR_DENSITY_KGM3 * CLOTH_DRAG_COEFFICIENT / (kg_per_m2))
#define STREAMING_COEFFICIENT 0.15f /* a flag along the wind is pulled so much (Hoerner 1965) */
#define STREAMS_PER_M(kg_per_m2) (0.5f * AIR_DENSITY_KGM3 * STREAMING_COEFFICIENT / (kg_per_m2))
#define COTTON_KGM2 0.38f /* of door curtains: as heavy as sailcloth, dyed many times */
#define BANNER_KGM2 0.17f
#define ROBE_KGM2 0.22f /* summer cotton, front and back lie on each other */
#define TOWEL_KGM2 0.11f
#define SAIL_KGM2 0.45f
#define PAPER_KGM2 0.16f /* two layers of mulberry paper */

#define TOP_UNDER_ROD_M 0.03f
#define GATHERED \
    0.96f /* a breadth hangs from a little less rod than it is wide: it never lies flat */

/* A pole of bamboo, 6 cm across and hollow: how stiff its end is and how fast it swings. E of dry
 * culms 15 GPa; the mass that swings is a quarter of the pole's and the cloth's. */
#define POLE_EI_NM2 5600.0f
#define POLE_SWINGS_KG 1.5f
#define POLE_DAMPING 0.07f          /* of the critical */
#define BAR_UNDER_TOP_M 0.12f
#define BAR_HEAVIER 5.0f /* the nodes on the bar carry its wood */

/* A rope of straw, 9 cm thick, 1.4 kg/m: it swings about the line of its ends. */
#define ROPE_THICK_M 0.09f
#define ROPE_KG_PER_M 1.4f
#define ROPE_DAMPING 0.10f

#define HOLDS_WATER 1.4f /* soaked cotton, as a share of its own mass */
#define ON_FLOOR_M 0.02f
/* The grass under fallen cloth is pressed together, here more and there less: that also gives the
 * heap its creases, for cloth does not meet cloth. */
#define PRESSED_GRASS_M 0.09f
#define CREASE_M 0.17f
#define GRASS_SEED 0x68656170u

#define HER_REACH_M 2.4f     /* from the middle of a rod: farther off she touches nothing of it */
#define HER_CLOTHES_M 0.045f /* her sleeves and robe lie between */
#define HER_PARTS                                                                  \
    (STUFF_BIT(STUFF_HAIR) | STUFF_BIT(STUFF_SKIN) | STUFF_BIT(STUFF_SHIRT) |      \
     STUFF_BIT(STUFF_SLEEVE) | STUFF_BIT(STUFF_LEGGINGS) | STUFF_BIT(STUFF_SASH) | \
     STUFF_BIT(STUFF_SHEATH))
#define STICK_M 0.03f /* thicker than it is: it is not to slip between two nodes */
#define HAT_TOP_M 0.03f

typedef struct { /* one piece of cloth as it is cut */
    float middle_m, wide_m, long_m;
    int32_t cols, rows;
    float kg_per_m2, fold, bend, damping_per_s;
} Cut;
typedef struct {
    const Cut *cuts;
    int32_t count;
    float eddy_m, eddy_spread; /* the eddies that ripple it: how large, what share of the wind */
} Sewn;

/* clang-format off */
static const Cut CURTAIN[] = {
    { -0.66f, 0.43f, 1.12f, 5, 8, COTTON_KGM2, 0.75f, 0.90f, 0.9f },
    { -0.22f, 0.43f, 1.12f, 5, 8, COTTON_KGM2, 0.75f, 0.90f, 0.9f },
    { 0.22f, 0.43f, 1.12f, 5, 8, COTTON_KGM2, 0.75f, 0.90f, 0.9f },
    { 0.66f, 0.43f, 1.12f, 5, 8, COTTON_KGM2, 0.75f, 0.90f, 0.9f },
};
/* its columns run down the pole and its rows away from it: the first row is held by the pole */
static const Cut BANNER[] = { { 0.31f, 0.62f, 3.0f, 15, 6, BANNER_KGM2, 0.85f, 0.70f, 0.5f } };
static const Cut WASHING[] = {
    { -1.12f, 0.46f, 0.52f, 4, 4, ROBE_KGM2, 0.70f, 0.80f, 0.9f },
    { -0.56f, 0.64f, 1.26f, 5, 8, ROBE_KGM2, 0.70f, 0.80f, 0.9f },
    { 0.00f, 0.46f, 0.52f, 4, 4, ROBE_KGM2, 0.70f, 0.80f, 0.9f },
    { 0.64f, 0.34f, 0.88f, 3, 7, TOWEL_KGM2, 0.70f, 0.70f, 0.8f },
    { 1.10f, 0.34f, 0.66f, 3, 6, TOWEL_KGM2, 0.70f, 0.70f, 0.8f },
};
static const Cut PAPERS[] = {
    { -0.99f, 0.13f, 0.44f, 2, 5, PAPER_KGM2, 0.95f, 0.92f, 1.5f },
    { -0.33f, 0.13f, 0.44f, 2, 5, PAPER_KGM2, 0.95f, 0.92f, 1.5f },
    { 0.33f, 0.13f, 0.44f, 2, 5, PAPER_KGM2, 0.95f, 0.92f, 1.5f },
    { 0.99f, 0.13f, 0.44f, 2, 5, PAPER_KGM2, 0.95f, 0.92f, 1.5f },
};
static const Cut TENT[] = {
    { -1.20f, 1.18f, 1.70f, 7, 7, SAIL_KGM2, 0.85f, 0.90f, 0.9f },
    { 0.00f, 1.18f, 1.70f, 7, 7, SAIL_KGM2, 0.85f, 0.90f, 0.9f },
    { 1.20f, 1.18f, 1.70f, 7, 7, SAIL_KGM2, 0.85f, 0.90f, 0.9f },
};
static const Sewn SEWN[HANGING_KINDS] = {
    [HANGING_CURTAIN] = { CURTAIN, 4, 0.9f, 0.22f },
    [HANGING_BANNER] = { BANNER, 1, 0.8f, 0.27f },
    [HANGING_WASHING] = { WASHING, 5, 0.8f, 0.28f },
    [HANGING_TENT] = { TENT, 3, 1.3f, 0.25f },
    [HANGING_ROPE] = { PAPERS, 4, 0.5f, 0.35f },
};
/* clang-format on */

static Vec3 straight_place(const HungCloth *hung, const HungPart *part, Vec2 share);
static Vec3 held_place(const HungCloth *hung, const HungPart *part, Vec2 share);
static Vec2 yard_wind(const Hanging *what, const HangingAir *air);
static void feel_wind(HungCloth *hung, const HangingAir *air);
static Vec2 pull_of(const HungCloth *hung);
static void bend_pole(HungCloth *hung, float dt_s);
static void swing_rope(HungCloth *hung, float dt_s);
static void turn_bar(HungCloth *hung);
static void solids_of_her(BodySolids *out, const HangingAir *air, Vec3 origin, float way);
static bool is_near(const HungCloth *hung, const Skeleton *body);
static float lies_at(const HungCloth *hung, const Terrain *land, Vec3 node);
static void lie_on_floor(HungCloth *hung, const Terrain *land);

static Vec3 along_rod(const Hanging *what) {
    return (Vec3){ cosf(what->turn_rad), sinf(what->turn_rad), 0 };
}

int32_t hanging_feet(const Hanging *what, Vec2 out[2]) {
    const Vec2 middle = { what->at.x, what->at.y };
    if (what->kind == HANGING_BANNER) {
        out[0] = middle;
        return 1;
    }
    if (what->tall_m <= 0) {
        return 0;
    }
    const Vec3 along = vec3_scale(along_rod(what), HANGING_POSTS_AT * what->half_m);
    out[0] = vec2_sub(middle, (Vec2){ along.x, along.y });
    out[1] = vec2_add(middle, (Vec2){ along.x, along.y });
    return 2;
}

static const Cut *breadth_of(const HungCloth *hung, const HungPart *part) {
    return &SEWN[hung->what.kind].cuts[part->breadth];
}

/* across and down the piece */
static Vec2 share_of(const HungCloth *hung, const ClothPiece *piece, int32_t node) {
    const float col = (float)(node % piece->cols) / (float)(piece->cols - 1);
    const float row = (float)(node / piece->cols) / (float)(piece->rows - 1);
    return hanging_lies_on_side(hung) ? (Vec2){ row, col } : (Vec2){ col, row };
}

static Vec2 place_on(const HungCloth *hung, const HungPart *part, Vec2 share) {
    const Cut *cut = breadth_of(hung, part);
    const int32_t threads = hanging_lies_on_side(hung) ? cut->rows : cut->cols;
    const float at = share.x * (float)(threads - 1);
    const int32_t left = at < (float)(threads - 2) ? (int32_t)at : threads - 2;
    const float t = at - (float)left;
    const float from = lerpf(part->from[left], part->from[left + 1], t);
    const float to = lerpf(part->to[left], part->to[left + 1], t);
    return (Vec2){ cut->middle_m + cut->wide_m * (share.x - 0.5f),
                   cut->long_m * lerpf(from, to, share.y) };
}
Vec2 hanging_cloth_place(const HungCloth *hung, int32_t piece, Vec2 share) {
    return place_on(hung, &hung->parts[piece], share);
}
Breadth hanging_breadth(const HungCloth *hung, int32_t piece) {
    const Cut *cut = breadth_of(hung, &hung->parts[piece]);
    return (Breadth){ { cut->middle_m - 0.5f * cut->wide_m, 0 }, { cut->wide_m, cut->long_m } };
}
int32_t hanging_nodes_whole(const HungCloth *hung, int32_t piece) {
    const Cut *cut = breadth_of(hung, &hung->parts[piece]);
    return hanging_lies_on_side(hung) ? cut->cols : cut->rows;
}

void hanging_wake(HungCloth *hung, const Hanging *what, const HangingAir *air, int32_t steps) {
    memset(hung, 0, sizeof *hung);
    hung->what = *what;
    hung->origin = (Vec3){ roundf(what->at.x), roundf(what->at.y), roundf(what->at.z) };
    for (int32_t i = 0; i < SEWN[what->kind].count; i++) {
        HungPart whole = { .breadth = i };
        for (int32_t k = 0; k < HANGING_THREADS_MAX; k++) {
            whole.to[k] = 1;
            whole.cut_at[k] = -1;
        }
        const Cut *cut = breadth_of(hung, &whole);
        hanging_add_part(hung, &whole, hanging_lies_on_side(hung) ? cut->cols : cut->rows);
    }
    HangingAir alone = *air;
    alone.body = NULL;
    alone.cut = NULL;
    alone.flames = NULL;
    alone.burning_count = 0;
    for (int32_t i = 0; i < steps; i++) {
        hanging_step(hung, &alone, SIM_DT_S);
    }
}

void hanging_add_part(HungCloth *hung, const HungPart *part, int32_t along) {
    const Cut *cut = breadth_of(hung, part);
    const bool is_side = hanging_lies_on_side(hung), is_top = part->from[0] <= 0;
    const ClothPiece piece = { .cols = is_side ? along : cut->cols,
                               .rows = is_side ? cut->rows : along,
                               .held_rows = is_top ? 1 : 0, /* what is cut off falls */
                               .fold = cut->fold,
                               .bend = cut->bend,
                               .drag_per_m = DRAG_PER_M(cut->kg_per_m2),
                               .streams_per_m = is_side ? STREAMS_PER_M(cut->kg_per_m2) : 0,
                               .damping_per_s = cut->damping_per_s };
    Vec3 open[CLOTH_NODES_MAX];
    for (int32_t n = 0; n < piece.cols * piece.rows; n++) {
        open[n] = straight_place(hung, part, share_of(hung, &piece, n));
    }
    const int32_t first = hung->cloth.node_count;
    hung->parts[hung->cloth.piece_count] = *part;
    cloth_add(&hung->cloth, piece, open);
    for (int32_t row = 1; row < piece.rows && is_side && is_top; row++) {
        hung->cloth.lightness[first + row * piece.cols] /= BAR_HEAVIER;
    }
}

/* spread out, in still air; only its lengths are used later on */
static Vec3 straight_place(const HungCloth *hung, const HungPart *part, Vec2 share) {
    const Vec2 at = place_on(hung, part, share);
    const Vec3 held = held_place(hung, part, share);
    if (hanging_lies_on_side(hung)) {
        return vec3_add(held, vec3_scale(along_rod(&hung->what), at.x));
    }
    const Vec3 left = held_place(hung, part, (Vec2){ 0, 0 });
    const float gather = hung->what.kind == HANGING_ROPE ? 1 : GATHERED;
    const Vec3 out = vec3_scale(vec3_sub(held, left), 1 / gather);
    return vec3_add(vec3_add(left, out), (Vec3){ 0, 0, -at.y });
}

/* where the rod, the pole or the rope holds the cloth now */
static Vec3 held_place(const HungCloth *hung, const HungPart *part, Vec2 share) {
    const Hanging *what = &hung->what;
    const Vec2 at = place_on(hung, part, share);
    const Cut *cut = breadth_of(hung, part);
    if (hanging_lies_on_side(hung)) {
        return hanging_pole_at(hung, (what->tall_m - BAR_UNDER_TOP_M - at.y) / what->tall_m, 1);
    }
    if (what->kind == HANGING_ROPE) {
        const Vec3 rope = hanging_rope_at(hung, 0.5f + 0.5f * cut->middle_m / what->half_m, 1);
        const Vec3 aside = vec3_scale(along_rod(what), at.x - cut->middle_m);
        return vec3_add(vec3_add(rope, aside), (Vec3){ 0, 0, -0.5f * ROPE_THICK_M });
    }
    const float x = cut->middle_m + GATHERED * (at.x - cut->middle_m);
    Vec3 on_rod = vec3_add(vec3_sub(what->at, hung->origin), vec3_scale(along_rod(what), x));
    on_rod.z -= TOP_UNDER_ROD_M;
    return on_rod;
}

/* a beam held at its foot and pulled near its end */
Vec3 hanging_pole_at(const HungCloth *hung, float share, float alpha) {
    const Vec2 tip = vec2_lerp(hung->tip_prev_m, hung->tip_m, alpha);
    const float bends = 0.5f * share * share * (3 - share);
    Vec3 at = vec3_sub(hung->what.at, hung->origin);
    at.x += tip.x * bends;
    at.y += tip.y * bends;
    at.z += hung->what.tall_m * share;
    return at;
}

Vec3 hanging_rope_at(const HungCloth *hung, float share, float alpha) {
    const Hanging *what = &hung->what;
    const Vec3 along = along_rod(what), aside = { -along.y, along.x, 0 };
    const float x = 2 * share - 1, sags_m = HANGING_ROPE_SAG_M * (1 - x * x);
    const float swing = lerpf(hung->swing_prev_rad, hung->swing_rad, alpha);
    Vec3 at = vec3_add(vec3_sub(what->at, hung->origin), vec3_scale(along, x * what->half_m));
    at = vec3_add(at, vec3_scale(aside, sags_m * sinf(swing)));
    at.z -= sags_m * cosf(swing);
    return at;
}

void hanging_step(HungCloth *hung, const HangingAir *air, float dt_s) {
    Cloth *cloth = &hung->cloth;
    const bool touches = air->body && is_near(hung, air->body);
    const bool is_banner = hanging_lies_on_side(hung);
    BodySolids solids[2];
    if (touches) {
        solids_of_her(&solids[0], air, hung->origin, 0);
    }
    hanging_cut(hung, air->cut);
    hung->wet = air->wet * hung->what.open;
    hanging_burn(hung, air);
    cloth->soaked = HOLDS_WATER * hung->wet;
    cloth_begin_step(cloth);
    feel_wind(hung, air);
    hung->tip_prev_m = hung->tip_m;
    hung->swing_prev_rad = hung->swing_rad;
    if (is_banner) {
        bend_pole(hung, dt_s);
    } else if (hung->what.kind == HANGING_ROPE) {
        swing_rope(hung, dt_s);
    }
    for (int32_t i = 0; i < cloth->piece_count; i++) {
        const ClothPiece *piece = &cloth->pieces[i];
        for (int32_t node = 0; node < piece->held_rows * piece->cols; node++) {
            cloth->held_to[piece->first + node] =
                held_place(hung, &hung->parts[i], share_of(hung, piece, node));
        }
    }
    for (int32_t i = 0; i < CLOTH_SUBSTEPS; i++) {
        const float way = (float)(i + 1) / CLOTH_SUBSTEPS;
        cloth_fall(cloth, i, dt_s);
        cloth_hold_links(cloth);
        if (is_banner) {
            turn_bar(hung);
        }
        if (touches) {
            BodySolids *now = &solids[(i + 1) % 2];
            solids_of_her(now, air, hung->origin, way);
            for (int32_t k = 0; k < cloth->piece_count; k++) {
                cloth_keep_out(cloth, &cloth->pieces[k], (ClothUnder){ HER_PARTS, HER_CLOTHES_M },
                               &solids[i % 2], now);
            }
        }
        lie_on_floor(hung, air->land);
        cloth_end_substep(cloth, dt_s);
    }
}

static void solids_of_her(BodySolids *out, const HangingAir *air, Vec3 origin, float way) {
    const BodyPose pose = body_pose_at(air->body, way);
    body_solids_at(out, &pose, origin, HER_PARTS);
    if (air->stick && out->rod_count < SOLID_RODS_MAX) {
        const Vec3 a = vec3_lerp(air->stick[0], air->stick[2], way);
        const Vec3 b = vec3_lerp(air->stick[1], air->stick[3], way);
        out->rods[out->rod_count++] = (SolidRod){ vec3_sub(a, origin), vec3_sub(b, origin), STICK_M,
                                                  STICK_M, STUFF_BIT(STUFF_SHEATH) };
    }
    if (air->has_hat && out->rod_count < SOLID_RODS_MAX) { /* a rod pushes to its sides only: */
        const BodyAxes *axes = &pose.axes[TURNS_WITH_HEAD]; /* cloth slides off, as if she bent */
        const Vec3 skull = vec3_sub(pose.joint[JOINT_HEAD], origin);
        const Vec3 apex = { 0, 0, HAT_APEX_M }, rim = { 0, 0, HAT_APEX_M - HAT_DEEP_M };
        out->rods[out->rod_count++] =
            (SolidRod){ vec3_add(skull, body_axes_vector(axes, rim)),
                        vec3_add(skull, body_axes_vector(axes, apex)), HAT_RADIUS_M, HAT_TOP_M,
                        STUFF_BIT(STUFF_HAIR) };
    }
}

static bool is_near(const HungCloth *hung, const Skeleton *body) {
    const Vec3 off = vec3_sub(body->joint[JOINT_PELVIS], hung->what.at);
    return hypotf(off.x, off.y) < HER_REACH_M;
}

/* the height, from the origin, at which cloth comes to rest under or over a node */
static float lies_at(const HungCloth *hung, const Terrain *land, Vec3 node) {
    const Hanging *what = &hung->what;
    if (what->tall_m <= 0) { /* before a house: on its floor */
        return what->floor_m - hung->origin.z + ON_FLOOR_M;
    }
    const float x = hung->origin.x + node.x, y = hung->origin.y + node.y;
    const float ground_m = land ? terrain_height(land, x, y) : what->floor_m;
    const float grass_m = PRESSED_GRASS_M * noise2(x / CREASE_M, y / CREASE_M, GRASS_SEED);
    return ground_m - hung->origin.z + ON_FLOOR_M + grass_m;
}

static void lie_on_floor(HungCloth *hung, const Terrain *land) {
    for (int32_t p = 0; p < hung->cloth.piece_count; p++) {
        const ClothPiece *piece = &hung->cloth.pieces[p];
        if (piece->held_rows > 0) { /* it hangs clear of the ground */
            continue;
        }
        for (int32_t i = piece->first; i < piece->first + piece->cols * piece->rows; i++) {
            const Vec3 at = hung->cloth.pos[i];
            const float rests_m = lies_at(hung, land, at);
            if (at.z < rests_m) {
                cloth_push_out(&hung->cloth, i, (Vec3){ at.x, at.y, rests_m }, (Vec3){ 0, 0, 0 });
            }
        }
    }
}

/* -1 .. 1 and a little more, spread 1: a pattern that the air carries along */
static float drifting(const Hanging *what, const WindField *wind, float size_m, uint32_t seed) {
    const float x = (float)(((double)what->at.x - wind->drift_x_m) / (double)size_m);
    const float y = (float)(((double)what->at.y - wind->drift_y_m) / (double)size_m);
    return (noise2(x, y, seed) - 0.5f) / NOISE_SPREAD;
}

/* at 10 m, as it gets there */
static Vec2 yard_wind(const Hanging *what, const HangingAir *air) {
    const WindField *wind = air->wind;
    const float gust = YARD_GUST_SPREAD * drifting(what, wind, YARD_GUST_M, GUST_SEED);
    const float puff = YARD_PUFF_SPREAD * drifting(what, wind, YARD_PUFF_M, GUST_SEED + 1);
    const Vec2 open_wind = wind_at_ref(wind, what->at.x, what->at.y);
    const float wanders = fminf(YARD_TURNS_BELOW_MPS / fmaxf(vec2_len(open_wind), 0.1f), 1);
    const float turn =
        wanders * YARD_TURN_RAD * drifting(what, wind, YARD_GUST_M, GUST_SEED + 2);
    const Vec2 pushed =
        air->shock ? shock_wind(air->shock, (Vec2){ what->at.x, what->at.y }) : (Vec2){ 0, 0 };
    return vec2_add(pushed, vec2_scale(vec2_rot(open_wind, turn),
                                       fmaxf(1 + gust + puff, 0.05f) * what->open));
}

/* The eddies push square to the wind: that is what makes a sheet flap that lies along it. */
static void feel_wind(HungCloth *hung, const HangingAir *air) {
    Cloth *cloth = &hung->cloth;
    const Sewn *sewn = &SEWN[hung->what.kind];
    const Vec2 yard = yard_wind(&hung->what, air);
    const float per_m = 1 / sewn->eddy_m;
    const float from_x = (float)(((double)hung->origin.x - air->wind->drift_x_m) * (double)per_m);
    const float from_y = (float)(((double)hung->origin.y - air->wind->drift_y_m) * (double)per_m);
    const float over_ground_m = hung->origin.z - hung->what.floor_m;
    Vec2 sum = { 0, 0 };
    for (int32_t i = 0; i < cloth->node_count; i++) {
        const Vec3 at = cloth->pos[i];
        const Vec2 mean =
            vec2_scale(yard, wind_height_factor(over_ground_m + at.z, YARD_ROUGHNESS_M));
        const float x = from_x + at.x * per_m, y = from_y + (at.y + 0.6f * at.z) * per_m;
        const float eddy =
            sewn->eddy_spread * (noise2(x, y, EDDY_SEED + hung->what.seed) - 0.5f) / NOISE_SPREAD;
        cloth->air_mps[i] = (Vec3){ mean.x - mean.y * eddy, mean.y + mean.x * eddy, 0 };
        sum = vec2_add(sum, mean);
    }
    hung->felt_mps = vec2_scale(sum, 1 / (float)cloth->node_count);
}

/* N: what the wind on the cloth pulls its pole with */
static Vec2 pull_of(const HungCloth *hung) {
    const Cloth *cloth = &hung->cloth;
    const float press = 0.5f * AIR_DENSITY_KGM3;
    Vec3 sum = { 0, 0, 0 };
    float area_m2 = 0;
    const int32_t held_nodes = cloth->pieces[0].cols * cloth->pieces[0].rows; /* the rest fell */
    for (int32_t i = 0; i < held_nodes; i++) {
        const Vec3 wind = vec3_sub(cloth->air_mps[i], cloth->vel_mps[i]);
        const float square = vec3_dot(wind, cloth->facing[i]);
        const float own_m2 =
            0.25f * cloth->open_m2[i]; /* open_m2 goes from neighbour to neighbour */
        const float force =
            press * CLOTH_DRAG_COEFFICIENT * own_m2 * cloth->spread[i] * square * fabsf(square);
        sum = vec3_add(sum, vec3_scale(cloth->facing[i], force));
        area_m2 += own_m2;
    }
    const float along = press * STREAMING_COEFFICIENT * area_m2 * vec2_len(hung->felt_mps);
    return (Vec2){ sum.x + along * hung->felt_mps.x, sum.y + along * hung->felt_mps.y };
}

static void bend_pole(HungCloth *hung, float dt_s) {
    const float tall = hung->what.tall_m;
    const float stiff = 3 * POLE_EI_NM2 / (tall * tall * tall); /* N/m */
    const float mass_kg = POLE_SWINGS_KG * (1 + 0.5f * hung->wet);
    const float slows = 2 * POLE_DAMPING * sqrtf(stiff / mass_kg);
    const Vec2 pull = pull_of(hung);
    hung->tip_mps.x +=
        dt_s * ((pull.x - stiff * hung->tip_m.x) / mass_kg - slows * hung->tip_mps.x);
    hung->tip_mps.y +=
        dt_s * ((pull.y - stiff * hung->tip_m.y) / mass_kg - slows * hung->tip_mps.y);
    hung->tip_m = vec2_add(hung->tip_m, vec2_scale(hung->tip_mps, dt_s));
}

static void swing_rope(HungCloth *hung, float dt_s) {
    const Vec3 along = along_rod(&hung->what);
    const float length_m = 0.8f * HANGING_ROPE_SAG_M; /* of a pendulum that swings as fast */
    const float square = -hung->felt_mps.x * along.y + hung->felt_mps.y * along.x;
    const float per_kg =
        0.5f * AIR_DENSITY_KGM3 * CLOTH_DRAG_COEFFICIENT * ROPE_THICK_M / ROPE_KG_PER_M;
    const float pushes = per_kg * square * fabsf(square) / (1 + hung->wet);
    const float slows = 2 * ROPE_DAMPING * sqrtf(GRAVITY_MPS2 / length_m);
    hung->swing_radps +=
        dt_s * ((pushes * cosf(hung->swing_rad) - GRAVITY_MPS2 * sinf(hung->swing_rad)) / length_m -
                slows * hung->swing_radps);
    hung->swing_rad += dt_s * hung->swing_radps;
}

/* The bar on which the upper edge is sewn turns level about the pole, wherever the cloth draws it.
 */
static void turn_bar(HungCloth *hung) {
    Cloth *cloth = &hung->cloth;
    const int32_t cols = cloth->pieces[0].cols, last = cloth->pieces[0].rows - 1;
    const Vec3 pole = cloth->pos[0], end = cloth->pos[last * cols];
    const Vec2 out = { end.x - pole.x, end.y - pole.y };
    const float reach_m = vec2_len(out);
    if (reach_m < 1e-3f) {
        return;
    }
    for (int32_t row = 1; row <= last; row++) {
        const float share = BANNER[0].wide_m * (float)row / ((float)last * reach_m);
        cloth->pos[row * cols] = (Vec3){ pole.x + out.x * share, pole.y + out.y * share, pole.z };
    }
}
