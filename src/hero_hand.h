/* hero_hand: her hands with their fingers. The skeleton ends in one line from the wrist to the
 * finger tips; which way the palm looks and how the fingers bend is worked out here, for the
 * picture only: half open when the arm swings, closed round what she holds. */
#ifndef HERO_HAND_H
#define HERO_HAND_H
#include "hero_form.h"

typedef struct { /* what a hand is at, as far as `weight` 0..1 */
    Vec3 at;     /* the middle of the fist */
    Vec3 way;    /* unit: along the handle, to the side of the thumb */
    float weight;
    Vec3 across; /* the way her fingers go over it, which stays as she took it; 0: as her forearm */
} HandGrip;

typedef struct { /* laid somewhere, not hanging: `axes` as those of hero_hand_frame */
    BodyAxes axes;
    float weight;    /* 0..1 */
    float two, nips, cups; /* hero_sit.h: SitHand */
} HandLaid;

typedef struct {
    Vec3 elbow, wrist, tip;
    const BodyAxes *chest;
    HandGrip grip, other; /* it opens on its way from the one to the other */
    HandLaid laid;        /* for a hand that grips nothing */
    float lives_s;        /* on this clock its loose fingers curl and let go; 0: they are still */
} HandPose;

void hero_hand_cut(int32_t side);
void hero_hand_put(FormFitting *fit, int32_t side, const HandPose *pose);
#define HAND_NETS 6 /* palm, four fingers, thumb */
#define HAND_NET_POINTS 224
typedef struct {
    int32_t cols, rows; /* closed */
    Vec3 points[HAND_NET_POINTS];
} HandNet;
/* The nth net of such a hand in the world, for the hands of others. */
void hero_hand_net(int32_t side, const HandPose *pose, int32_t nth, HandNet *out);
/* from the wrist: axes.fwd to the fingers, axes.up out of the palm */
FormFrame hero_hand_frame(int32_t side, const HandPose *pose);
#endif
