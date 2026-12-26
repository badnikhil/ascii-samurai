#include "exchange_clips.h"

#include <stdio.h>

#include "clip_join.h"
#include "hero_shape.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository until the owner says so. */
#define FOLDER "assets/moves/recorded/"
#define GUARD FOLDER "guard_touche00_4960-5019.bvh"
#define PARRY FOLDER "parry_high_touche04_1105-1149.bvh"
#define COMES_ON FOLDER "approach_osu_E4.bvh"
#define STEPS_BACK FOLDER "retreat_osu_E6.bvh"
#define CUT_FILE FOLDER "overhead_cut_cmu0207_75-235_mirrored.bvh"
#define TOUCHE_AHEAD_RAD (-PI_F / 2) /* along z in the file; so is CMU's */

/* A cut from above with a step. The front foot comes down as the blade arrives; before that the
 * hips turn first, then the breast, and the hands last. */
static const float CUT[][CUT_COLUMNS] = {
    /* s, share, hips chest lean, ahead down, fist: ahead left up, blade: ahead left up */
    { -1.05f, 0, -54, -40, 4, 0, 2, 40, 0, -34, 0.55f, 0, 0.83f },
    { -0.75f, 1, -54, -46, 2, 0, 2, 34, -2, -16, 0.35f, -0.02f, 0.94f },
    { -0.42f, 1, -56, -60, -4, 0, 2, 6, -4, 23, -0.62f, -0.05f, 0.78f },
    { -0.24f, 1, -52, -62, -6, 0, 4, 1, -5, 25, -0.80f, -0.08f, 0.60f },
    { -0.13f, 1, -36, -44, 0, 1, 7, 8, -5, 22, -0.72f, -0.02f, 0.69f },
    { -0.05f, 1, -22, -18, 8, 3, 9, 32, -2, 13, 0.10f, 0.14f, 0.98f },
    { 0.00f, 1, -16, -6, 12, 4, 10, 43, 1, 4, 0.71f, 0.31f, 0.63f },
    { 0.10f, 1, -13, -2, 14, 6, 12, 45, 1, 2, 0.74f, 0.30f, 0.60f },
    { 0.35f, 1, -12, -1, 15, 7, 12, 44, 1, 1, 0.75f, 0.30f, 0.59f },
    { 1.20f, 1, -12, -1, 15, 7, 12, 44, 1, 1, 0.75f, 0.30f, 0.59f },
};

static bool join_files(Clip *out, const char *upper_path, const char *lower_path, ClipJoin *how);

bool exchange_make_cut(Clip *out) {
    /* his longest step has just landed as the blade arrives */
    ClipJoin how = { .lower_meets_s = 2.33f,
                     .foot_stays_s = { 2.33f, 2.40f },
                     .hips_stay_s = 2.40f };
    FILE *recorded = fopen(CUT_FILE, "rb");
    if (!recorded) { /* the terms do not let it be passed on: then the one made by hand */
        how.pace.clip_s = 1.6f;
        how.pace.fast = how.pace.slow = 1;
        return join_files(out, GUARD, COMES_ON, &how) &&
               clip_lay_cut(out, CUT[0], SHAPE_COUNT(CUT), EXCHANGE_MEETS_S);
    }
    fclose(recorded);
    Clip guard = { 0 };
    how.waits = &guard;
    how.over_s = 0.45f;
    how.over_in_s = 0.55f;
    how.pace.clip_s = 0.71f;
    how.pace.fast = 3.0f; /* recorded was a slow practice swing: 6.6 m/s at the point */
    how.pace.slow = 0.25f;
    how.pace.hurries_s = 0.30f;
    how.is_stopped = true;
    how.hips_turn = 0.6f;
    const bool is_made = clip_load(&guard, GUARD) && join_files(out, CUT_FILE, COMES_ON, &how);
    clip_free(&guard);
    return is_made;
}

bool exchange_make_parry(Clip *out) {
    ClipJoin how = { .pace.clip_s = 23 / 30.0f,
                     .lower_meets_s = 2.30f, /* her rear foot is down: she brakes on it */
                     .pace.fast = 1.8f,
                     .pace.slow = 1,
                     .pace.hurries_s = 0.45f,
                     .hips_turn = 0.25f,
                     .foot_stays_s = { 2.42f, 2.54f },
                     .hips_stay_s = 2.50f };
    return join_files(out, PARRY, STEPS_BACK, &how);
}

/* The lower one goes along its own way over the ground, or back along it if it retreats. */
static bool join_files(Clip *out, const char *upper_path, const char *lower_path, ClipJoin *how) {
    Clip upper = { 0 }, lower = { 0 };
    bool is_made = false;
    *out = (Clip){ 0 };
    if (clip_load(&upper, upper_path) && clip_load(&lower, lower_path)) {
        ClipFrame begins, ends;
        clip_sample(&lower, 0, &begins);
        clip_sample(&lower, clip_long_s(&lower), &ends);
        const Vec3 way = vec3_sub(ends.at[CLIP_HIP], begins.at[CLIP_HIP]);
        /* toes tell which end of him is in front */
        const Vec3 foot = vec3_sub(begins.at[CLIP_TOE + 1], begins.at[CLIP_ANKLE + 1]);
        const float sign = vec3_dot(way, foot) < 0 ? -1.0f : 1.0f;
        how->lower_ahead_rad = atan2f(sign * way.y, sign * way.x);
        how->upper = &upper;
        how->upper_ahead_rad = how->waits_ahead_rad = TOUCHE_AHEAD_RAD;
        how->lower = &lower;
        how->pace.meets_s = EXCHANGE_MEETS_S;
        how->long_s = EXCHANGE_LONG_S;
        is_made = clip_join(out, how);
    }
    clip_free(&upper);
    clip_free(&lower);
    return is_made;
}
