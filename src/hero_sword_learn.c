#include "hero_sword_learn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip.h"
#include "clip_join.h"
#include "hero_sword_axes.h"
#include "hero_sword_place.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository. */
#define FOLDER "assets/moves/recorded/"
#define LONGEST_S 2.0f
#define MOMENTS ((int32_t)(LONGEST_S / MOMENT_S) + 1)
#define STEP_IN_M 0.42f /* TASTE: her hips go on while the blade falls */
#define LEANS 0.6f      /* TASTE: he who was recorded bows 40 degrees at the end of a cut */
#define PALM_M (0.5f * HAND_M)

typedef struct {
    SwordMoveId id;
    const char *path;
    float ahead_deg; /* the way of the blow, in the file */
    ClipPace pace;
    float long_s; /* of the move; it stays in the last moment */
    bool swings;  /* to and fro in the clip: a posture that is held */
} Lesson;

/* The recorded cuts are slow practice swings, 7 to 8 m/s at the point: into the blow they go up to
 * three times as fast, before it slower, so that the wind-up is seen, and after it as recorded. */
static const Lesson LESSONS[] = {
    { MOVE_GUARD, FOLDER "guard_touche00_4960-5019.bvh", -90, { 0, 0, 1, 1, 1 }, 1.95f, true },
    { MOVE_OVERHEAD_CUT,
      FOLDER "overhead_cut_cmu0207_75-235_mirrored.bvh",
      -82,
      { 0.71f, LEARNT_MEETS_S, 2.9f, 0.25f, 0.24f },
      0.85f,
      false },
    { MOVE_FALLING_CUT,
      FOLDER "counter_cut_cmu0207_800-935_mirrored.bvh",
      -72,
      { 0.66f, LEARNT_MEETS_S, 2.4f, 0.25f, 0.24f },
      0.85f,
      false },
    { MOVE_HIGH_PARRY,
      FOLDER "parry_high_touche04_1105-1149.bvh",
      -90,
      { 0.74f, HIGH_PARRY_MEETS_S, 2.2f, 1.6f, 0.2f },
      1.0f,
      false },
};
#define LESSON_COUNT ((int32_t)(sizeof LESSONS / sizeof LESSONS[0]))

static bool learn(const Lesson *lesson, SwordMoment *out);
static SwordMoment moment_of(const Clip *clip, const ClipFrame *frame, float ahead_rad);

SwordLessons *hero_sword_learn(void) {
    SwordLessons *lessons = malloc(sizeof *lessons);
    SwordMoment *moment = malloc((size_t)(LESSON_COUNT * MOMENTS) * sizeof *moment);
    if (!lessons || !moment) {
        free(lessons);
        free(moment);
        return NULL;
    }
    memcpy(lessons->move, SWORD_MOVES, sizeof lessons->move);
    lessons->moment = moment;
    for (int32_t i = 0; i < LESSON_COUNT; i++, moment += MOMENTS) {
        if (!learn(&LESSONS[i], moment)) {
            hero_sword_forget(lessons);
            return NULL;
        }
        SwordMove *move = &lessons->move[LESSONS[i].id];
        move->moment = moment;
        move->moments = MOMENTS;
        move->step_m = move->cut_key > 0 ? STEP_IN_M : 0;
    }
    /* the sword at her hip she steadies with her left hand, as one does who walks with it */
    static const SwordKey WORN = { 0, { 0, 0.30f, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 } };
    lessons->move[MOVE_SHEATHED].keys = &WORN;
    /* one after the other she cuts straight down and aslant */
    lessons->move[MOVE_GUARD].next = MOVE_OVERHEAD_CUT;
    lessons->move[MOVE_FALLING_CUT].next = MOVE_OVERHEAD_CUT;
    return lessons;
}

void hero_sword_forget(SwordLessons *lessons) {
    if (lessons) {
        free(lessons->moment);
        free(lessons);
    }
}

static bool learn(const Lesson *lesson, SwordMoment *out) {
    Clip clip;
    if (!clip_load(&clip, lesson->path)) {
        return false;
    }
    for (int32_t i = 0; i < MOMENTS; i++) {
        float time_s = clampf((float)i * MOMENT_S, 0, lesson->long_s);
        if (lesson->swings) { /* it ends where it began */
            time_s = 0.5f * lesson->long_s * (1 - cosf(TAU_F * (float)i / (float)(MOMENTS - 1)));
        }
        ClipFrame frame;
        clip_sample(&clip, clip_pace_time(&lesson->pace, time_s), &frame);
        out[i] = moment_of(&clip, &frame, lesson->ahead_deg * RAD_PER_DEG);
    }
    clip_free(&clip);
    return true;
}

/* As her gait bends her: a spine that leans ahead, and breast and hips turned about it. The sword
 * is against that breast; how far her hands are off goes with the length of her arms. */
static SwordMoment moment_of(const Clip *clip, const ClipFrame *frame, float ahead_rad) {
    const Vec3 *at = frame->at, turn = { 0, 0, -ahead_rad };
    const Vec3 hips = rotation_apply(turn, vec3_sub(at[CLIP_HIP], at[CLIP_HIP + 1]));
    const Vec3 wide = rotation_apply(turn, vec3_sub(at[CLIP_SHOULDER], at[CLIP_SHOULDER + 1]));
    const Vec3 loin = vec3_lerp(at[CLIP_HIP], at[CLIP_HIP + 1], 0.5f);
    const Vec3 spine = rotation_apply(turn, vec3_sub(at[CLIP_NECK], loin));
    const float chest_rad = atan2f(-wide.x, wide.y);
    SwordMoment out = { .pelvis_rad = atan2f(-hips.x, hips.y),
                        .chest_rad = chest_rad,
                        .lean = spine.x / spine.z };
    const BodyAxes chest = body_axes((Vec3){ out.lean, 0, 1 }, chest_rad, 0);

    const Vec3 middle = vec3_lerp(at[CLIP_SHOULDER], at[CLIP_SHOULDER + 1], 0.5f);
    const Vec3 wrist = at[CLIP_WRIST + SIDE_RIGHT];
    const Vec3 fore = vec3_norm(vec3_sub(wrist, at[CLIP_ELBOW + SIDE_RIGHT]));
    const float her_m = (UPPER_ARM_M + FOREARM_M) / clip->arm;
    const Vec3 palm =
        vec3_add(vec3_scale(vec3_sub(wrist, middle), her_m), vec3_scale(fore, PALM_M));
    const Vec3 base = vec3_add(palm, vec3_scale(frame->blade, RIGHT_GRIP_M));
    const BodyAxes blade =
        axes_along(rotation_apply(turn, frame->blade), rotation_apply(turn, frame->edge));
    out.hold =
        (SwordHold){ against(&chest, rotation_apply(turn, base)), axes_against(&chest, &blade) };
    out.lean *= LEANS;
    return out;
}
