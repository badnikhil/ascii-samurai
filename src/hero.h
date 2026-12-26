/* hero: what moves her. It turns the keys into a velocity that a person of 55 kg could have: her
 * feet push her over the ground, and no push is stronger than what the ground holds. Starting,
 * stopping, curves, slopes and sliding all follow from that one limit. A key that is only tapped is
 * one short step, or a turn on the spot when it points behind her. Rock that her shoes would not
 * hold on is a wall to her: she goes along it, or stands before it.
 *
 * It says how fast she goes; where that takes her, around posts, along deep water, onto blocks, is
 * entity_step's. In the pool of bodies she is a capsule that is carried along and gives way by her
 * mass. In the air nothing pushes her. */
#ifndef HERO_H
#define HERO_H
#include <stdint.h>

#include "bodies.h"
#include "hero_motion.h"
#include "input.h"
#include "surface.h"
#include "terrain.h"
#include "vec.h"
#include "world.h"

#define HERO_RADIUS_M 0.22f
#define HERO_HEIGHT_M 1.65f
#define HERO_MASS_KG 55.0f

typedef struct {
    HeroPace pace;
    float run_again_s; /* so much longer a second press of the run key means a sprint */
    bool sprints;
    Vec2 key;        /* the way of the keys in the last step */
    Vec2 step_to;    /* the way of the step she has begun, a unit vector or 0 */
    float step_m;    /* and how long it is */
    bool faces_on;   /* it does not turn her */
    Vec2 called;     /* see hero_take_step; 0 at the end of a step */
    float step_mps;  /* and how fast, when she was asked for it */
    Vec2 kept_off;   /* see hero_keep_off; 0 at the end of a step */
    float walked_m;  /* since she last stood, or along the step she was asked for */
    Vec2 bow_to;     /* the side of her last bow, a unit vector; 0 before the first */
    bool bows;       /* is turning about from a run */
    Vec2 vel_mps;    /* at the end of the last step */
    Vec2 accel_mps2; /* these: see HeroMotion */
    float facing_rad, heading_rad, turn_radps;
    float about_rad, about_s; /* hero_about.h: the whole turn she is in, to the left above 0, or 0;
                                 since when */
    Vec2 wants_mps;           /* what the keys ask of her, before anything bars it */
    Vec2 strives;             /* see HeroMotion */
} Hero;

typedef struct { /* what she stands on, borrowed for a step of dt_s */
    const Terrain *terrain;
    const SurfaceQuery *surface;
    float dt_s;
    float grass_m; /* so high it stands before her legs */
    const Colliders *colliders;
    float water_m; /* and so deep the water she wades through */
    float load_n;  /* what falling water presses on her with */
    Vec2 stream_mps; /* and how that water runs */
} HeroFooting;

typedef struct { /* her capsule in the pool */
    Bodies *bodies;
    BodyId id;
} HeroBody;

typedef struct { /* what her step began from, to take it again */
    Entity before;
    EntitySurroundings around;
    float dt_s;
} HeroSetOut;

void hero_init(Hero *hero); /* the paces above, facing east */
void hero_stand_still(
    Hero *hero); /* put somewhere at once: only her pace and which way she faces stay */
/* Something else than the keys asks for one step, `way` long, before hero_step_control: she takes
 * it at that pace, sideways or backwards without turning. A key held goes first. Asked again in the
 * next step, `way` is what is left of it. */
void hero_take_step(Hero *hero, Vec2 way, float pace_mps);
/* In this step the keys do not bring her further along `into`, a unit vector. */
void hero_keep_off(Hero *hero, Vec2 into);
/* so far she still goes without a key, where the ground holds */
float hero_coast_m(float speed_mps);
/* the keys of a step become the velocity of `body`, before entity_step */
void hero_step_control(Hero *hero, Entity *body, const Input *in, const HeroFooting *footing);
/* at the end of the step, when nothing moves her any more */
void hero_note_motion(Hero *hero, const Entity *body, float dt_s);
HeroMotion hero_motion(const Hero *hero, const Entity *body);
uint32_t hero_hash(const Hero *hero);

/* The slope her feet have to hold her on, rise over run to the east and to the north: that over
 * half a metre around her, and level when she stands on something. */
Vec2 hero_slope_under(const Terrain *terrain, Vec3 pos);
/* How her pace depends on the slope along her way, rise over run: 1 on the level. */
float hero_slope_factor(float slope);
/* And on the steps she takes, over the slope of the flight: their height costs the time it takes to
 * lift her, on top of that for the way. */
float hero_steps_factor(float slope);
/* and on the grass she wades through: 1 without any */
float hero_grass_factor(float grass_m);

/* Her body among the others. BODY_NONE for an entity that is no upright capsule, wider than it is
 * tall: then she meets none. */
BodyId hero_body_add(Bodies *bodies, const Entity *hero, float mass_kg);
void hero_body_carry(HeroBody body, const Entity *hero, float dt_s);
/* After bodies_step: what she met has pushed her as hard as she pushed it. Then her step is taken
 * again from where she set out, along the way that left her. Only sideways: up and down her feet
 * hold her. */
void hero_body_feel(HeroBody body, Entity *hero, const HeroSetOut *from);
#endif
