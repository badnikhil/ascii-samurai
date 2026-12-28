/* village: the houses, fences, plots and racks of the fishing and farming village of an island, and
 * where they stand: along the paths of the map (biomes.h), on ground that is level enough, each of
 * its own size and turned its own way, all from the seed. Worked out once and never changed, so a
 * save needs no more than the seed.
 *
 * A house has axes of its own: x along its front, y towards its back, so that a house with a turn
 * of 0 looks south; heights are metres in the world. Its walls stand on posts one HOUSE_BAY_M
 * apart, and between two posts is a bay: a wall, a door, or paper. Nobody goes in yet. */
#ifndef VILLAGE_H
#define VILLAGE_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "colliders.h"
#include "grass.h"
#include "hanging.h"

#define HOUSE_BAY_M 1.82f /* one ken: six feet of 0.303 m, the module of the old houses */
#define HOUSE_BAYS_MAX 8
#define HOUSE_WALL_THICK_M 0.12f
#define VILLAGE_HOUSES_MIN 8 /* on every island that has been tried */
#define VILLAGE_HOUSES_MAX 12
#define VILLAGE_LARGE 2
#define VILLAGE_STORES_MAX 3
#define VILLAGE_BUILDINGS_MAX (VILLAGE_HOUSES_MAX + VILLAGE_STORES_MAX)
#define VILLAGE_PLOTS_MAX 7
#define VILLAGE_HANGINGS_MAX 48
#define VILLAGE_RACKS_MAX 4
#define HOUSE_BARRELS_MAX 3
#define HOUSE_DOOR_UP_M 1.88f    /* the head of its doors, over the floor */
#define HOUSE_LOW_BOARD_M 0.34f /* of a paper door: the paper begins over it */
#define HOUSE_STEP_UP_M 0.21f
#define HOUSE_STEP_DEEP_M 0.36f
#define HOUSE_STEP_HALF_M 0.62f
#define VILLAGE_PROPS_MAX 256 /* mostly the panels of fences */
#define VILLAGE_POSTS_MAX 8
#define VILLAGE_POST_UP_M 2.35f
#define VILLAGE_POST_HALF_M 0.05f
#define VILLAGE_POST_ARM_M 0.50f /* from the post out to where its lantern hangs */
#define VILLAGE_POST_HOOK_M (VILLAGE_POST_UP_M - 0.12f) /* under the arm, over the ground */
#define VILLAGE_LANTERN_CORD_M 0.14f
#define VILLAGE_LANTERN_TALL_M 0.48f
#define VILLAGE_TARGET_UP_M 1.05f /* the middle of a straw target */
#define VILLAGE_TARGETS 3
#define VILLAGE_FENCES_MAX (VILLAGE_PLOTS_MAX * 5)
#define VILLAGE_SQUARE_M 6.5f /* so far round the middle nothing is built but the well */
#define VILLAGE_REACH_M 48.0f /* everything of it lies within */
#define VILLAGE_YARD_M 2.8f   /* before the front of a house: no other is built there */

typedef struct { /* a rectangle on the ground */
    Vec2 at_m, half_m;
    float turn_rad;
} Plot;

typedef enum { HOUSE_FARM, HOUSE_LARGE, HOUSE_STORE } HouseKind;
typedef enum { WALL_FRONT, WALL_RIGHT, WALL_BACK, WALL_LEFT, WALL_COUNT } HouseWall;
typedef enum {
    BAY_PLASTER,
    BAY_BOARDS,
    BAY_PAPER, /* sliding doors of paper, lit from inside at night */
    BAY_DOOR   /* a sliding door of boards: the way in */
} BayKind;

typedef struct {
    HouseKind kind;
    Plot walls;                              /* the outer faces of its walls */
    int32_t bays_x, bays_y;                  /* along the front, and from front to back */
    uint8_t bay[WALL_COUNT][HOUSE_BAYS_MAX]; /* a BayKind each, from left to right from outside */
    float ground_m;                          /* the lowest ground under it */
    float floor_m, wall_top_m;
    float roof_rise;    /* metres up for each metre in */
    float roof_thick_m; /* its top lies so much over wall_top_m above the walls */
    float eave_out_m;   /* how far the roof goes past the walls */
    float gable_in_m;   /* so far in from the ends the roof slopes to all four sides; from there on
                           the ends are upright walls: 0 for a plain gabled roof */
    float veranda_m;    /* how deep the open floor before the front is; 0: none */
    bool has_smoke;     /* a fire on the hearth by day */
    int32_t door;       /* the bay of the front with the way in */
    uint32_t seed;      /* of all that is only for the eye */
} House;

typedef struct { /* a wall as one sees it from outside: left to right along it, on the axes of the house */
    Vec2 left, along, out;
    int32_t bays;
    float bay_m;
} HouseLine;

typedef struct {       /* what stands round a house, on its axes; heights in the world */
    Vec2 steps_from_m; /* the middle of the door at the edge of the open floor; from there each step
                          is HOUSE_STEP_DEEP_M farther out and HOUSE_STEP_UP_M lower */
    int32_t step_count;
    bool has_wood;            /* a stack of firewood along one end */
    Vec2 wood_low, wood_high; /* its corners */
    float wood_top_m;
    Vec2 barrels[HOUSE_BARRELS_MAX];
    float barrel_half_m[HOUSE_BARRELS_MAX], barrel_tall_m[HOUSE_BARRELS_MAX]; /* over the ground */
    int32_t barrel_count;
} HouseParts;

typedef struct {
    Vec2 from_m, to_m;
} Fence;

typedef struct { /* a paper lantern on the arm of a post */
    Vec2 foot_m;
    float arm_rad; /* the way of the arm, from east to north */
    int32_t prop;  /* the same post as one of Village.props */
} LanternPost;

typedef enum {
    BY_THE_WELL,   /* at at_m on the axes of the well */
    BY_THE_GATE,   /* at at_m on the axes of the torii: x along it, y along the way through; it is
                      left out where it would stand on a path */
    NEAR_THE_WELL, /* on that side of it where the paths leave the most room */
    ON_THE_SQUARE  /* where the paths leave the most room, along the nearest one */
} PropPlace;

struct Site3; /* village_faces.h */
typedef struct { /* a small still thing: a row of VILLAGE_PROPS in village_props.c */
    const char *name;
    void (*add_faces)(struct Site3 *site); /* its shape; 0, 0, 0 is the ground under its middle */
    Vec2 half_m;                           /* of the ground it takes; the long side is x */
    float tall_m;                          /* it is solid up to there */
    PropPlace place;
    Vec2 at_m;      /* BY_THE_WELL and BY_THE_GATE only */
    float turn_rad; /* against what it stands by */
    float free_m;   /* no house, plot or rack comes nearer; at 0 they only do not stand on it */
    bool is_seat;   /* two villagers can sit on it, looking out at its front (-y) */
    Timber timber;  /* a blade cuts it; all 0: it stops the blade. Its shape is closed boards and
                       beams (add_board, add_beam, add_round_beam), and what stands fast goes at
                       least WOOD_FAST_M into the ground (wood.h) */
} VillageProp;
extern const VillageProp VILLAGE_PROPS[]; /* one of each, where its row says */
extern const int32_t VILLAGE_PROP_COUNT;
/* many of each, where the fences and the lanterns are */
extern const VillageProp VILLAGE_FENCE_PANEL, VILLAGE_LANTERN_POST, VILLAGE_STRAW_TARGET, VILLAGE_TRUNK;

typedef struct {
    const VillageProp *what;
    Plot plot;
    ColliderId first_collider, end_collider;
    float up_m; /* its foot, over the ground: on others of its kind */
} PlacedProp;

typedef struct Village {
    bool is_there;
    Vec2 middle_m;
    House houses[VILLAGE_BUILDINGS_MAX]; /* the large ones first, the storehouses last */
    int32_t house_count;                 /* with the storehouses */
    int32_t store_count;
    Plot plots[VILLAGE_PLOTS_MAX]; /* of vegetables, rows along x */
    int32_t plot_count;
    Plot racks[VILLAGE_RACKS_MAX]; /* where fish dries, poles along x */
    int32_t rack_count;
    Fence fences[VILLAGE_FENCES_MAX];
    int32_t fence_count;
    bool has_well;
    Plot well;
    PlacedProp props[VILLAGE_PROPS_MAX];
    int32_t prop_count;
    bool has_torii;
    Plot torii;                              /* the way goes through along y */
    LanternPost posts[VILLAGE_POSTS_MAX]; /* village_posts.h */
    int32_t post_count;
    Hanging hangings[VILLAGE_HANGINGS_MAX];
    int32_t hanging_count;
    ColliderId first_collider, end_collider; /* its own: from the first up to the end */
} Village;

/* Lays the village out round PLACE_VILLAGE; on land without a map there is none. */
void village_make(Village *village, MappedLand land, uint32_t seed);
/* After village_make: curtains before doors, banners at the torii, before the large houses and
 * along the way between torii and square, a fence behind the last two of these, the rope of the torii, washing behind the farms,
 * a tent. */
void village_hang_cloth(Village *village, MappedLand land);
/* Whatever stands there becomes solid. It is drawn as plain posts in the flat views. */
void village_add_colliders(Village *village, const Terrain *terrain, Colliders *colliders);
/* the same for props that were added later: from that one of Village.props on */
void village_make_solid(Village *village, int32_t first_prop, const Terrain *terrain,
                        Colliders *colliders);
/* fences on all sides of a plot, with a gap on side `gate`: 0 front, then on to the left as seen
 * from above */
void village_fence_in(Village *village, const Plot *plot, int32_t gate);
/* so many panels as it takes from here to there */
void village_stand_fence(Village *village, Vec2 from_m, Vec2 to_m);
/* one more thing of the table; NULL when there is no room. It is not solid yet. */
PlacedProp *village_add_prop(Village *village, const VillageProp *what, const Plot *plot);
/* no grass under the houses, on the square and between the vegetables */
void village_clear_grass(const Village *village, Grass *grass);

/* whether something of the village stands or is kept within margin_m of a place: for whoever plants
 * trees or puts stones */
bool village_covers(const Village *village, Vec2 at_m, float margin_m);
/* for the picture and for what is solid alike */
HouseParts house_parts(const House *house, const Terrain *terrain);
HouseLine house_line(const House *house, HouseWall wall);
/* the flame of the lamp in its room, on its axes and over its floor: behind the paper in the
 * middle of the front */
Vec3 house_lamp_m(const House *house);
/* where the prop of that name stands; NULL: there was no room for it */
const Plot *village_prop(const Village *village, const char *name);
/* a place on a wall, on the axes of the house; along: -1 .. 1 from its left end as seen from
 * outside */
Vec2 house_wall_at(const House *house, HouseWall wall, float along);
/* That bay is gone: what is left of it is solid up to the floor, and the posts beside it. */
void village_open_bay(const Village *village, const House *house, HouseWall wall, int32_t bay,
                      Colliders *colliders);
/* the height of the top of the roof over a place, -INFINITY where there is none */
float house_roof_m(const House *house, Vec2 at_m);
/* the same at a place on its axes; past the eaves its slopes go on */
float house_slopes_m(const House *house, Vec2 local_m);

static inline bool village_owns(const Village *village, ColliderId id) {
    return id >= village->first_collider && id < village->end_collider;
}

/* between the axes of a plot and the world */
Vec2 plot_to_world(const Plot *plot, Vec2 local_m);
Vec2 plot_to_local(const Plot *plot, Vec2 at_m);
/* how far a place is from a plot; below 0 inside */
float plot_gap(const Plot *plot, Vec2 at_m);
/* between the highest and the lowest ground under it, and both when out_low is there */
float plot_drop(const Terrain *t, const Plot *plot, float *out_low, float *out_high);
/* whether a house may stand in such country */
bool can_be_built_on(Biome biome);
/* no river, pond or sea between the two places */
bool is_on_one_bank(const Biomes *map, Vec2 middle, Vec2 at);
/* whether two plots, the first grown by margin_m, share any ground */
bool plots_meet(const Plot *a, const Plot *b, float margin_m);
#endif
