/* screens: the paper doors of the village once something has gone through one: where it is slit or
 * pierced, how wide that stands open, how wet the paper is, and the fire that eats it. A door that
 * is whole is not here.
 *
 * A door is a leaf half a bay wide in a groove above and one below: a frame, a low board, and over
 * it paper glued on a lattice of thin bars. As wood it is a piece of wood.h, which a blade parts
 * and which falls; the paper is told by tears, which the picture cuts out of it letter by letter.
 *
 * The door of boards by which people come and go is cut by the same rules.
 *
 * Places on a door are metres from its upper left corner as seen from outside: x across, y down. */
#ifndef SCREENS_H
#define SCREENS_H
#include "village.h"

#define SCREENS_MAX 24 /* with one more nothing happens to it */
#define SCREEN_TEARS 8 /* in one door */
#define SCREEN_FRAME_M 0.030f /* the beams round it are so broad and thick */
#define SCREEN_BAR_WIDE_M 0.036f /* a bar of the lattice as the picture draws it */
#define SCREEN_BAR_DEEP_M 0.012f
#define SCREEN_BURNS_DOWN 2.6f /* fire is so much slower downwards; as in screens.glsl */
#define SCREEN_PANES_X 2 /* as paper() in village.glsl divides a door */
#define SCREEN_PANES_Y 4

typedef enum { TEAR_SLIT, TEAR_HOLE, TEAR_FIRE } TearKind;

typedef struct {
    TearKind kind;
    Vec2 from, to;  /* of a slit; a hole or a fire is round `from` */
    float opens_m;  /* a slit stands open so far to each side; how wide a hole or fire is, half */
    float age_s;
} ScreenTear;

typedef struct {
    int32_t house, wall, leaf; /* the leaves of a wall count from the left */
} ScreenPlace;

typedef struct {
    ScreenPlace place;
    Vec3 corner, along, out; /* in the world; the last two unit and level */
    float wide_m;
    bool is_boards; /* the way in: no paper on it, it is only cut */
    ScreenTear tears[SCREEN_TEARS];
    int32_t tear_count;
    float wet;      /* 0..1 */
    Vec2 cut_from, cut_to; /* the blade that is in it now; it is at cut_to */
    bool is_cut_now;
    bool is_stopped; /* it had no more to give */
    uint32_t cut_step; /* of the clock: when it was last in it */
    int32_t cut_tear;  /* of tears, or SCREEN_TEARS */
    float cut_j; /* what that has cost so far */
    int32_t bars_cut, pieces_cut; /* since the start */
} Screen;

typedef struct Screens {
    Screen all[SCREENS_MAX];
    int32_t count;
    uint32_t changed; /* one more with each tear, for the picture */
} Screens;

/* the whole door, no tears; false: a wall is there */
bool screen_at(const Village *village, ScreenPlace place, Screen *out);
int32_t screen_leaves(const House *house, HouseWall wall);
/* its number in the list, where it is put if it is new; -1: there is no room */
int32_t screens_take(Screens *screens, const Screen *door);

/* where a place in the world is on it; z: how far before it */
Vec3 screen_from_world(const Screen *screen, Vec3 at);
Vec3 screen_to_world(const Screen *screen, Vec2 on);

/* J that a blade needs for the straight way from a to b: paper, bars, frame, the low board. How
 * many bars it crosses is added to *bars. */
float screen_costs_j(const Screen *screen, Vec2 a, Vec2 b, int32_t *bars);
/* a new tear; false: the door has all it can have, or it lies in a larger one */
bool screen_tear(Screens *screens, int32_t number, const ScreenTear *tear);
/* tears open, the wet paper sags, fire goes on. rain_mm_h: what blows against it */
void screens_step(Screens *screens, const Village *village, float rain_mm_h, float dt_s);
bool screen_burns(const Screen *screen);
/* the timber of its frame, for mass and cost */
extern const Timber SCREEN_TIMBER;
uint32_t screens_hash(uint32_t hash, const Screens *screens); /* `hash` while there are none */
#endif
