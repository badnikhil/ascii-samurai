/* temple_bell: a bonsho, a great bell of bronze that has no clapper, and the wooden beam (shumoku)
 * on two ropes that strikes it from outside. The beam is a pendulum that stays level, for its ropes
 * are equally long; the bell is one too, a heavy one, on its hook. Somebody hauls the beam back by a
 * rope and lets go; the rest is weight. The two meet as two bodies do, with a spring-back.
 *
 * Places are on the axes of the tower: x from the bell along the beam, outwards, y to the left of
 * that, z up from the floor of the tower. */
#ifndef TEMPLE_BELL_H
#define TEMPLE_BELL_H
#include <stdint.h>

#include "bell_ring.h"
#include "shock.h"
#include "vec.h"

/* the bell, up from its mouth */
#define BELL_MOUTH_UP_M 0.75f /* over the floor */
#define BELL_HIGH_M 1.55f
#define BELL_LIP_M 0.575f /* half across */
#define BELL_LIP_THICK_M 0.095f
#define BELL_HOOK_UP_M 1.85f
#define BELL_STRIKE_UP_M 0.42f

#define BEAM_LONG_M 2.40f
#define BEAM_HALF_M 0.11f
#define BEAM_ROPES_M 2.0f
#define BEAM_ROPES_APART_M 1.2f
#define BEAM_GAP_M 0.12f /* so far it hangs from the bell, at rest */
#define BEAM_UP_M (BELL_MOUTH_UP_M + BELL_STRIKE_UP_M) /* over the floor */

#define BELL_FULL_BLOW_J 100.0f /* the beam hauled back by 80 cm */
#define BELL_NIGHT_BLOWS 108    /* on the last night of the year */
#define BELL_TONES 4

typedef struct {
    bool is_there;
    Vec3 floor;  /* the middle of the floor under the bell, in the world */
    Vec2 out;    /* unit: the axis x */
    float kg, hangs_m, inertia; /* of the bell: its mass; its centre under the hook; about the hook */
    float tones_hz[BELL_TONES];
    /* the beam and the bell, how far each is off its rest, and a step before: rad on its ropes,
     * outwards above 0; rad about the hook, above 0 the mouth away from the beam */
    float beam_rad, beam_prev_rad, beam_radps;
    float rock_rad, rock_prev_rad, rock_radps;
    uint32_t struck; /* so often */
    float since_s; /* the last blow */
    float blow_mps, blow_j; /* the last one: how fast the beam came, and with how much */
    BellRing ring;
    Shock push; /* the same ring as a gust: grass, cloth, lanterns and leaves know that */
    int32_t night_blows; /* of this last night of the year */
    float snow_gone[2]; /* 1 its roof is bare .. 0, over y below 0 and above; snow_filled_m then */
    double snow_filled_m;
} TempleBell;

typedef struct { /* what a rope in somebody's hands does to the beam */
    float to_m;    /* out there the hands want it */
    float most_n;  /* and pull no harder; 0: nobody holds the rope */
    bool brakes;   /* they only let it back slowly */
} BellPull;

typedef enum { BELL_LEFT_ALONE, BELL_GONE_TO, BELL_HAULED, BELL_LET_GO, BELL_CAUGHT } BellDoes;
typedef struct { /* somebody at the rope */
    BellDoes does;
    bool wants; /* for her: E is held */
    float to_m;
    float grips; /* 0..1: the hands are on it */
    float s;     /* since he does that */
    uint32_t struck; /* TempleBell.struck as he let go */
} BellRinger;

void bell_hang(TempleBell *bell, Vec3 floor, Vec2 out);
void bell_step(TempleBell *bell, const BellPull *pull, float dt_s);
/* He hauls as long as he `wants` to, at least a little; lets go; and catches the beam after the
 * blow, or it would strike again by itself. What his hands do to the rope: */
BellPull bell_ringer_step(BellRinger *who, const TempleBell *bell, bool wants, float dt_s);

float bell_beam_m(float beam_rad); /* so far out it is */
Vec3 bell_to_world(const TempleBell *bell, Vec3 at);
/* a place of the bell, x and y from its axis and z from its mouth, when it leans so */
Vec3 bell_rocked(const TempleBell *bell, float rock_rad, Vec3 at);
/* a place of the beam, x from the end that strikes, y and z from its axis */
Vec3 bell_beam_place(const TempleBell *bell, float beam_rad, Vec3 at);
/* where the hands hold the pull rope; grips 0: its end hangs down from the beam */
Vec3 bell_rope_end(const TempleBell *bell, float beam_rad, float grips);

float bell_half_m(float up_m); /* half across, outside */
float bell_thick_m(float up_m);
uint32_t bell_hash(uint32_t hash, const TempleBell *bell); /* `hash` until it has been struck */
#endif
