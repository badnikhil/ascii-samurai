/* rope_bridge: a hanging footbridge over a gorge: two foot ropes that carry the planks, two hand
 * ropes above them, and ties from the one to the other. Every rope is a chain of points of mass and
 * of links that pull and never push, made fast to a post on each bank; how it sags, sways, bucks
 * and comes down follows from that alone (XPBD: Macklin, Mueller and Chentanez 2016).
 *
 * rope_bridge.c       the ropes: one step, what is asked of the deck, how a rope parts
 * rope_bridge_site.c  where it hangs, and how it is hung there
 *
 * It knows no Sim: sim_rope_bridge.c hands it her feet, her blade, arrows, the wind and the water.
 * All places are metres from `origin`; along, aside: along the bridge from its first bank, and to
 * the left of that way. */
#ifndef ROPE_BRIDGE_H
#define ROPE_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "colliders.h"
#include "terrain.h"
#include "vec.h"
#include "waterfall.h"

#define BRIDGE_STATIONS 61 /* places along it; a plank at each but the two at the posts */
#define BRIDGE_LINKS (BRIDGE_STATIONS - 1)
#define BRIDGE_TIE_EVERY 2 /* stations */
#define BRIDGE_HALF_WIDE_M 0.55f     /* from its middle to a foot rope; a plank is as long as both */
#define BRIDGE_RAIL_M 1.05f     /* the hand ropes over the foot ropes, at the posts */
#define BRIDGE_PLANK_WIDE_M 0.25f
#define BRIDGE_PLANK_THICK_M 0.035f
#define BRIDGE_DECK_UP_M 0.05f  /* the top of a plank over the middle of its ropes */
#define BRIDGE_POST_M 0.08f
#define BRIDGE_POST_ASIDE_M 0.84f /* from the middle: the ropes spread towards them, */
#define BRIDGE_POST_BACK_M 0.55f  /* and they stand so far behind the edge: nobody's blade is in their way */
#define BRIDGE_SILL_M 0.28f /* the deck begins so high over the bank, on a sill between the posts; */
#define BRIDGE_STEPS_M 0.50f /* so far before it two steps lead up to it */
#define BRIDGE_SAYS 16

typedef enum { ROPE_FOOT_LEFT, ROPE_FOOT_RIGHT, ROPE_HAND_LEFT, ROPE_HAND_RIGHT, BRIDGE_ROPES } BridgeRope;
#define BRIDGE_NODES (BRIDGE_ROPES * BRIDGE_STATIONS)

typedef enum {
    BRIDGE_CREAKS, /* a rope works on its post under a load that changes */
    BRIDGE_TWANGS, /* a rope parts */
    BRIDGE_CLATTERS, /* a plank strikes the ground */
    BRIDGE_SPLASHES  /* one goes into the water: heard as any splash. hard: how fast, m/s */
} BridgeSound;

typedef struct { /* for the ears */
    BridgeSound what;
    Vec3 at;    /* in the world */
    float hard; /* 0..: of 1 it is as in the table of its sound */
} BridgeSay;

typedef struct RopeBridge {
    bool is_there;
    Vec3 origin;       /* between the posts of the first bank, on the ground */
    Vec2 along, aside; /* unit */
    float span_m, water_m; /* water_m: the surface below, from origin.z */
    float bank_m[2]; /* the ground before the steps, from origin.z: here and on the other bank */
    Vec2 stream; /* from the origin: the middle of the water under it */

    Vec3 pos[BRIDGE_NODES], prev[BRIDGE_NODES], vel[BRIDGE_NODES];
    Vec3 push_n[BRIDGE_NODES]; /* on each in the coming step; 0 after it */
    float lightness[BRIDGE_NODES]; /* 1 / kg; 0: made fast to its post */
    float rest_m[BRIDGE_ROPES][BRIDGE_LINKS], tie_m[2][BRIDGE_STATIONS];
    float pulls_n[BRIDGE_ROPES][BRIDGE_LINKS]; /* the pull in each link, eased */
    float chars[BRIDGE_ROPES][BRIDGE_LINKS];   /* 0..1: fire has got so far through it */
    bool parted[BRIDGE_ROPES][BRIDGE_LINKS];
    bool tie_gone[2][BRIDGE_STATIONS], plank_gone[BRIDGE_STATIONS];
    float loosens_s[BRIDGE_STATIONS]; /* so long until its lashings slip off; 0: they hold */
    bool tears[BRIDGE_STATIONS]; /* in this step: whoever owns the wood takes it from here */
    bool is_whole; /* no rope has parted */
    bool is_down;  /* both foot ropes have, at one place or another: nothing carries anybody */
    float heard_n[2][2];   /* the pull at each post, as it last creaked: [bank][side] */
    BridgeSay says[BRIDGE_SAYS]; /* a ring */
    uint32_t said;
    uint32_t steps;
    float step_s; /* the last one took so long */
} RopeBridge;

typedef struct { /* she on it: sim_rope_bridge.c */
    bool is_on;
    Vec3 came_from;   /* where she was before the deck took her along in this step */
    float reach;      /* 0 her arm is her own .. 1 her hand is on the rope */
    int32_t side;     /* a Side: which hand, */
    int32_t rope;     /* and on which rope */
    float steadies_s; /* so long she still holds on */
    float aims_m;     /* so far ahead of her is the rope that her next cut goes for; 0: none; */
    float from_m;     /* and from so far she cuts it */
    bool has_cut;     /* one rope for each stroke: it takes the swing out of the blade */
    float lands_n, falls_mps; /* she has come down on it: so hard it still presses; how fast she falls */
} BridgeWalk;

typedef struct { /* what a step reads; borrowed */
    const Terrain *terrain;
    Vec2 wind_mps;   /* over the gorge */
    Vec2 stream_mps; /* of the water under it */
} BridgeAround;

typedef struct { /* a place on the deck, as it moves with it */
    int32_t station; /* between this one and the next */
    float on;        /* 0..1 of the way there */
    float side;      /* -1 on the right foot rope .. 1 on the left one */
} DeckPlace;

/* the best crossing of the gorge below the waterfall; false: there is none */
bool rope_bridge_find(RopeBridge *bridge, MappedLand land, const Waterfall *fall);
/* hangs it there, at rest, and its posts among what is solid */
void rope_bridge_hang(RopeBridge *bridge, const Terrain *terrain, Colliders *colliders);
void rope_bridge_step(RopeBridge *bridge, const BridgeAround *around, float dt_s);

/* the deck under a place in the world that is no more than half a metre above or below it; false:
 * there is none, or it hangs too steeply to stand on. bridge: may be NULL */
bool rope_bridge_deck_at(const RopeBridge *bridge, Vec3 at, DeckPlace *out);
/* where such a place is now, and how fast it goes */
Vec3 rope_bridge_deck_point(const RopeBridge *bridge, DeckPlace place);
Vec3 rope_bridge_deck_mps(const RopeBridge *bridge, DeckPlace place);
/* the height of the deck, or of the steps before it, or -INFINITY */
float rope_bridge_floor_m(const RopeBridge *bridge, Vec3 at);
/* on what lies there, N; until the next step */
void rope_bridge_press(RopeBridge *bridge, DeckPlace place, Vec3 force_n);

/* a rope parts at that link, and its ends fly apart */
void rope_bridge_part(RopeBridge *bridge, int32_t rope, int32_t link);
void rope_bridge_tear(RopeBridge *bridge, int32_t station); /* that plank comes loose */
uint32_t rope_bridge_hash(uint32_t hash, const RopeBridge *bridge); /* `hash` itself without one */

/* between the files of the bridge: what each node weighs, with the planks it has; and the ropes for a
 * step in which their swinging dies away by rubs_per_s, with nothing that parts or is heard */
void rope_bridge_weigh(RopeBridge *bridge);
void rope_bridge_move(RopeBridge *bridge, const BridgeAround *around, float rubs_per_s, float dt_s);

static inline bool rope_is_foot(int32_t rope) {
    return rope == ROPE_FOOT_LEFT || rope == ROPE_FOOT_RIGHT;
}
static inline int32_t bridge_node(int32_t rope, int32_t station) {
    return rope * BRIDGE_STATIONS + station;
}
static inline Vec3 rope_bridge_node_at(const RopeBridge *bridge, int32_t node, float alpha) {
    return vec3_add(bridge->origin, vec3_lerp(bridge->prev[node], bridge->pos[node], alpha));
}
/* from the end of a rope to its post, level; bank: 0, 1; side: 0 the left one */
Vec3 rope_bridge_to_post(const RopeBridge *bridge, int32_t bank, int32_t side);
/* a place seen from above */
static inline Vec2 bridge_on_map(Vec3 at) {
    return (Vec2){ at.x, at.y };
}
/* along, aside and up from the origin, as a place from it */
static inline Vec3 rope_bridge_axes(const RopeBridge *bridge, Vec3 p) {
    return (Vec3){ bridge->along.x * p.x + bridge->aside.x * p.y,
                   bridge->along.y * p.x + bridge->aside.y * p.y, p.z };
}
#endif
