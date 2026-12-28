/* look_storm: lightning in the 3D picture. For an instant the bolt is the light of the world: what
 * the sun or the moon lit is lit from where it struck, with its shadows; then the eye is blind for
 * a moment. The bolt and what glows round it are letters of look_blow, and so are the scar on the
 * tree it struck and the drops that thunder shakes out of the trees. */
#ifndef LOOK_STORM_H
#define LOOK_STORM_H
#include "vec.h"

struct LookScene;
struct Sim;

typedef struct {
    float light;   /* 0..1: of the bolt, on the land */
    Vec3 cloud;    /* from the picture's origin: where the clouds shine from within */
    float in_cloud; /* 0..1: how much they do */
    float hangs_s; /* the drops of the rain are seen where they were so long ago */
    float blind;   /* as LampEye.blind: what the eye has lost by it */
} LookStorm;

/* In look_scene_collect, before anything asks where the light comes from. about: what the picture is
 * of, metres in the world */
void look_storm_light(struct LookScene *look, const struct Sim *sim, Vec3 about);
/* From look_blow_collect. */
void look_storm_add(struct LookScene *look, const struct Sim *sim);
/* the tree that was struck last: look_storm_scar.c */
void look_storm_scar(struct LookScene *look, const struct Sim *sim);
#endif
