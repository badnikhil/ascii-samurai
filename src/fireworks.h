/* fireworks: shells shot out of a battery of five tubes, and the stars they burst into. A shell
 * flies as a ball does, against its weight and the air, and bursts where it stands still. Its
 * stars set out alike to all sides and slow down in the air; how far one has come after some
 * seconds follows from how it set out (firework_flown), so nothing is kept of them: the shader
 * works out the same (assets/look/fireworks.glsl). What the world makes of it is in
 * sim_fireworks.h. */
#ifndef FIREWORKS_H
#define FIREWORKS_H
#include <stdbool.h>
#include <stdint.h>

#include "rgbf.h"
#include "vec.h"

#define FIREWORKS_KEPT 16 /* those in the air, with their smoke: the oldest gives way */
#define FIREWORK_TUBES 5
#define FIREWORK_TUBE_M 0.75f      /* so tall, */
#define FIREWORK_TUBE_HALF_M 0.075f /* half as wide, */
#define FIREWORK_TUBES_APART_M 0.34f
#define FIREWORK_SMOKE_S 15.0f     /* it hangs so long after the burst */
/* A shell of 60 mm and 0.15 kg: it would fall at the root of 2 m g / (0.47 x air x its disc). */
#define FIREWORK_SHELL_FALLS_MPS 43.0f
#define FIREWORK_LAST_STAR 1.18f   /* of burns_s: the last star goes out */
#define FIREWORK_FLOWN_STEPS 12    /* fireworks.glsl has it too */

typedef enum { /* the old Japanese forms */
    FIREWORK_CHRYSANTHEMUM, /* each star leaves a trail: kiku */
    FIREWORK_PEONY,         /* none does: botan */
    FIREWORK_WILLOW,        /* long trails of charcoal that droop: yanagi */
    FIREWORK_RING,
    FIREWORK_CHANGE,        /* its stars burn through one colour into another */
    FIREWORK_FORMS
} FireworkForm;

typedef struct {
    const char *name;
    int32_t stars, trail; /* letters behind each star */
    float mps;            /* as the shell throws them out, */
    float falls_mps;      /* and as fast as one falls in still air: it says how the air brakes it */
    float burns_s, trail_s; /* a star; and what it leaves behind */
    Rgbf star, later, ember, heart; /* later: from changes_at on, a share of burns_s */
    float changes_at;
    float heart_share; /* so many of the stars are thrown less than half as fast */
    bool is_flat;      /* a ring */
    bool crackles;
} FireworkKind;
extern const FireworkKind FIREWORK_KINDS[FIREWORK_FORMS];

typedef struct {
    FireworkForm form;
    uint32_t seed;
    Vec3 from, mps; /* out of the tube */
    Vec3 burst_at;
    float flies_s; /* until it bursts */
    Vec2 wind_mps; /* up there; it carries trails and smoke */
    float age_s;   /* since it was shot */
} Firework;

typedef struct { /* zeroed: no battery */
    bool has_battery;
    Vec3 battery; /* the foot of the middle tube */
    Vec2 along;   /* unit: from tube to tube */
    Vec2 leans;   /* the tubes, away from the people: metres for each metre up */
    Vec2 people_m; /* the shore across the water, from where they watch */
    Firework all[FIREWORKS_KEPT];
    uint32_t count; /* so many were shot: the last is all[(count - 1) % FIREWORKS_KEPT] */
    float hand;     /* 0 her arm is her own .. 1 at the fuse */
    bool lights;    /* she is about to */
    float fuse_s;   /* until the lit one is shot; 0: none is lit */
    int32_t lit;    /* so many she has lit: the forms take turns */
    float show_s;   /* since the show of the last night of the year began; 0: it does not run */
    int32_t shown_year; /* the last one that had its show */
    float watched_s; /* so long the village still looks up */
} Fireworks;

/* how far something has come `s` after it set out through air that moves with the wind;
 * falls_mps: as fast as it falls in still air. Drag goes with the square of the speed. */
Vec3 firework_flown(Vec3 mps, float falls_mps, float s, Vec2 wind_mps);
Vec3 firework_tube(const Fireworks *all, int32_t tube); /* its muzzle */
/* up_m: over the muzzle, where one shot straight up would burst; aside: so many degrees off that,
 * along the tubes */
void fireworks_shoot(Fireworks *all, FireworkForm form, float up_m, float aside_deg, Vec2 wind_mps);
void fireworks_step(Fireworks *all, float dt_s); /* those that fly and burn, and the fuse */
const Firework *fireworks_last(const Fireworks *all); /* NULL: none yet */
Vec3 firework_shell_at(const Firework *one, float age_s); /* until it bursts, and then there */
/* the middle of all its stars: they fall as they burn. burst_s: since the burst */
Vec3 firework_middle(const Firework *one, float burst_s);
/* how strongly it shines just now, 1 as its stars burn, more in the flash of the burst; 0: dark */
float firework_shines(const Firework *one, float burst_s);
Rgbf firework_colour(const Firework *one, float burst_s);
/* its sound, made event_s after the shot, arrives in this step where far_m lie between */
bool firework_is_heard(const Firework *one, float event_s, float far_m, float dt_s);
uint32_t fireworks_hash(uint32_t hash, const Fireworks *all); /* before the first: `hash` itself */
#endif
