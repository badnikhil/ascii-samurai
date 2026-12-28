/* villagers: the people of the island. An old man with a stick, a woman with a basket on her back
 * and a farmer with a carrying pole stand, look about, work a little and walk along the paths. They
 * walk as she does (hero_gait) on bodies of their own, make room, turn their heads to her, bow when
 * she bows, step back when the sword is out and keep away from fire (villager_fire.h).
 *
 * In the pool of bodies each is a capsule that is carried, as she is: whoever runs into one gives
 * and gets the push that their masses ask for, and he stumbles until his feet have caught it.
 * Nobody can be hurt: the blade passes by whatever is carried.
 *
 * Far from her they sleep; when she comes back the time is made up for in one go. */
#ifndef VILLAGERS_H
#define VILLAGERS_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "flames.h"
#include "hero_bow.h"
#include "hero_gait.h"
#include "lamp_orders.h"
#include "rng.h"
#include "village_ways.h"
#include "world.h"

#define VILLAGERS_MAX 12
#define VILLAGER_BASKET_FILLS 6 /* so many rounds in the plots */
#define VILLAGER_BASKETS 2 /* at the ends of the farmer's pole */

typedef enum { VILLAGER_ELDER, /* each with a build, a walk and a day of its own */
               VILLAGER_WOMAN, VILLAGER_FARMER,
               VILLAGER_GRANDMOTHER, VILLAGER_BROAD, VILLAGER_CHILD, VILLAGER_KINDS } VillagerKind;

typedef enum {
    VILLAGER_STANDS, /* and looks about */
    VILLAGER_WORKS,
    VILLAGER_WALKS,
    VILLAGER_BACKS_OFF, /* from the drawn sword */
    VILLAGER_FEARS_FIRE,
    VILLAGER_STUMBLES
} VillagerDoes;

typedef enum { /* what somebody has in his hands or on his back */
    TOOL_NONE,
    TOOL_STICK,
    TOOL_PACK,
    TOOL_POLE, /* over a shoulder, with a load at each end */
    TOOL_BROOM,
    TOOL_TAPER, /* a pole with a small flame at its end */
    TOOL_SNUFFER, /* the same pole with a small cap */
    TOOL_PAIL, /* of water, in one hand (villager_pails.h) */
    TOOL_KINDS
} VillagerTool;

typedef enum {
    DUTY_HOME,
    DUTY_SWEEP,
    DUTY_WATER,
    DUTY_TEND,
    DUTY_REST,
    DUTY_LAMPS,
    DUTY_PLAY, /* from here on it is no work */
    DUTY_BELL, /* he strikes it, on the last night of the year */
    DUTY_TALK, /* with somebody on the square, and between two talks an errand */
    DUTY_WATCH /* the fireworks, from the street or the shore */
} VillagerDuty;

typedef enum {
    DAY_NONE,   /* he lives nowhere and walks his path */
    DAY_INSIDE, /* at home; nobody sees him */
    DAY_OUT,    /* from the room to the foot of the steps */
    DAY_WAY,    /* from node to node */
    DAY_THERE,  /* the last steps to the spot, and what he does there */
    DAY_IN      /* up the steps and through the door */
} DayStage;

typedef struct { /* villager_day.c */
    DayStage stage;
    VillagerDuty duty;
    int32_t home, spot, node; /* of VillageWays: his home, where he goes, by which node */
    int32_t round;            /* so many times he has done his duty since it began */
    float left_s;             /* until he goes on, where he is */
    float door;               /* 0 shut .. 1 open: the door of his house */
    float sit;                /* 0 stands .. 1 sits */
    float hand;               /* 0 .. 1: it is on the door, at `grip` */
    Vec3 grip;
    float cover;              /* 0 on her back .. 1 over her head: the basket, in the rain */
    float hauls;              /* 0 .. 1: at the rope of the bell; set by whoever steps that */
    float speaks;             /* 0 .. 1: he has the word, and his hand is in it */
    float greet_s;            /* until he bows again to her when she passes */
    float gone_s;             /* so long he has looked at what he came for and found cut down */
    int32_t found_gone;       /* as VillageSpot.needs_prop: he does not go there again */
    float stuck_s, gap_m;     /* so long no nearer than that to where he goes */
    bool shelters, runs;
    bool cape; /* of straw: he works on in the rain */
    bool lights; /* the lanterns, in the evening */
} VillagerDay;

typedef struct {
    const Vec2 *points; /* borrowed for as long as he lives: of Biomes, or a scene's own */
    int32_t count;      /* 0: he stays where he is */
} VillagerPath;

typedef struct {
    VillagerKind kind;
    Vec2 at_m;
    float heading_rad;
    VillagerPath path;
    int32_t house; /* one more than that of Village.houses he lives in; 0: he walks his path */
} VillagerSpawn;

typedef struct {                           /* what he has in his hands; see villager_load.c */
    Vec3 grip, foot, prev_grip, prev_foot; /* of the stick, or the ends of the pole, front first */
    Vec3 lifted;                           /* where the stick left the ground */
    float swing;                           /* 0 it stands .. 1 it comes down */
    float sag_m, prev_sag_m, sag_mps;      /* the ends of the pole under the shoulder */
    float shoulder_z, shoulder_mps;
    Vec3 basket[VILLAGER_BASKETS], prev_basket[VILLAGER_BASKETS]; /* the knot over each */
} VillagerLoad;

typedef struct { /* villager_fire.c */
    float minds_s;    /* so long he still minds a fire; 0: he knows of none */
    float startles_s; /* so long he flinches, before he runs */
    float shields;    /* 0..1: his arms are up before his face, */
    float points;     /* or one is stretched out at the fire */
    float wards;      /* or a hand is held up against the heat */
    float watches_s;  /* since he stopped to look */
    float flares_s;   /* it has just grown: he steps back once this is down to FLARES_FOR_S */
    float calm_cells; /* so many burn, as he is used to */
    float runs_s;     /* since he ran off */
    bool ducks;       /* it was an arrow */
    bool sees, runs;  /* flames, now; from them */
    Vec2 fire_m;      /* the nearest */
    Vec2 way;         /* a unit vector away from it; 0: he is far enough */
    int32_t steps;
} VillagerFright;

typedef struct { /* villager_bell.c */
    float heeds_s; /* so much longer he minds the bell; 0: he does not */
    bool bows;     /* he will */
    Vec3 at;
} VillagerHears;

typedef struct { /* villager_pails.c */
    bool helps;     /* against a fire: his day waits */
    float fill;     /* 0..1 of TOOL_PAIL */
    int32_t stand;  /* of VillageWays.node: there he throws; below 0 he goes to the well */
    Vec3 aim;       /* the place on a roof that he wants to hit */
    float swings_s; /* since he began to throw; 0: he does not */
    float rests_s;  /* until he looks again whether there is something to do, */
    float looks_s;  /* and since he looked whether the way there is free */
} VillagerPail;

typedef struct { /* never copy one: the gait points to the build */
    VillagerKind kind;
    VillagerTool tool;
    VillagerDay day;
    BodyBuild build;
    float own; /* 0..1: what is his own in pace, step and bearing goes by it */
    Entity body, set_out; /* as he began the step */
    BodyId id;
    HeroGait gait;
    VillagerLoad load;
    VillagerPath path;
    int32_t next, along; /* the point he walks to, and +1 or -1 */
    VillagerDoes does;
    float left_s;      /* until he does something else */
    float look_left_s; /* until he looks elsewhere */
    float look_rad;    /* from straight ahead */
    Vec2 vel_mps, accel_mps2;
    float heading_rad, facing_rad, turn_radps;
    VillagerFright fright;
    VillagerHears hears;
    VillagerPail pail;
    HeroBow bow;
    float answer_s; /* until he bows back; below 0 he does not */
    float nod_s, nodded_s; /* left of a nod to somebody he passes; until he nods again */
    int32_t looks_at;      /* one more than another of the villagers, or 0 */
    float watches;  /* 0 .. 1: he looks up at the fireworks, and a child points */
    float stoop;    /* 0 .. 1 of the way down to his work */
    bool on_ground; /* not on the floor of a house, which nothing solid makes */
    bool sleeps;
    float slept_s;
} Villager;

typedef struct {
    Villager all[VILLAGERS_MAX];
    int32_t count;
    Rng rng;
    double calendar_day; /* of the last step: to know a jump of the clock */
    uint32_t lit;        /* a bit for each of Village.posts */
} Villagers;

typedef struct { /* what they see of her */
    Vec3 pos;
    bool is_there, armed, stands;
    bool bows; /* is on her way down */
} HerSigns;

typedef struct { /* what they know of the fireworks */
    bool is_on;     /* everybody is out to see them */
    bool is_in_sky; /* what they look at, a shell or its stars, is at `at` */
    Vec3 at;
} Festival;

typedef struct { /* borrowed for a step */
    EntitySurroundings ground;
    Bodies *bodies;
    HerSigns her;
    const VillageWays *ways;
    const Village *village;
    Flames flames;         /* .grass NULL: nothing can burn */
    struct ThrownWater *water; /* out of their pails; NULL: they do not help */
    const bool *props_cut; /* for each of Village.props: a blade has cut it down; NULL: none */
    Festival festival;
    double calendar_day;
    const HeroWalk *walk; /* recorded, or NULL: they walk by formulas */
    float rain_mm_h;
    float sun_z;       /* 0 at the horizon */
    LampOrders *lamps; /* or NULL */
    double now_s;      /* on their clock */
    float dt_s;
} VillagersAround;

static inline bool villagers_miss(const VillagersAround *around, int32_t needs_prop) {
    return needs_prop > 0 && around->props_cut && around->props_cut[needs_prop - 1];
}

void villagers_init(Villagers *v, uint32_t seed);
/* False when there are VILLAGERS_MAX already or the pool is full. He walks his path; whoever is to
 * live in the village: villager_day_begin. */
bool villagers_add(Villagers *v, const VillagerSpawn *spawn, const VillagersAround *around);
/* the three parts of a step: they decide and go, before bodies_step; what they met pushed them,
 * after it; then their limbs follow */
void villagers_walk(Villagers *v, const VillagersAround *around);
void villagers_feel(Villagers *v, const VillagersAround *around);
void villagers_pose(Villagers *v, const VillagersAround *around);
uint32_t villagers_hash(const Villagers *v);

float villager_mass_kg(VillagerKind kind); /* with what he carries */
#endif
