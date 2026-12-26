/* hero_drape: what flows on her as closed smooth forms: the hakama with its pleats, the sleeves
 * with a lining to look into, the ponytail in strands, the ends of the bow and of the sash. The
 * cloth itself (hero_cloth.h) is a coarse net; here it gets its thickness and its folds. */
#ifndef HERO_DRAPE_H
#define HERO_DRAPE_H
#include "hero_body.h"
#include "hero_cloth.h"
#include "hero_form.h"
#include "hero_katana.h"

/* How her sleeves lay in the picture before, so that they go on from there. For the picture only.
 * All 0 at first; set now_s before each. After a pause or a jump in time it is forgotten. */
#define SLEEVE_RINGS 34
#define SLEEVE_POINTS 1920 /* of one */
typedef struct {
    double now_s, then_s[SIDE_COUNT]; /* of the simulation */
    float turn[SIDE_COUNT][SLEEVE_RINGS];
    float turns[SIDE_COUNT][SLEEVE_RINGS]; /* a second */
    float rest[SIDE_COUNT][SLEEVE_RINGS]; /* the turn that would hang straight down */
    Vec3 along[SIDE_COUNT][SLEEVE_RINGS], down[SIDE_COUNT][SLEEVE_RINGS]; /* of the rings */
    Vec3 bag[SIDE_COUNT][SLEEVE_RINGS]; /* what hangs, against its ring */
    float off_sword_m[SLEEVE_POINTS];   /* the left one: how far it is laid over the sword */
    Vec3 hat_turn;                      /* against her head, for this picture (HatSway) */
} SleeveMemory;

typedef struct {
    const BodyPose *pose;
    const HeroCloth *cloth;
    float alpha;
    Vec3 wrist[SIDE_COUNT];     /* of the hands as they are drawn */
    Vec3 wrist_was[SIDE_COUNT]; /* and where the cloth takes them to be */
    Vec3 bow, knot;             /* where the ribbon and the sash are tied */
    const KatanaPlace *katana;
    bool has_hat;          /* then no ribbon is tied in her hair */
    SleeveMemory *sleeves; /* or NULL */
} Drape;

/* how far off the sword cloth is laid, and how far it is moved at most: further tears a sleeve */
#define DRAPE_OFF_SWORD_M 0.014f
#define DRAPE_OFF_SWORD_MOST_M 0.14f

void hero_drape_cut(void);
void hero_drape_put(FormFitting *fit, const Drape *drape);
#endif
