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
    float long_s;     /* of the move; it stays in the last moment */
    bool swings;      /* to and fro in the clip: a posture that is held */
    bool is_mirrored; /* from her other side */
} Lesson;

#define GUARD FOLDER "guard_touche00_4960-5019.bvh"
#define DOWN FOLDER "overhead_cut_cmu0207_75-235_mirrored.bvh"
#define ASLANT FOLDER "counter_cut_cmu0207_800-935_mirrored.bvh"
#define PARRY FOLDER "parry_high_touche04_1105-1149.bvh"

/* The recorded cuts are slow practice swings, 7 to 8 m/s at the point. The blade nearly waits over
 * her shoulder, goes into the blow three times as fast as recorded, and settles as recorded. */
#define SLANT_PACE { 0.66f, LEARNT_MEETS_S, 3.0f, 0.2f, 0.24f }
static const Lesson LESSONS[] = {
    { MOVE_GUARD, GUARD, -90, { 0, 0, 1, 1, 1 }, 1.95f, true, false },
    { MOVE_FALLING_CUT, ASLANT, -72, SLANT_PACE, 0.95f, false, true }, /* from her right */
    { MOVE_LEFT_CUT, ASLANT, -72, SLANT_PACE, 0.95f, false, false },
    { MOVE_OVERHEAD_CUT,
      DOWN,
      -82,
      { 0.71f, LEARNT_MEETS_S, 3.4f, 0.2f, 0.24f },
      0.95f,
      false,
      false },
    { MOVE_HIGH_PARRY, PARRY, -90, { 0.74f, 0.20f, 2.2f, 1.6f, 0.2f }, 1.0f, false, false },
};
/* What the clips do not say of a learnt cut: how deep she goes and how far her feet are apart. */
#define BOTH_HANDS [SWORD_RIGHT] = 1, [SWORD_LEFT] = 1
static const SwordKey CUT_KEYS[] = {
    { 0, { [SWORD_SINK] = 0.03f, [SWORD_SPLIT] = 0.30f, BOTH_HANDS } },
    { 0.18f, { [SWORD_SINK] = 0.03f, [SWORD_SPLIT] = 0.30f, BOTH_HANDS } },
    { 0.53f, { [SWORD_SINK] = 0.12f, [SWORD_SPLIT] = 0.50f, BOTH_HANDS } },
};
static const SwordKey PARRY_KEYS[] = {
    { 0, { [SWORD_SINK] = 0.03f, [SWORD_SPLIT] = 0.30f, BOTH_HANDS } },
};
static const SwordMove CUT = { .name = "cut",
                               .keys = CUT_KEYS,
                               .count = 3,
                               .cut_key = 2,
                               .gather_s = 0.18f,
                               .over_s = 0.80f,
                               .then = MOVE_GUARD,
                               .step_m = STEP_IN_M,
                               .reach = { 0.52f, 0.34f, 0.40f } };
#define LESSON_COUNT ((int32_t)(sizeof LESSONS / sizeof LESSONS[0]))

static bool learn(const Lesson *lesson, SwordMoment *out);
static SwordMoment moment_of(const Clip *clip, const ClipFrame *frame, float ahead_rad);
static void mirror(SwordMoment *moment);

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
    /* the broad ones first, one from each shoulder, then straight down */
    lessons->move[MOVE_FALLING_CUT] = lessons->move[MOVE_LEFT_CUT] =
        lessons->move[MOVE_OVERHEAD_CUT] = CUT;
    lessons->move[MOVE_FALLING_CUT].name = "cut from the right";
    lessons->move[MOVE_LEFT_CUT].name = "cut from the left";
    lessons->move[MOVE_OVERHEAD_CUT].name = "cut straight down";
    lessons->move[MOVE_FALLING_CUT].next = MOVE_LEFT_CUT;
    lessons->move[MOVE_LEFT_CUT].next = MOVE_OVERHEAD_CUT;
    lessons->move[MOVE_OVERHEAD_CUT].next = MOVE_FALLING_CUT;
    lessons->move[MOVE_HIGH_PARRY] = (SwordMove){ .name = "parry",
                                                  .keys = PARRY_KEYS,
                                                  .count = 1,
                                                  .gather_s = 0.18f,
                                                  .over_s = 0.60f,
                                                  .then = MOVE_GUARD,
                                                  .next = MOVE_FALLING_CUT };
    for (int32_t i = 0; i < LESSON_COUNT; i++, moment += MOMENTS) {
        if (!learn(&LESSONS[i], moment)) {
            hero_sword_forget(lessons);
            return NULL;
        }
        lessons->move[LESSONS[i].id].moment = moment;
        lessons->move[LESSONS[i].id].moments = MOMENTS;
    }
    /* the sword at her hip she steadies with her left hand, as one does who walks with it */
    static const SwordKey WORN = { 0, { 0, 0.30f, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 } };
    lessons->move[MOVE_SHEATHED].keys = &WORN;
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
        if (lesson->is_mirrored) {
            mirror(&out[i]);
        }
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

/* left for right; her right hand stays the one by the guard */
static void mirror(SwordMoment *moment) {
    SwordHold *hold = &moment->hold;
    Vec3 fwd = hold->axes.fwd, edge = hold->axes.up;
    fwd.y = -fwd.y;
    edge.y = -edge.y;
    hold->base.y = -hold->base.y;
    hold->axes = axes_along(fwd, edge);
    moment->pelvis_rad = -moment->pelvis_rad;
    moment->chest_rad = -moment->chest_rad;
}
