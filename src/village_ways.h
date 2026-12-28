/* village_ways: how the people of a village get about in it: places on its ground that one sees from
 * another with nothing in between, the shortest way from each to each over them, rather along the
 * paths than across; and the spots where somebody has something to do. Worked out once from the
 * village and what is solid in it, and never changed. */
#ifndef VILLAGE_WAYS_H
#define VILLAGE_WAYS_H
#include "temple_bell.h"
#include "village.h"

#define WAYS_NODES_MAX 254
#define WAYS_NOWHERE UINT8_MAX
#define WAYS_SPOTS_MAX 128

#define WATCH_PLACES 7 /* of each, at the most */
enum { WATCH_STREET, WATCH_SHORE };

typedef struct { /* of the fireworks; zeroed: there are none */
    bool is_there;
    Vec2 battery_m;
    Vec2 shore_m; /* of the lake, on the side of the village */
} ShowPlace;

typedef enum {
    SPOT_HOME,  /* before the steps of a house; `in` is the place behind its door */
    SPOT_YARD,  /* to sweep */
    SPOT_WELL,  /* to draw water */
    SPOT_PLOT,  /* between the vegetables */
    SPOT_SEAT,  /* a bench, or the edge of a veranda, behind who stands there */
    SPOT_LANTERN, /* `of` is one of Village.posts */
    SPOT_TALK,  /* on the square; `of` is the pair, `in` where the other one stands */
    SPOT_EAVES,   /* dry, with the back to a wall */
    SPOT_BELL,    /* at the rope of the temple bell */
    SPOT_WATCH,   /* to see the fireworks: `of` is WATCH_STREET or WATCH_SHORE */
    SPOT_KINDS
} SpotKind;

typedef struct {
    SpotKind kind;
    Vec2 at_m;         /* where one stands for it, */
    float heading_rad; /* turned that way */
    int32_t node;      /* the end of the way there, a step or two before it */
    int32_t of;        /* the house or the plot; of a bench -1 */
    float seat_m;      /* its height in the world */
    bool is_dry;       /* a roof is over it */
    Vec2 in_m;
    int32_t needs_prop; /* 1 + the one of Village.props that it is of no use without; 0: none */
} VillageSpot;

typedef struct {
    Vec2 node[WAYS_NODES_MAX];
    int32_t node_count;
    uint8_t next[WAYS_NODES_MAX][WAYS_NODES_MAX]; /* on the way from a row to a column */
    VillageSpot spot[WAYS_SPOTS_MAX];
    int32_t spot_count;
} VillageWays;

/* after everything solid is there; without a village nobody gets about */
void village_ways_make(VillageWays *ways, const Village *village, MappedLand land,
                       const Colliders *colliders, const TempleBell *bell,
                       const ShowPlace *show);
/* the node to start from, another than `but`; WAYS_NOWHERE when none leads on to `to` */
int32_t village_ways_nearest(const VillageWays *ways, Vec2 at_m, int32_t to, int32_t but);
/* the n-th spot of a kind, of that house or plot (-1: of any); -1 when there are not so many */
int32_t village_spot_of(const VillageWays *ways, SpotKind kind, int32_t of, int32_t n);

/* the half of its doorway that slides open: its middle and half its breadth on the axes of the
 * house, x along the front */
Vec2 house_doorway(const House *house);
/* how far along the front that half has slid; open: 0..1 */
float house_door_slid_m(const House *house, float open);
#endif
