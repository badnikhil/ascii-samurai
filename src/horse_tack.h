/* horse_tack: what the horse wears, as pipes on its form: bridle, saddle with its cloth and stirrups, breast
 * strap and reins. A part of horse_mesh.c. */
#ifndef HORSE_TACK_H
#define HORSE_TACK_H
#include "horse_mesh.h"

#define H HORSE_WITHERS_M  /* what all sizes are parts of */
#define BREATH_WIDER 0.035f /* of the flanks */

typedef struct { /* the horse as it is shaped for one picture */
    PipeSink sink;
    HorsePose pose;
    Vec3 reins[2]; /* where they end */
    float flanks;
    float nostrils; /* 0..1: how wide open */
    Vec3 bit[2];    /* the rings at the corners of its mouth */
} HorseShaping;

void horse_tack_bridle(HorseShaping *to, const Pipe *head); /* it finds the places of the bit too */
void horse_tack_saddle(HorseShaping *to);
void horse_tack_reins(HorseShaping *to); /* and the breast strap; after the bridle */
#endif
