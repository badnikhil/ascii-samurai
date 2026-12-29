/* archery: she and her longbow. She wears it on her back beside a quiver. One key takes it in her
 * left hand. The throw key, held: her right hand fetches an arrow over her shoulder, sets it on the
 * string and draws, side on to where she aims; let go, it flies, the faster the farther it was
 * drawn. The interact key holds the arrow's tip into a flame near by, or pulls out an arrow that
 * sticks beside her. In the saddle it is the same: she turns in it, the reins lie on the horse's
 * neck, and she aims off for its speed, which goes with the arrow.
 *
 *   sim_archery.c   the keys, what she does next, where she aims
 *   archery_moves.c where hands, breast and bow go, from one thing she does to the next
 *   archery_pose.c  her body: the bow is where her left hand is, the string where her right one is
 *   yumi.h          the bow itself; arrows.h, sim_arrows.h the arrows once they are off */
#ifndef ARCHERY_H
#define ARCHERY_H
#include <stdbool.h>
#include <stdint.h>

#include "glide.h"
#include "hero_gait.h"
#include "input.h"
#include "yumi.h"

struct Sim;

typedef enum {
    ARCHERY_AWAY,    /* the bow is on her back */
    ARCHERY_TAKES,   /* it from there */
    ARCHERY_READY,   /* in her left hand, low; she can walk */
    ARCHERY_FETCHES, /* an arrow out of the quiver */
    ARCHERY_KINDLES, /* its tip is in a flame */
    ARCHERY_SETS,    /* it on the string */
    ARCHERY_DRAWS,   /* and holds it so */
    ARCHERY_LOOSES,  /* until she lowers the bow */
    ARCHERY_PULLS,   /* an arrow out of what it sticks in */
    ARCHERY_PUTS     /* the bow back */
} ArcheryDoes;

#define ARCHERY_TAKE_S 0.75f
#define ARCHERY_REACH_S 0.36f /* of that: until her hand is at the bow */
#define ARCHERY_FETCH_S 0.95f
#define ARCHERY_GRASP_S 0.38f /* of that: until her hand is at the arrow */
#define ARCHERY_KINDLE_S 1.3f
#define ARCHERY_SET_S 0.40f
#define ARCHERY_DRAW_S 0.95f
#define ARCHERY_LOOSE_S 1.25f
#define ARCHERY_PULL_S 1.5f
#define ARCHERY_PULL_GRASP_S 0.6f

typedef struct {
    Glide x, y, z;
} Glide3;

/* her right hand while it is off the string, against her upright breast: metres ahead, left and up
 * from the shoulder to the wrist, and ways: of the fingers, out of the palm, to the side the elbow
 * bends to, and of the arrow in it */
typedef struct {
    Glide3 wrist, fingers, palm, elbow, arrow;
} ArcheryHand;

typedef struct {
    Vec3 mouth, up; /* its open end, and the way the arrows come out */
} QuiverPlace;

typedef struct { /* all glides are per second */
    Glide up;        /* 0 the bow hangs in her hand .. 1 it is where `bow` says */
    Glide side;      /* 0 .. 1: feet and hips stand side on */
    Glide chest;     /* rad: her breast turned to the right, after the hips */
    Glide leans;     /* forward; far down to an arrow that sticks low */
    Glide tips;      /* 0 .. 1: head and hat, out of the way of the string */
    Glide left;      /* 0 her left arm is its own .. 1 it is at the bow */
    Glide in_hand;   /* 0 the bow lies as on her back .. 1 as her hand holds it */
    Glide right;     /* 0 .. 1 the same of her right arm */
    Glide on_string; /* 0 .. 1 */
    Glide string_m;  /* from the grip back to the string */
    Glide turned;    /* rad: after the shot the bow turns round in her loose left hand */
    Glide shuts[SIDE_COUNT]; /* 0 her fingers are open .. 1 closed */
    Glide3 bow;      /* her left wrist from its shoulder: along the shot, right of it and up */
    ArcheryHand hand;
    bool leads_gaze;
} ArcheryPose;

typedef struct Archery {
    bool is_worn; /* zeroed: she has none */
    ArcheryDoes does;
    float since_s;
    bool has_arrow;  /* in her right hand or on the string */
    bool rides;      /* she is in the saddle */
    bool wants_fire; /* the arrow she fetches is for a flame */
    bool has_let_go; /* of the key, before she was drawn far enough */
    float burns_s;   /* so long the tip of that arrow still burns */
    Vec2 aim;        /* unit: where she aimed over the ground as she began */
    bool keys_are_free; /* the walking keys have been up since */
    Vec3 mark;       /* what she aims at, in the world */
    bool has_mark;   /* else it is the ground ahead, and from the saddle it goes along with her */
    Vec2 off_rad;    /* held to the left of it and over it, by the keys */
    Vec3 way;        /* unit: of the arrow, as she aims now */
    Vec3 flame;      /* that she holds the arrow into */
    int32_t pulls;   /* of Arrows.all */
    float watch_s;   /* so long the camera still looks that way, over the ground: */
    Vec2 watched;
    uint32_t shots;
    ArcheryPose pose;
    /* as it is now, and a step ago */
    YumiPlace bow, was_bow;
    float string_m, was_string_m;
    Vec3 nock, was_nock, arrow_way, was_arrow_way; /* of the arrow in her hand */
} Archery;

/* before anything reads the keys: what is left of them for the rest */
Input sim_archery_decide(struct Sim *sim, const Input *in);
/* E would light an arrow: an open flame is in reach */
bool sim_archery_is_by_flame(const struct Sim *sim);
/* from the first reach for an arrow until she lowers the bow: her keys are for the aim */
static inline bool archery_shoots(const Archery *archery) {
    return archery->does >= ARCHERY_FETCHES && archery->does <= ARCHERY_LOOSES;
}
/* before the gait's step, */
void archery_stance(const Archery *archery, HeroStance *stance);
void archery_look(Archery *archery, HeroGait *gait);
/* and after it: her arms, and the bow with them. Returns 0..1: her left hand is busy. */
float archery_arms(Archery *archery, Skeleton *body);
/* after her body is in its place: an arrow that the string has let go of flies */
void sim_archery_step(struct Sim *sim);
/* The way an arrow of that speed has to leave the bow at `from` to get to where she aims; from a
 * horse that runs the speed of the horse comes on top of it. */
Vec3 sim_archery_way(const struct Sim *sim, Vec3 from, float mps);
/* on her back, the feathers beside her right shoulder and clear of the hat */
QuiverPlace archery_quiver(const BodyAxes *chest, Vec3 neck);
/* so far the hat is tipped on her head besides: axis times radians */
Vec3 archery_hat_turn(const Archery *archery, const BodyAxes *head);
/* From the first reach for an arrow until it has struck: the way she shoots, for the camera. */
bool archery_is_watched(const Archery *archery, Vec2 *out_way);
uint32_t archery_hash(uint32_t hash, const Archery *archery); /* `hash` itself without a bow */

/* for sim_archery.c: one step of the pose on its way to what she does */
void archery_pose_step(Archery *archery, const Skeleton *body, float dt_s);
/* so long the string takes from her fingers to where the arrow leaves it */
float archery_string_s(float string_m);
#endif
