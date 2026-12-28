/* wood: the wooden props of the village and the trees that her blade cuts in two, where and as
 * steeply as it went through them. What is still fast in the ground stays; the rest falls, tumbles
 * and comes to lie, and can be cut again.
 *
 * wood.c        the blade: which thing it went through, and in what plane
 * wood_split.c  the shape: a thing and a plane make two or more pieces
 * wood_blocks.c what is solid of a piece for her
 * wood_tree.c   the blade in a standing tree: a notch, or it falls
 * wood_crown.c  the crown of a felled tree: air, boughs on the ground and against walls
 * wood_log.c    the blade in a trunk that lies there, and how round that is
 * wood_water.c  water: what floats, drifts and splashes
 * wood_burn.c   fire: how it catches, burns through and crumbles
 * wood_tree_burn.c the same of trees
 * wood_bolt.c   lightning: splinters, a slab off the trunk
 * wood_fall.c   the weight: how a piece falls. The pool of bodies.h has only balls and upright
 *               capsules, which cannot tip over, so a piece has a step of its own.
 *
 * A piece is a number of boards and beams, each closed and convex, given by the faces that the
 * picture draws. A face is flat and has four corners; its upper edge and its lower one go the same
 * way. All places are metres from Wood.origin: at 400 m from the corner of the world a float is too
 * coarse for the way that a piece falls in a short step. */
#ifndef WOOD_H
#define WOOD_H
#include "blade_strike.h"
#include "cut.h"
#include "felled.h"
#include "lantern_swing.h"
#include "skeleton.h"
#include "village_look.h"

#define WOOD_PIECES_MAX 64 /* one more takes the place of the oldest */
#define WOOD_FACES_MAX 400 /* a cart has 264 */
#define WOOD_BOARDS_MAX 96
#define WOOD_CORNERS_MAX 400
#define WOOD_EDGES_MAX 400
#define WOOD_BLOCKS_MAX 100
#define WOOD_KNOCKS 8
#define WOOD_BLOW_PLACES 16
#define WOOD_SWEPT_PLACES 48
#define WOOD_BLOWS 4 /* one swing is in so many things at once: panels of a fence */
#define WOOD_FLAMES 8 /* on each piece that burns, at most: a crown */
#define WOOD_NOTCHES 16
#define WOOD_NO_PROP (-1)
#define WOOD_BREAKS_AT 0.7f /* of a trunk cut, its own weight does the rest; estimated */
#define WOOD_FAST_M 0.2f /* what goes so deep into the ground is held by it */

typedef struct {
    Plane plane;
    bool is_fresh; /* made by a blade */
} WoodSide;

typedef struct { /* or a beam: closed and convex */
    uint8_t solid;      /* its number in the faces */
    int32_t first, end; /* of WoodPiece.sides */
    Vec3 low, high;     /* the box round its corners */
} WoodBoard;

typedef struct { /* wood_burn.h */
    float heat;  /* 0..1: then it catches */
    float burnt; /* 0..1 of its wood */
    float flames; /* 0..1: how high they are, against the most it can */
    float foot_m, up_m; /* the height of the ground there, from Wood.origin; so far up it is on fire */
    float charred;  /* 0..1: how black it is, up to there */
    float crumbled; /* 0..1: so much has fallen to ashes */
    bool burns, has_broken; /* now; at its foot */
    bool by_bolt; /* a crown: all of it caught at once, boiled dry */
} WoodFire;

typedef struct { /* wood_water.c */
    float level_m; /* the surface near by, from Wood.origin; -INFINITY: there is none */
    Vec2 flow_mps;
    bool is_known; /* the two above have been asked for */
    float share;   /* 0..1 of it is under water */
    /* it is on its way in: so long, so much of it, so fast at most, and between which places */
    int32_t enters_steps;
    float enters_kg, enters_mps;
    Vec3 enters_from, enters_to;
} WoodWater;

typedef struct {
    /* its shape, along its own axes from the middle of its mass */
    FacePart faces[WOOD_FACES_MAX];
    int32_t face_count;
    WoodSide sides[WOOD_FACES_MAX];
    int32_t side_count;
    WoodBoard boards[WOOD_BOARDS_MAX];
    int32_t board_count;
    Vec3 corners[WOOD_CORNERS_MAX];
    int32_t corner_count;
    float reach_m; /* no corner is farther out */
    float mass_kg;
    Vec3 turns[3]; /* the inverse of its moments of inertia: its spin is turns * momentum */
    int32_t prop;  /* what it is of: Village.props; or WOOD_NO_PROP */
    int32_t door;  /* 1 + the paper door it is of: Screens.all; 0: of none */
    Felled tree;   /* and then of a tree */
    Timber timber;
    bool is_parted; /* the last blow went through it */
    bool has_flame; /* the lantern of a post, */
    LanternSwing swing; /* of it while it hangs, after an arrow went through its paper */
    bool snaps;         /* the arm of a post, at snaps_at: it hit its stump with it */
    Vec3 snaps_at;      /* along its own axes: of the hardest blow it took */
    bool is_stone, is_cracked; /* a part of a lantern of stone (stone_lantern.h) */
    int32_t torn_steps; /* until it hits the ground: 0, then since when */
    WoodFire fire;
    WoodWater water;
    Vec3 edges[WOOD_EDGES_MAX]; /* places along its long edges, between the corners */
    int32_t edge_count;

    bool is_fast; /* in the ground: it never moves, it only shudders when it is struck, */
    Vec3 tilts, tilt_rate; /* so far (rad, rad/s, as in rotation.h), and only for the eye, */
    Vec3 foot;             /* about its foot */
    bool is_asleep; /* it lies, until something near is cut */
    Vec3 at, was_at;
    BodyAxes axes, was_axes;
    Vec3 vel_mps, momentum; /* the momentum of its turning, kg m^2 / s */
    Vec3 rested_at;         /* it sleeps when it is still there after some time */
    BodyAxes rested_axes;
    int32_t still_steps, quiet_steps; /* the second: since it was last heard, */
    float told_ns;                    /* and how hard that was */

    ColliderId blocks[WOOD_BLOCKS_MAX]; /* what is solid of it for her, while it does not move */
    int32_t block_count;
} WoodPiece;

typedef enum {
    WOOD_BITE,  /* the blade goes on through it, a step of it */
    WOOD_CUT,   /* it is through */
    WOOD_THUD,  /* on the ground */
    WOOD_KNOCK, /* on wood */
    WOOD_STONE, /* stone on the ground or on stone */
    WOOD_CROWN, /* the crown of a tree on the ground */
    WOOD_BURST, /* a burning lantern on the ground: it breaks and its oil goes up */
    WOOD_SPLASH, /* into water, along the line from at_m to to_m */
    WOOD_HISS,  /* what burnt is out, in water */
    WOOD_PAPER  /* a blade or a stone has gone through a paper door, from at_m to to_m */
} WoodKnockKind;

typedef struct { /* for the sound and the dust */
    WoodKnockKind kind;
    Vec3 at_m, to_m; /* in the world; THUD, CROWN: it lies on the ground from here to there */
    float kg;        /* THUD, CROWN, BURST: of the piece; SPLASH: of what went in */
    float hard;      /* BITE, CUT, PAPER: joules; else the momentum that what it hit took, kg m/s */
    int32_t steps;   /* since then */
} WoodKnock;

typedef struct { /* one blow on its way through one thing */
    int32_t piece;                 /* of Wood.pieces */
    Vec3 swept[WOOD_SWEPT_PLACES]; /* in the world: along the blade, from just before it was in it
                                      until just after */
    int32_t swept_count;
    Vec3 at[WOOD_BLOW_PLACES];   /* in the world: where the blade came out of it */
    /* from Wood.origin: the same on the long middle of the thing, for the eye */
    Vec3 line[WOOD_BLOW_PLACES + 1];
    Vec3 across;                 /* unit, level: from there to its front or back */
    int32_t count;
    int32_t line_count; /* one more than `count`: line[0] is where it went in */
    Vec3 normals; /* the sum of the ways square to the blade and its way */
    Vec3 blade_mps;
    float energy_j; /* 0: there is no blow */
    int32_t steps;  /* since it was last in it */
    bool is_over;
    bool stays; /* the line is still on it: a part of the thing stands fast */
} WoodBlow;

typedef struct { /* in a tree that still stands */
    int32_t tree;   /* of Trees.items */
    Vec3 at_m;      /* the middle of the trunk there, in the world */
    float radius_m;
    Vec2 from;      /* unit: the side on which the blade went in */
} WoodNotch;

typedef struct Wood {
    Vec3 origin;
    WoodPiece pieces[WOOD_PIECES_MAX]; /* the last ones: piece n is pieces[n % WOOD_PIECES_MAX] */
    uint32_t made;
    /* for each of Village.props: a blade was in it, and it is a piece now; it was cut in two */
    bool props_gone[VILLAGE_PROPS_MAX], props_cut[VILLAGE_PROPS_MAX];
    float props_heat[VILLAGE_PROPS_MAX]; /* 0..1: then one catches fire and is a piece */
    int32_t fire_steps, burning; /* so many steps of wood_burn_step; so many pieces burn now */
    bool is_hot;                 /* it has to go on */
    bool is_struck; /* by a blade that cuts, in this step */
    WoodBlow blows[WOOD_BLOWS];
    uint32_t notched; /* so many so far, as `knocked` */
    WoodNotch notches[WOOD_NOTCHES];
    uint32_t knocked; /* so many so far: the last is knocks[(knocked - 1) % WOOD_KNOCKS] */
    WoodKnock knocks[WOOD_KNOCKS];
} Wood;

typedef struct {
    const Village *village;
    Trees *trees;
    const WindField *wind;
    const Terrain *terrain;
    Colliders *colliders;
    const BladeStrike *strike; /* of this step, or NULL */
    BladeLine blade_was, blade; /* as the step began, and at its end */
    Vec3 blade_mps;            /* of its tip */
    const Vec3 *her;           /* where she stands, or NULL */
    BladeCut *cut;             /* of this step: for a trunk that lies */
    const struct Sim *sim;     /* only for the water: skim_water_at_m */
} WoodAround;

/* After the step of her sword. What was cut keeps its old shape in the colliders until something
 * is added there. */
void wood_step(Wood *wood, const WoodAround *around, float dt_s);
uint32_t wood_hash(const Wood *wood, uint32_t hash);
/* whether a piece is still falling, any of it within far_m of a place in the world */
bool wood_falls_near(const Wood *wood, Vec3 at, float far_m);

/* whether a lantern of this prop, which is in pieces, may still burn */
/* the way out of reach of what falls beside her, 0: nothing comes nearer than that */
Vec2 wood_way_off(const Wood *wood, Vec3 her, float reach_m);
bool wood_has_flame(const Wood *wood, int32_t prop);

static inline int32_t wood_count(const Wood *wood) {
    return wood->made < WOOD_PIECES_MAX ? (int32_t)wood->made : WOOD_PIECES_MAX;
}
/* from the piece's own axes to Wood.origin, and back */
static inline Vec3 wood_from_piece(const WoodPiece *piece, Vec3 p) {
    return vec3_add(piece->at, body_axes_vector(&piece->axes, p));
}
static inline Vec3 wood_along_piece(const WoodPiece *piece, Vec3 v) {
    return (Vec3){ vec3_dot(piece->axes.fwd, v), vec3_dot(piece->axes.left, v),
                   vec3_dot(piece->axes.up, v) };
}
static inline Vec3 wood_to_piece(const WoodPiece *piece, Vec3 p) {
    return wood_along_piece(piece, vec3_sub(p, piece->at));
}
/* corner i of what is left of a face, as in village.glsl */
static inline Vec3 face_part_corner(const FacePart *of, int32_t i) {
    const Vec3 *c = of->face.corner;
    const float across = of->part[i].x;
    return vec3_lerp(vec3_lerp(c[0], c[1], across), vec3_lerp(c[2], c[3], across), of->part[i].y);
}

/* for the files of this module */
typedef struct { /* along the axes of the piece */
    Plane plane;
    const Vec3 *reached; /* where the blade was in it */
    int32_t count;
    float breaks_m; /* so far beyond these places a board breaks along with it; 0: as wood does */
} WoodPlane;
typedef struct { /* what brings a part that comes loose to fall; from Wood.origin */
    Vec3 at, push_ns;
} WoodShove;
/* a prop as it was built becomes a piece that stands fast: its number */
int32_t wood_take_prop(Wood *wood, const WoodAround *around, int32_t prop);
/* puts what a piece was split into in its place; true: a part of it still stands fast */
bool wood_leave_parts(Wood *wood, int32_t number, WoodPiece *parts, int32_t count,
                      const WoodShove *shove, const WoodAround *around);
/* Something of wood or straw that was never a prop comes loose; the places of its faces count from
 * built->at in the world */
WoodPiece *wood_drop(Wood *wood, const VillageLook *built, Timber timber, Colliders *colliders);
/* the same, on fire */
WoodPiece *wood_drop_burning(Wood *wood, const VillageLook *built, Timber timber,
                             Colliders *colliders);
/* Wood.origin is near `foot` from now on. What lies far off is asleep by then and goes along. */
void wood_count_from(Wood *wood, Vec3 foot);
/* A paper door as a piece that stands in its grooves; the places of its faces count from its upper
 * left corner, built->at in the world. door: as in WoodPiece; along: unit, level */
void wood_stand_door(Wood *wood, const VillageLook *built, Timber timber, int32_t door, Vec3 along,
                     Colliders *colliders);
/* a part of that door still stands there and covers a place in the world */
bool wood_door_is_there(const Wood *wood, int32_t door, Vec3 at);
/* all that is left of it is so black from its burning paper, 0..1 */
void wood_char_door(Wood *wood, int32_t door, float black);
/* the drag of a blade that has paid so much */
WoodShove wood_shove_by(Vec3 blade_mps, Vec3 at, float energy_j);
/* the blow that is in this piece already, or a new one */
WoodBlow *wood_blow_through(Wood *wood, int32_t piece);
/* for the light round the cut faces of a tree, and the sound: a blow that went through at once */
void wood_note_cut(Wood *wood, int32_t piece, Vec3 at, float energy_j);
/* felled, and not its stump */
static inline bool wood_is_trunk(const WoodPiece *piece) {
    return piece->tree.is_there && !piece->is_fast;
}
/* each trunk that lies or falls, where the edge went through it in this step */
void wood_log_feel_blade(Wood *wood, const WoodAround *around);
/* The lowest places of a trunk without boughs, from Wood.origin: it is round, and its corners are
 * not. up: the way out of the ground. 0 of them: its corners will do. */
#define WOOD_LOG_PLACES (2 * FELLED_TRUNK_MAX)
int32_t wood_log_lowest(const WoodPiece *piece, Vec3 up, Vec3 out[WOOD_LOG_PLACES]);
/* a trunk ahead of her that lies so low that she has to stoop for it: how far off, and how high it
 * is over her feet; 0, 0: none */
Vec2 wood_log_ahead(const Wood *wood, Vec3 her, Vec2 ahead);
/* once a step before the short ones, in each of them, and once after them */
void wood_water_look(Wood *wood, WoodPiece *piece, const WoodAround *around);
void wood_water_push(WoodPiece *piece, float dt_s);
void wood_water_end_step(Wood *wood, WoodPiece *piece);
/* it was never cut through */
bool wood_tree_stands(const Wood *wood, const Trees *trees, int32_t tree);
/* parts the trunk there: a stump and what falls; of `cut` only at and normal count */
void wood_fell_tree(Wood *wood, const WoodAround *around, int32_t tree, const BladeThrough *cut);
/* a tree that stands becomes a piece that stands, uncut: its number */
int32_t wood_take_tree(Wood *wood, const WoodAround *around, int32_t tree);
/* false: what is cut is no tree */
bool wood_tree_feel_blade(Wood *wood, const WoodAround *around, const BladeThrough *cut);
/* her way out from under a trunk that comes down over her; 0: she is not under it */
Vec2 wood_tree_way_off(const Wood *wood, const WoodPiece *piece, Vec3 her);
/* in each short step, and once after them */
typedef struct { /* solid things that do not move, from Wood.origin */
    const Shape *all;
    int32_t count;
} WoodWalls;
void wood_crown_feel(WoodPiece *piece, Vec3 origin, const WoodAround *around, WoodWalls walls,
                     float dt_s);
void wood_crown_end_step(Wood *wood, WoodPiece *piece, Vec3 spin_before, float dt_s);
/* rad/s, along the axes of the world */
Vec3 wood_spin_of(const WoodPiece *piece, Vec3 momentum);
/* turns: the push times its lever, kg m^2 / s */
void wood_push(WoodPiece *piece, Vec3 impulse_ns, Vec3 turns);
/* The pieces a cut leaves, where they are; at most `max`. Less than two: it holds together. */
int32_t wood_split(const WoodPiece *from, const WoodPlane *cut, WoodPiece *out, int32_t max);
/* After its faces are set: mass, middle, sides and corners. The middle becomes its `at`. */
void wood_weigh(WoodPiece *piece);
void wood_fall_step(Wood *wood, const WoodAround *around, float dt_s);
void wood_tell(Wood *wood, const WoodKnock *knock);
/* of the posts `old`, on which the whole thing stood, so much as this piece still fills */
void wood_stand_blocks(const Wood *wood, WoodPiece *piece, const ColliderId *old, int32_t count,
                       Colliders *colliders);
void wood_add_block(WoodPiece *piece, const Shape *block, Colliders *colliders);
/* for a new piece; the oldest goes when there is no room */
WoodPiece *wood_next_place(Wood *wood, Colliders *colliders);
/* What lies is a floor of low posts for her; they are taken away when it moves again. */
void wood_lay_blocks(const Wood *wood, WoodPiece *piece, const WoodAround *around);
void wood_take_blocks(WoodPiece *piece, Colliders *colliders);
#endif
