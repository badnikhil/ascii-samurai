/* hero: what moves her. It turns the keys into a velocity that a person of 55 kg could have: her
 * feet push her over the ground, and no push is stronger than what the ground holds. Starting,
 * stopping, curves, slopes and sliding all follow from that one limit.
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
#define HERO_SPRINT_AFTER_S 2.0f /* of holding the run key on her way */

typedef struct {
    HeroPace pace;
    float run_held_s;
    Vec2 vel_mps;    /* at the end of the last step */
    Vec2 accel_mps2; /* these: see HeroMotion */
    float facing_rad, heading_rad, turn_radps;
} Hero;

typedef struct { /* what she stands on, borrowed for a step */
    const Terrain *terrain;
    const SurfaceQuery *surface;
} HeroFooting;

void hero_init(Hero *hero); /* the paces above, facing east */
void hero_stand_still(
    Hero *hero); /* put somewhere at once: only her pace and which way she faces stay */
/* the keys of a step become the velocity of `body`, before entity_step */
void hero_step_control(Hero *hero, Entity *body, const Input *in, const HeroFooting *footing,
                       float dt_s);
/* at the end of the step, when nothing moves her any more */
void hero_note_motion(Hero *hero, const Entity *body, float dt_s);
HeroMotion hero_motion(const Hero *hero, const Entity *body);
uint32_t hero_hash(const Hero *hero);

/* How her pace depends on the slope along her way, rise over run: 1 on the level. */
float hero_slope_factor(float slope);

/* Her body among the others. BODY_NONE for an entity that is no upright capsule, wider than it is
 * tall: then she meets none. */
BodyId hero_body_add(Bodies *bodies, const Entity *hero);
void hero_body_carry(Bodies *bodies, BodyId id, const Entity *hero, float dt_s);
/* After bodies_step: what she met has pushed her as hard as she pushed it. Then her step is taken
 * again from `before`, as she stood before entity_step, along the way that left her. Only sideways:
 * up and down her feet hold her. */
void hero_body_feel(const Bodies *bodies, BodyId id, Entity *hero, const Entity *before,
                    const EntitySurroundings *around, float dt_s);
#endif
