/* yumi: the Japanese longbow as a shape and a spring: 2.2 m long, held a third of the way up from
 * its lower end. How far the string is drawn says how far its limbs are bent and how fast an arrow
 * leaves it. Who holds it is archery.h. */
#ifndef YUMI_H
#define YUMI_H
#include "vec.h"

#define YUMI_UPPER_M 1.45f /* along the limb, from the grip to its end */
#define YUMI_LOWER_M 0.76f
#define YUMI_BRACE_M 0.15f /* from the grip back to the string at rest */
#define YUMI_REST_M 0.045f /* the arrow lies so far over the middle of the grip, on her hand */
#define YUMI_DRAW_M 0.90f  /* and fully drawn, behind her ear */
#define YUMI_FULL_N 165.0f /* the pull that holds it there, 17 kg */
#define YUMI_LIMB_PLACES 9 /* on each limb, the grip and the end with them */

typedef struct {
    Vec3 grip;
    Vec3 ahead, up; /* unit, square: the way the arrow goes, and to its longer end */
} YumiPlace;

typedef struct {
    Vec3 upper[YUMI_LIMB_PLACES], lower[YUMI_LIMB_PLACES]; /* from the grip to the ends */
    Vec3 nock; /* where the arrow sits on the string */
} YumiShape;

/* string_m: from the grip back to where the string is held, YUMI_BRACE_M .. YUMI_DRAW_M */
YumiShape yumi_bent(const YumiPlace *place, float string_m);
Vec3 yumi_nock(const YumiPlace *place, float string_m);
/* so fast an arrow leaves it */
float yumi_speed_mps(float string_m);
#endif
