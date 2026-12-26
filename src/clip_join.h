/* clip_join: one clip out of two, and a cut that nobody recorded. The upper body with the sword is
 * from one, hips and legs from another; both are laid so that they are at their moment together. */
#ifndef CLIP_JOIN_H
#define CLIP_JOIN_H
#include "clip.h"

/* How a clip is played: its own clock is at clip_s when the other is at meets_s. There it goes
 * `fast` times as fast; it hurries for so long before that, from `slow`, and in as long after it
 * calms down to the pace it was recorded in. */
typedef struct {
    float clip_s, meets_s;
    float fast, slow, hurries_s;
} ClipPace;
float clip_pace_time(const ClipPace *pace, float time_s);

typedef struct {
    const Clip *upper, *lower;
    const Clip *waits;   /* NULL, or what the upper body does before: a guard */
    ClipPace pace;       /* of the upper body; meets_s is the moment that counts */
    float lower_meets_s; /* that moment by the clock of the lower one, which keeps its own pace */
    float long_s;
    float over_s;    /* it goes over from `waits` until so long before the moment, */
    float over_in_s; /* within so long */
    bool is_stopped; /* by steel in that moment: nothing of it goes on */
    float upper_ahead_rad, lower_ahead_rad, waits_ahead_rad; /* the way that is ahead in each */
    float hips_turn; /* 0: as the legs have them .. 1: as the upper body has them */
    /* by the clock of the lower one: from here on that foot stays, and the hips; 0: never */
    float foot_stays_s[SIDE_COUNT], hips_stay_s;
} ClipJoin;

/* Ahead is along x in the new clip. false: no memory */
MUST_CHECK bool clip_join(Clip *out, const ClipJoin *how);

/* One posture of a cut that is made by hand: a row for shape_measure (hero_shape.h). Degrees, and
 * centimetres of a man whose legs are 90 long. */
typedef enum {
    CUT_AT_S,      /* before or after the moment that counts */
    CUT_SHARE,     /* 0: the clip as it was .. 1: this posture */
    CUT_HIPS_DEG,  /* which way they face, to his left */
    CUT_CHEST_DEG, /* and the breast */
    CUT_LEAN_DEG,  /* ahead */
    CUT_AHEAD_CM,  /* of the hips, from where the legs have them */
    CUT_DOWN_CM,
    CUT_FIST_CM,                 /* the right one, from the neck: ahead, left, up */
    CUT_BLADE = CUT_FIST_CM + 3, /* its way: ahead, left, up */
    CUT_COLUMNS = CUT_BLADE + 3
} CutColumn;

/* Lays it over the clip, whose ahead is x. false: no memory */
MUST_CHECK bool clip_lay_cut(Clip *clip, const float *rows, int32_t count, float meets_s);
#endif
