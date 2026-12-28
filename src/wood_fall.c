/* How a piece of wood falls: one stiff body whose corners meet the ground, solid things, her and
 * the other pieces; and whose sides meet the corners of those. */
#include <math.h>

#include "bodies.h"
#include "physics_constants.h"
#include "rotation.h"
#include "sim.h"
#include "wood.h"
#include "wood_lantern.h"

/* As in bamboo_fall.c: a step is so many short ones, so nothing has time to sink in deep. */
#define SHORT_STEPS 8
/* PERF: of what fell burning off a house, which lies in a heap and soon is ashes */
#define DEBRIS_STEPS 4
#define ROUNDS 6
#define TOUCHES_MAX 64
#define SHAPES_MAX 48 /* the walls of a house are rows of posts */
#define LETS_M 0.001f      /* so deep nothing is done about it, or what lies would tremble */
#define MENDS_SHARE 0.1f   /* of the depth in a short step */
#define MENDS_MPS 0.4f     /* and no faster */
/* TASTE: a beam on grass, or on another, gives back less than a stone does: the earth and the
 * fibres take the blow */
#define GIVES_BACK_MOST 0.15f
/* What it lies on is dented over about so much: that holds against turning, as the weight on a
 * lever of this length. Without it a piece that hangs on its stump rocks for seconds. */
#define DENT_M 0.012f
#define DEEPEST_M 0.12f    /* what is farther in was in it from the start: it may leave */
#define STEP_ROOM_M 0.3f   /* no corner goes farther in a step: 18 m/s */
#define BOX_ROOM_M 0.02f   /* a place so far outside the box round a board is not in the board */
#define BESIDE_M 0.004f    /* so near to the edge of a cut a corner still stands on it */
#define FACE_FIRST_M 0.03f /* so near to a fresh face it is that which holds, not a side */
#define HER_RADIUS_M 0.2f
#define HER_TALL_M 1.6f
#define THUD_LEAST_NS 1.5f /* kg m/s at once */
#define ARM_SNAPS_NS 8.0f  /* TASTE: the arm of a post that is caught by its stump */
#define THUD_AGAIN_STEPS 8 /* a harder one is told at once */
#define FRAME_HOLDS_N 700.0f /* TASTE: the frame of a paper lantern yields under more */
#define PRESSED_DENT_M 0.07f /* as DENT_M: a corner that is pressed flat is broad */
#define LOG_DENT_M 0.005f /* as DENT_M: a log lies along its whole length and sinks in less */
#define LIES_M 0.08f       /* a corner so near to the ground lands with the one that hits it */
#define SHAKES_HZ 7.0f
#define SHAKES_FOR_S 0.22f
#define SHAKES_LEAST 1e-4f /* rad */
#define STILL_M 0.01f
#define STILL_TURN 0.015f /* rad */
#define SLEEPS_STEPS 30

typedef struct { /* what a piece can meet in this step, from Wood.origin */
    Shape shapes[SHAPES_MAX];
    int32_t shape_count, wall_count; /* the first wall_count: without her */
    WoodPiece *pieces[WOOD_PIECES_MAX];
    int32_t piece_count;
} Near;

typedef struct {
    Vec3 at, normal; /* the way the piece is pushed */
    float depth_m;
    const SurfaceProps *on;
    WoodPiece *other; /* it falls too and gives way; NULL: what is met stands or lies */
} Meeting;

typedef struct { /* places of one piece in the sides of another */
    const WoodPiece *places, *sides;
    float pushes; /* 1: the one with the places is the one that is stepped; -1: the other */
} Pair;

typedef struct { /* a corner on something */
    Vec3 arm;         /* from the middle of the piece */
    Vec3 normal;      /* as in Meeting */
    WoodPiece *other; /* as in Meeting, */
    Vec3 other_arm;   /* and from its middle */
    float per_ns;     /* how much an impulse along the normal changes the speed there, 1/kg */
    float leaves_mps; /* so fast it shall part */
    float pushed_ns, most_ns; /* what it touches, or its own frame, gives way under more */
    Vec3 held_ns; /* by friction */
    Vec3 stilled; /* of the turning, by the dent, kg m^2 / s */
    const SurfaceProps *on; /* what the corner is on */
} Touch;

typedef struct {
    WoodPiece *piece;
    Vec3 spin;
    Touch touches[TOUCHES_MAX];
    int32_t count;
    float met_ns; /* of the hardest touch in this step */
    Vec3 met_at;
    bool met_wood;
    bool is_debris; /* neither of a prop nor of a tree: off a burning house, or splinters */
} Falling;

static void find_near(Wood *wood, const WoodPiece *piece, const WoodAround *around, Near *near);
static bool is_in_reach(const WoodPiece *piece, const Shape *shape);
static bool stands(const WoodPiece *piece);
static bool is_a_block(const Wood *wood, ColliderId id);
static void short_step(Falling *of, const Wood *wood, const WoodAround *around, const Near *near,
                       float dt_s);
static void touch_ground(Falling *of, const Wood *wood, const Terrain *terrain, float dt_s);
static void touch_shapes(Falling *of, const Near *near, float dt_s);
static void touch_pieces(Falling *of, const Near *near, float dt_s);
static void touch_sides(Falling *of, const Pair *pair, const Vec3 *places, int32_t count,
                        Meeting *met, float dt_s);
static bool is_near_board(const WoodBoard *board, Vec3 at);
static float depth_in(const WoodPiece *piece, Vec3 at, Vec3 *out_normal);
static void add_touch(Falling *of, const Meeting *met, float dt_s);
static void shudder(WoodPiece *piece, float dt_s);
static void hold(Falling *of, Touch *touch);
static void hold_turning(Falling *of, Touch *touch);
static void give(Falling *of, const Touch *touch, Vec3 impulse_ns);
static void turn(BodyAxes *axes, Vec3 by);
static Vec3 spin_halfway(const WoodPiece *piece, Vec3 spin, float dt_s);
static void end(Falling *of, Wood *wood, const WoodAround *around);

void wood_fall_step(Wood *wood, const WoodAround *around, float dt_s) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        piece->was_at = piece->at;
        piece->was_axes = piece->axes;
        if (piece->is_fast) {
            shudder(piece, dt_s);
        }
        if (stands(piece)) {
            continue;
        }
        Near near;
        find_near(wood, piece, around, &near);
        wood_water_look(wood, piece, around);
        Falling of = { .piece = piece,
                       .is_debris = piece->prop == WOOD_NO_PROP && !piece->tree.is_there };
        const float fell_mps = piece->vel_mps.z;
        const Vec3 spin = wood_spin_of(piece, piece->momentum);
        const int32_t steps = of.is_debris ? DEBRIS_STEPS : SHORT_STEPS;
        for (int32_t k = 0; k < steps; k++) {
            short_step(&of, wood, around, &near, dt_s / (float)steps);
        }
        if (piece->has_flame) {
            wood_lantern_press(piece, wood->origin, around->terrain);
            /* it takes the blow in many small pushes: told as one */
            of.met_ns = fmaxf(of.met_ns, piece->mass_kg * (piece->vel_mps.z - fell_mps));
        }
        if (piece->tree.bough_count > 0) {
            wood_crown_end_step(wood, piece, spin, dt_s);
        }
        wood_water_end_step(wood, piece);
        end(&of, wood, around);
    }
}

/* a post that was struck: it swings and comes to rest */
static void shudder(WoodPiece *piece, float dt_s) {
    if (vec3_len(piece->tilts) + vec3_len(piece->tilt_rate) * dt_s < SHAKES_LEAST) {
        return;
    }
    const float per_s = TAU_F * SHAKES_HZ;
    const Vec3 back = vec3_scale(piece->tilts, -per_s * per_s * dt_s);
    piece->tilt_rate = vec3_scale(vec3_add(piece->tilt_rate, back), expf(-dt_s / SHAKES_FOR_S));
    piece->tilts = vec3_add(piece->tilts, vec3_scale(piece->tilt_rate, dt_s));
}

static void find_near(Wood *wood, const WoodPiece *piece, const WoodAround *around, Near *near) {
    near->shape_count = near->piece_count = 0;
    const Vec2 at = { wood->origin.x + piece->at.x, wood->origin.y + piece->at.y };
    ColliderId ids[SHAPES_MAX];
    const int32_t count =
        colliders_query_circle(around->colliders, at, piece->reach_m, ids, SHAPES_MAX);
    for (int32_t i = 0; i < count; i++) {
        if (!is_a_block(wood, ids[i])) { /* those are met as what they are */
            near->shapes[near->shape_count++] = colliders_get(around->colliders, ids[i])->shape;
        }
    }
    near->wall_count = near->shape_count;
    if (around->her && near->shape_count < SHAPES_MAX) {
        near->shapes[near->shape_count++] = shape_post(*around->her, HER_RADIUS_M, HER_TALL_M);
    }
    for (int32_t i = 0; i < near->shape_count; i++) {
        Shape *shape = &near->shapes[i];
        shape->at = vec2_sub(shape->at, (Vec2){ wood->origin.x, wood->origin.y });
        shape->z0 -= wood->origin.z;
        shape->z1 -= wood->origin.z;
    }
    /* PERF: a rafter of a house has two dozen wall posts about it, and meets two */
    int32_t kept = 0;
    for (int32_t i = 0; i < near->shape_count; i++) {
        if (piece->tree.is_there || is_in_reach(piece, &near->shapes[i])) {
            near->shapes[kept++] = near->shapes[i];
        }
    }
    near->shape_count = kept;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *other = &wood->pieces[i];
        /* two that both fall meet once: in the turn of the later one */
        const bool is_its_door = piece->door > 0 && other->door == piece->door && other->is_fast;
        /* a loose corner of a paper door slips out of the rest: a blade took its own breadth away */
        if (other != piece && !is_its_door && (stands(other) || other < piece) &&
            vec3_len(vec3_sub(other->at, piece->at)) < other->reach_m + piece->reach_m) {
            near->pieces[near->piece_count++] = other;
        }
    }
}

/* may a corner of it touch that shape in this step? */
static bool is_in_reach(const WoodPiece *piece, const Shape *shape) {
    bool may = false;
    for (int32_t i = 0; i < piece->corner_count && !may; i++) {
        const Vec3 at = wood_from_piece(piece, piece->corners[i]);
        may = shape_gap(shape, at).gap_m < STEP_ROOM_M;
    }
    return may;
}

static bool stands(const WoodPiece *piece) {
    return piece->is_fast || piece->is_asleep;
}

static bool is_a_block(const Wood *wood, ColliderId id) {
    bool is_one = false;
    for (int32_t i = 0; i < wood_count(wood) && !is_one; i++) {
        for (int32_t k = 0; k < wood->pieces[i].block_count; k++) {
            is_one = is_one || wood->pieces[i].blocks[k] == id;
        }
    }
    return is_one;
}

static void short_step(Falling *of, const Wood *wood, const WoodAround *around, const Near *near,
                       float dt_s) {
    WoodPiece *piece = of->piece;
    piece->vel_mps.z -= GRAVITY_MPS2 * dt_s;
    if (piece->tree.bough_count > 0) {
        wood_crown_feel(piece, wood->origin, around, (WoodWalls){ near->shapes, near->wall_count },
                        dt_s);
    }
    wood_water_push(piece, dt_s);
    of->spin = wood_spin_of(piece, piece->momentum);
    of->count = 0;
    touch_ground(of, wood, around->terrain, dt_s);
    touch_shapes(of, near, dt_s);
    touch_pieces(of, near, dt_s);
    for (int32_t i = 0; i < ROUNDS * of->count; i++) {
        hold(of, &of->touches[i % of->count]);
        hold_turning(of, &of->touches[i % of->count]);
    }
    for (int32_t i = 0; i < of->count; i++) {
        if (of->touches[i].pushed_ns > of->met_ns) {
            of->met_ns = of->touches[i].pushed_ns;
            of->met_at = vec3_add(piece->at, of->touches[i].arm);
            of->met_wood = of->touches[i].on == &SURFACE_WOOD;
        }
    }
    piece->at = vec3_add(piece->at, vec3_scale(piece->vel_mps, dt_s));
    if (of->is_debris) { /* else a thin splinter that tumbles gathers speed out of nothing */
        of->spin = spin_halfway(piece, of->spin, dt_s);
    }
    turn(&piece->axes, vec3_scale(of->spin, dt_s));
}

/* its spin once it has turned for half the step, with the momentum it has */
static Vec3 spin_halfway(const WoodPiece *piece, Vec3 spin, float dt_s) {
    BodyAxes axes = piece->axes;
    turn(&axes, vec3_scale(spin, 0.5f * dt_s));
    const Vec3 l = piece->momentum;
    const Vec3 along = { vec3_dot(axes.fwd, l), vec3_dot(axes.left, l), vec3_dot(axes.up, l) };
    return body_axes_vector(&axes, (Vec3){ vec3_dot(piece->turns[0], along),
                                           vec3_dot(piece->turns[1], along),
                                           vec3_dot(piece->turns[2], along) });
}

static void touch_ground(Falling *of, const Wood *wood, const Terrain *terrain, float dt_s) {
    const WoodPiece *piece = of->piece;
    const TerrainSample under = terrain_sample(terrain, wood->origin.x + piece->at.x,
                                               wood->origin.y + piece->at.y);
    Vec3 lowest[WOOD_LOG_PLACES];
    const int32_t round =
        wood_log_lowest(piece, vec3_norm((Vec3){ -under.slope_x, -under.slope_y, 1 }), lowest);
    for (int32_t i = 0; i < (round > 0 ? round : piece->corner_count); i++) {
        const Vec3 at = round > 0 ? lowest[i] : wood_from_piece(piece, piece->corners[i]);
        const TerrainSample land =
            terrain_sample(terrain, wood->origin.x + at.x, wood->origin.y + at.y);
        const Vec3 up = vec3_norm((Vec3){ -land.slope_x, -land.slope_y, 1 });
        const float over_m = at.z - (float)(land.height_m - (double)wood->origin.z);
        add_touch(of, &(Meeting){ at, up, -over_m * up.z, &SURFACE_SHORT_GRASS, NULL }, dt_s);
    }
}

/* a long trunk has few corners: it meets others with its edges too */
static void touch_shapes(Falling *of, const Near *near, float dt_s) {
    const WoodPiece *piece = of->piece;
    const int32_t corners = piece->corner_count;
    const int32_t places = corners + (piece->tree.is_there ? piece->edge_count : 0);
    for (int32_t s = 0; s < near->shape_count; s++) {
        for (int32_t i = 0; i < places; i++) {
            const Vec3 at = wood_from_piece(
                piece, i < corners ? piece->corners[i] : piece->edges[i - corners]);
            const ShapeGap gap = shape_gap(&near->shapes[s], at);
            if (gap.gap_m > -DEEPEST_M) {
                add_touch(of, &(Meeting){ at, gap.normal, -gap.gap_m, &SURFACE_HARD_SOIL, NULL },
                          dt_s);
            }
        }
    }
}

/* corners and places along the edges of one in the sides of the other, both ways */
static void touch_pieces(Falling *of, const Near *near, float dt_s) {
    const WoodPiece *piece = of->piece;
    for (int32_t n = 0; n < near->piece_count; n++) {
        WoodPiece *other = near->pieces[n];
        Meeting met = { .on = other->is_stone ? &SURFACE_STONE : &SURFACE_WOOD,
                        .other = stands(other) ? NULL : other };
        const Pair ours = { piece, other, 1 }, theirs = { other, piece, -1 };
        touch_sides(of, &ours, piece->corners, piece->corner_count, &met, dt_s);
        touch_sides(of, &theirs, other->corners, other->corner_count, &met, dt_s);
        touch_sides(of, &ours, piece->edges, piece->edge_count, &met, dt_s);
        touch_sides(of, &theirs, other->edges, other->edge_count, &met, dt_s);
    }
}

static void touch_sides(Falling *of, const Pair *pair, const Vec3 *places, int32_t count,
                        Meeting *met, float dt_s) {
    const WoodPiece *sides = pair->sides;
    for (int32_t i = 0; i < count; i++) {
        met->at = wood_from_piece(pair->places, places[i]);
        const Vec3 at = wood_to_piece(sides, met->at);
        if (vec3_dot(at, at) > sides->reach_m * sides->reach_m) { /* PERF: most are not near */
            continue;
        }
        Vec3 out = { 0, 0, 1 };
        met->depth_m = depth_in(sides, at, &out);
        met->normal = vec3_scale(body_axes_vector(&sides->axes, out), pair->pushes);
        add_touch(of, met, dt_s);
    }
}

static bool is_near_board(const WoodBoard *board, Vec3 at) {
    const Vec3 low = board->low, high = board->high;
    return at.x > low.x - BOX_ROOM_M && at.x < high.x + BOX_ROOM_M && at.y > low.y - BOX_ROOM_M &&
           at.y < high.y + BOX_ROOM_M && at.z > low.z - BOX_ROOM_M && at.z < high.z + BOX_ROOM_M;
}

/* How deep a place is in one of the boards of a piece, and the shortest way out; below 0: in none.
 * Right after a cut the corners of both sides lie on each other's edges, so a fresh face also holds
 * what is a little beside it. */
static float depth_in(const WoodPiece *piece, Vec3 at, Vec3 *out_normal) {
    float deepest_m = -1;
    for (int32_t b = 0; b < piece->board_count; b++) {
        const WoodBoard *board = &piece->boards[b];
        if (!is_near_board(board, at)) { /* PERF: of a cart's 40 boards one or two are left */
            continue;
        }
        float nearest_m = -INFINITY, depth_m = -1;
        Vec3 normal = { 0, 0, 1 };
        bool is_in = true;
        for (int32_t i = board->first; i < board->end; i++) {
            const WoodSide *side = &piece->sides[i];
            const float over_m = plane_over(&side->plane, at);
            const float counts_m = over_m + (side->is_fresh ? FACE_FIRST_M : 0);
            is_in = is_in && over_m < (side->is_fresh ? 0 : BESIDE_M);
            if (counts_m > nearest_m) {
                nearest_m = counts_m;
                depth_m = -over_m;
                normal = side->plane.out;
            }
        }
        if (is_in && depth_m > deepest_m && depth_m < DEEPEST_M) {
            deepest_m = depth_m;
            *out_normal = normal;
        }
    }
    return deepest_m;
}

/* against what it touches */
static Vec3 speed_at(const Falling *of, const Touch *touch) {
    const Vec3 speed = vec3_add(of->piece->vel_mps, vec3_cross(of->spin, touch->arm));
    const WoodPiece *other = touch->other;
    if (!other) {
        return speed;
    }
    const Vec3 turns = vec3_cross(wood_spin_of(other, other->momentum), touch->other_arm);
    return vec3_sub(speed, vec3_add(other->vel_mps, turns));
}

static float per_ns_along(const WoodPiece *piece, Vec3 arm, Vec3 way) {
    const Vec3 turns = wood_spin_of(piece, vec3_cross(arm, way));
    return 1 / piece->mass_kg + vec3_dot(way, vec3_cross(turns, arm));
}

/* how much an impulse that way changes the speed of one against the other, 1/kg */
static float per_ns_of(const Falling *of, const Touch *touch, Vec3 way) {
    return per_ns_along(of->piece, touch->arm, way) +
           (touch->other ? per_ns_along(touch->other, touch->other_arm, way) : 0);
}

static void add_touch(Falling *of, const Meeting *met, float dt_s) {
    if (met->depth_m <= 0 || of->count == TOUCHES_MAX) {
        return;
    }
    Touch *touch = &of->touches[of->count++];
    *touch = (Touch){ .arm = vec3_sub(met->at, of->piece->at),
                      .normal = met->normal,
                      .other = met->other,
                      .most_ns = of->piece->has_flame ? FRAME_HOLDS_N * dt_s : INFINITY,
                      .on = met->on };
    if (met->other) {
        touch->other_arm = vec3_sub(met->at, met->other->at);
    }
    touch->per_ns = per_ns_of(of, touch, met->normal);
    const float comes_mps = -vec3_dot(speed_at(of, touch), met->normal);
    const float gives_back = fminf(met->on->restitution, GIVES_BACK_MOST);
    const float bounces = comes_mps > BODIES_REST_SPEED_MPS ? gives_back * comes_mps : 0;
    const float mends = MENDS_SHARE * fmaxf(met->depth_m - LETS_M, 0) / dt_s;
    touch->leaves_mps = fmaxf(bounces, fminf(mends, MENDS_MPS));
}

/* the push and the friction of one touch, with what the others have done by now */
static void hold(Falling *of, Touch *touch) {
    const Vec3 speed = speed_at(of, touch), normal = touch->normal;
    const float parts_mps = vec3_dot(speed, normal);
    const float wants_ns = (touch->leaves_mps - parts_mps) / touch->per_ns;
    const float before_ns = touch->pushed_ns;
    touch->pushed_ns = clampf(before_ns + wants_ns, 0, touch->most_ns);
    give(of, touch, vec3_scale(normal, touch->pushed_ns - before_ns));

    const Vec3 now = speed_at(of, touch);
    const Vec3 slides = vec3_sub(now, vec3_scale(normal, vec3_dot(now, normal)));
    const float slides_mps = vec3_len(slides);
    if (slides_mps == 0) {
        return;
    }
    const float per_ns = per_ns_of(of, touch, vec3_scale(slides, 1 / slides_mps));
    const Vec3 was_ns = touch->held_ns;
    Vec3 held_ns = vec3_sub(was_ns, vec3_scale(slides, 1 / per_ns));
    const SurfaceProps *own = of->piece->is_stone ? &SURFACE_STONE : &SURFACE_WOOD;
    const float friction = fminf(touch->on->friction, own->friction);
    const float most_ns = friction * touch->pushed_ns, asks_ns = vec3_len(held_ns);
    touch->held_ns = asks_ns > most_ns ? vec3_scale(held_ns, most_ns / asks_ns) : held_ns;
    give(of, touch, vec3_sub(touch->held_ns, was_ns));
}

/* as friction does, but against the turning of one on the other */
static void hold_turning(Falling *of, Touch *touch) {
    WoodPiece *piece = of->piece, *other = touch->other;
    const Vec3 others = other ? wood_spin_of(other, other->momentum) : (Vec3){ 0, 0, 0 };
    const Vec3 spin = vec3_sub(of->spin, others);
    const float radps = vec3_len(spin);
    if (radps == 0) {
        return;
    }
    const Vec3 about = vec3_scale(spin, 1 / radps);
    const float per_turn = vec3_dot(about, wood_spin_of(piece, about)) +
                           (other ? vec3_dot(about, wood_spin_of(other, about)) : 0);
    const Vec3 was = touch->stilled;
    const Vec3 asks = vec3_sub(was, vec3_scale(spin, 1 / per_turn));
    const float lever_m = piece->torn_steps > 0      ? PRESSED_DENT_M
                          : wood_is_trunk(piece) ? LOG_DENT_M
                                                 : DENT_M;
    const float most = lever_m * touch->pushed_ns, long_asks = vec3_len(asks);
    touch->stilled = long_asks > most ? vec3_scale(asks, most / long_asks) : asks;
    const Vec3 by = vec3_sub(touch->stilled, was);
    wood_push(piece, (Vec3){ 0, 0, 0 }, by);
    of->spin = vec3_add(of->spin, wood_spin_of(piece, by));
    if (other) {
        wood_push(other, (Vec3){ 0, 0, 0 }, vec3_scale(by, -1));
    }
}

/* and the opposite to the other one */
static void give(Falling *of, const Touch *touch, Vec3 impulse_ns) {
    const Vec3 turns = vec3_cross(touch->arm, impulse_ns);
    wood_push(of->piece, impulse_ns, turns);
    of->spin = vec3_add(of->spin, wood_spin_of(of->piece, turns));
    if (touch->other) {
        const Vec3 back_ns = vec3_scale(impulse_ns, -1);
        wood_push(touch->other, back_ns, vec3_cross(touch->other_arm, back_ns));
    }
}

void wood_push(WoodPiece *piece, Vec3 impulse_ns, Vec3 turns) {
    piece->vel_mps = vec3_add(piece->vel_mps, vec3_scale(impulse_ns, 1 / piece->mass_kg));
    piece->momentum = vec3_add(piece->momentum, turns);
}

Vec3 wood_spin_of(const WoodPiece *piece, Vec3 momentum) {
    const Vec3 along = wood_along_piece(piece, momentum);
    return body_axes_vector(&piece->axes, (Vec3){ vec3_dot(piece->turns[0], along),
                                                  vec3_dot(piece->turns[1], along),
                                                  vec3_dot(piece->turns[2], along) });
}

static void turn(BodyAxes *axes, Vec3 by) {
    const Vec3 left = rotation_apply(by, axes->left), up = rotation_apply(by, axes->up);
    *axes = body_axes_from(left, up); /* square again after rounding */
}

/* of the edge that lands: the farthest corner from `at` that is down too */
static Vec3 far_end_of(const Wood *wood, const WoodPiece *piece, Vec3 at, const Terrain *terrain) {
    Vec3 far = at;
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 p = vec3_add(wood->origin, wood_from_piece(piece, piece->corners[i]));
        const bool is_down = p.z < terrain_height(terrain, p.x, p.y) + LIES_M;
        if (is_down && vec3_len(vec3_sub(p, at)) > vec3_len(vec3_sub(far, at))) {
            far = p;
        }
    }
    return far;
}

/* A burning thing that comes down where water stands: it hisses and is out. */
static void put_out_in_puddle(Wood *wood, WoodPiece *piece, const Sim *sim, Vec3 at) {
    const Vec3 middle = vec3_add(wood->origin, piece->at);
    const bool is_in = puddles_depth_mm(&sim->puddles, (Vec2){ at.x, at.y }) >= PUDDLES_DEEP_MM ||
                       puddles_depth_mm(&sim->puddles, (Vec2){ middle.x, middle.y }) >=
                           PUDDLES_DEEP_MM;
    if (is_in) {
        piece->fire.burns = false;
        piece->fire.heat = piece->fire.flames = 0;
        wood_tell(wood, &(WoodKnock){ .kind = WOOD_HISS, .at_m = at, .to_m = at });
    }
}

/* asleep once it has not moved for a while; the hardest touch of the step is told */
static void end(Falling *of, Wood *wood, const WoodAround *around) {
    WoodPiece *piece = of->piece;
    piece->quiet_steps++;
    piece->torn_steps += piece->torn_steps > 0;
    const bool was_heard = piece->quiet_steps <= THUD_AGAIN_STEPS;
    const float least_ns = fmaxf(was_heard ? piece->told_ns : 0, THUD_LEAST_NS);
    if (of->met_ns > least_ns) {
        const Vec3 at = vec3_add(wood->origin, of->met_at);
        const WoodKnockKind kind = piece->is_stone ? WOOD_STONE
                                   : of->met_wood  ? WOOD_KNOCK
                                                   : WOOD_THUD;
        piece->snaps_at = wood_to_piece(piece, of->met_at);
        wood_tell(wood, &(WoodKnock){ .kind = kind,
                                      .at_m = at,
                                      .to_m = far_end_of(wood, piece, at, around->terrain),
                                      .kg = piece->mass_kg,
                                      .hard = of->met_ns });
        if (of->met_wood && of->met_ns > ARM_SNAPS_NS) {
            piece->snaps = true;
        }
        if (piece->has_flame && piece->torn_steps == 0 && !of->met_wood) {
            piece->torn_steps = 1;
            wood_lantern_tear(piece);
            const Vec2 on = { at.x, at.y };
            piece->has_flame = puddles_depth_mm(&around->sim->puddles, on) < PUDDLES_DEEP_MM;
            wood_tell(wood, &(WoodKnock){ .kind = piece->has_flame ? WOOD_BURST : WOOD_HISS, .at_m = at, .to_m = at, .kg = piece->mass_kg, .hard = of->met_ns });
        }
        if (piece->fire.burns && !of->met_wood) {
            put_out_in_puddle(wood, piece, around->sim, at);
        }
        piece->quiet_steps = 0;
        piece->told_ns = of->met_ns;
    }
    const bool is_still =
        vec3_len(vec3_sub(piece->at, piece->rested_at)) < STILL_M &&
        vec3_len(vec3_sub(piece->axes.fwd, piece->rested_axes.fwd)) < STILL_TURN &&
        vec3_len(vec3_sub(piece->axes.up, piece->rested_axes.up)) < STILL_TURN;
    piece->still_steps = is_still ? piece->still_steps + 1 : 0;
    if (!is_still) {
        piece->rested_at = piece->at;
        piece->rested_axes = piece->axes;
    } else if (piece->still_steps > SLEEPS_STEPS) {
        piece->is_asleep = true;
        piece->vel_mps = piece->momentum = (Vec3){ 0, 0, 0 };
        wood_lay_blocks(wood, piece, around);
    }
}
