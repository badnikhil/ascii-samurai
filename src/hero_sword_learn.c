#include "hero_sword_learn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip.h"
#include "clip_join.h"
#include "hero_shape.h"
#include "hero_sword_axes.h"
#include "hero_sword_place.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository. */
#define FOLDER "assets/moves/recorded/"
#define LONGEST_S 2.0f
#define MOMENTS ((int32_t)(LONGEST_S / MOMENT_S) + 1)
#define STEP_IN_M 0.42f /* TASTE: her hips go on while the blade falls */
#define LEANS 0.6f      /* TASTE: he who was recorded bows 40 degrees at the end of a cut */
/* TASTE: nearly level, from her left hip up to the height of her right shoulder */
#define DRAW_CUT_FROM_DEG 198.0f
#define DRAW_CUT_MEETS_S 0.26f
#define HAND_CLOSES_S 0.20f  /* on the hilt, */
#define SWORD_LEAVES_S 0.25f /* and it is seen closed before the sword moves */
#define PARRY_HIGHER_M 0.08f /* she is smaller than he was: over her brow */
#define CREEPS_RAD 0.45f
#define CREEPS_M 0.05f
#define CREEPS_UNTIL_S 0.15f /* before the point is fastest */
#define PALM_M (0.5f * HAND_M)
#define CLEARS_HER_M 0.26f /* the left palm, low, before the middle of her: skirt and sash */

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

/* The recorded cuts are slow practice swings, 7 to 8 m/s at the point. The blade creeps back over
 * her shoulder, goes into the blow three times as fast as recorded, and settles as recorded. */
#define MEETS_S 0.36f /* the point of a learnt cut is fastest */
#define LANDS_S (MEETS_S - 0.02f)
#define SLANT_PACE { 0.66f, MEETS_S, 3.0f, 0.45f, 0.22f }
static const Lesson LESSONS[] = {
    { MOVE_GUARD, GUARD, -90, { 0, 0, 1, 1, 1 }, 1.95f, true, false },
    { MOVE_FALLING_CUT, ASLANT, -72, SLANT_PACE, 0.95f, false, true }, /* from her right */
    { MOVE_LEFT_CUT, ASLANT, -72, SLANT_PACE, 0.50f, false, false },
    { MOVE_OVERHEAD_CUT, DOWN, -82, { 0.71f, MEETS_S, 3.4f, 0.45f, 0.22f }, 0.95f, false, false },
    { MOVE_HIGH_PARRY, PARRY, -90, { 0.74f, 0.16f, 1.6f, 0.8f, 0.2f }, 1.0f, false, false },
};
/* What the clips do not say of a learnt cut: how deep she goes and how far her feet are apart. Her
 * knees give after the blow and come up again. */
#define BOTH_HANDS [SWORD_RIGHT] = 1, [SWORD_LEFT] = 1
static const SwordKey CUT_KEYS[] = {
    { 0, { [SWORD_SINK] = 0.03f, [SWORD_SPLIT] = 0.30f, BOTH_HANDS } },
    { 0.24f, { [SWORD_SINK] = 0.10f, [SWORD_SPLIT] = 0.35f, BOTH_HANDS } }, /* loads */
    { 0.50f, { [SWORD_SINK] = 0.12f, [SWORD_SPLIT] = 0.50f, BOTH_HANDS } },
    { 0.64f, { [SWORD_SINK] = 0.16f, [SWORD_SPLIT] = 0.50f, BOTH_HANDS } },
    { 0.90f, { [SWORD_SINK] = 0.08f, [SWORD_SPLIT] = 0.45f, BOTH_HANDS } },
};
static const SwordKey PARRY_KEYS[] = {
    { 0, { [SWORD_SINK] = 0.05f, [SWORD_SPLIT] = 0.40f, BOTH_HANDS } },
    { 0.20f, { [SWORD_SINK] = 0.13f, [SWORD_SPLIT] = 0.45f, BOTH_HANDS } },
    { 0.50f, { [SWORD_SINK] = 0.08f, [SWORD_SPLIT] = 0.40f, BOTH_HANDS } },
};
static const SwordMove CUT = { .name = "cut",
                               .keys = CUT_KEYS,
                               .count = 5,
                               .cut_key = 2,
                               .gather_s = 0.28f,
                               .over_s = 0.50f,
                               .then = MOVE_GUARD,
                               .lands_s = LANDS_S,
                               .step_m = STEP_IN_M,
                               .reach = { 0.52f, 0.30f, 0.36f } };

/* Drawing and putting away are not recorded: no free recording of either was found. By eye, after
 * the order of iai: the right hand comes to the hilt while the left one goes down to the mouth of
 * the sheath, its thumb pushes the guard free, then the sheath is pulled back as the blade comes
 * out, hips first, and the draw runs on into the cut without a stop. */
/* clang-format off */
/*    s      arm  reach blade  pelvis chest  lean  sink  split  right left mouth  turn  out */
static const SwordKey DRAW_KEYS[] = { /* hips and shoulder first, then the hand */
    { 0,    {  0, 0.30f,   0,    12,   22, 0.05f, 0.04f, 0.12f,   0, 0, 1,     0.1f, 0 } },
    { HAND_CLOSES_S, { 0, 0.30f, 0, 16,  28, 0.07f, 0.07f, 0.18f,   1, 0, 1,     0.2f, 0 } },
    { SWORD_LEAVES_S, { 0, 0.30f, 0, 15, 27, 0.08f, 0.08f, 0.22f,   1, 0, 1,     0.2f, 0 } },
    { 0.39f, { 0, 0.30f,   0,    14,   27, 0.09f, 0.09f, 0.32f,   1, 0, 1,     0.6f, 0.25f } },
    { 0.56f, { 0, 0.30f,   0,    12,   28, 0.10f, 0.11f, 0.45f,   1, 0, 1,     1.0f, 0.80f } },
};
#define DRAWN_S 0.52f
#define DRAW_CUT_LANDS_S 0.42f
/* her hips and breast open first, the arm goes out to her right with them, the blade comes last */
static const SwordKey DRAW_CUT_KEYS[] = {
    { 0,    { -30, 0.66f, 130,    12,   28, 0.10f, 0.10f, 0.45f,   1, 0, 1,     1.0f, 0 } },
    { DRAW_CUT_LANDS_S, { -36, 0.70f, 24, -24, -20, 0.09f, 0.14f, 0.55f,   1, 0, 1,     1.0f, 0 } },
    { 0.62f, { -40, 0.67f, 16, -28,  -24, 0.06f, 0.16f, 0.55f,   1, 0, 1,     0.8f, 0 } },
    { 0.95f, { -36, 0.54f, 14, -20,  -16, 0.05f, 0.09f, 0.45f,   1, 0, 1,     0.4f, 0 } },
};
/* a small flick, down and out to her right, and there it stops */
static const SwordKey SHAKE_OFF_KEYS[] = {
    { 0,    { -14, 0.48f, -4,     0,    0, 0.03f, 0.06f, 0.40f,   1, 1, 0,        0, 0 } },
    { 0.36f, { -45, 0.52f, -9,  -9,  -13, 0.05f, 0.08f, 0.40f,   1, 0.1f, 0.9f, 0.2f, 0 } },
    { 0.50f, { -45, 0.52f, -10,  -9,  -13, 0.05f, 0.08f, 0.40f,   1, 0, 1,     0.2f, 0 } },
};
/* Her arm brings the hilt to the hand at the mouth, the blade out to her left with its back on that
 * hand. Then hips and arm draw it along there, her left hand pulls the sheath back, and the point
 * drops into the mouth. It slides home, the last hand's breadth slowly, and lies still before her
 * hand opens. */
#define COMES_TO_MOUTH_S 0.75f
static const SwordKey SHEATHE_KEYS[] = {
    { 0,    {  0, 0.30f,  60,    12,   20, 0.06f, 0.06f, 0.36f,   1, 0, 1,     0.2f, 0.10f } },
    { 0.60f, { 0, 0.30f,  60,    12,   20, 0.07f, 0.07f, 0.34f,   1, 0, 1,     0.2f, 0.10f } },
    { 1.30f, { 0, 0.30f,   0,     4,   10, 0.08f, 0.08f, 0.30f,   1, 0, 1,        1, 0.73f } },
    { 1.48f, { 0, 0.30f,   0,     6,   12, 0.08f, 0.08f, 0.30f,   1, 0, 1,        1, 0.73f } },
    { 1.98f, { 0, 0.30f,   0,     4,    8, 0.05f, 0.04f, 0.16f,   1, 0, 1,     0.3f, 0.07f } },
    { 2.28f, { 0, 0.30f,   0,     2,    4, 0.03f, 0.02f, 0.08f,   1, 0, 1,     0.1f, 0 } },
};
/* clang-format on */
#define LESSON_COUNT ((int32_t)(sizeof LESSONS / sizeof LESSONS[0]))

static bool learn(const Lesson *lesson, SwordMoment *out);
static SwordMoment moment_of(const Clip *clip, const ClipFrame *frame, float ahead_rad);
static void mirror(SwordMoment *moment);
static void creep_back(SwordHold *hold, float before_s);
static void keep_off_her(SwordHold *hold);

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
                                                  .count = 3,
                                                  .gather_s = 0.12f,
                                                  .over_s = 0.45f,
                                                  .then = MOVE_GUARD,
                                                  .next = MOVE_FALLING_CUT,
                                                  .lands_s = 0.20f,
                                                  .step_m = 0.18f };
    lessons->move[MOVE_GUARD].gather_s = 0.50f;
    static const SwordKey ON_GUARD = {
        0, { [SWORD_SINK] = 0.07f, [SWORD_SPLIT] = 0.42f, BOTH_HANDS }
    };
    lessons->move[MOVE_GUARD].keys = &ON_GUARD;
    static const SwordKey WORN = { 0, { [SWORD_REACH] = 0.30f, [SWORD_LEFT_MOUTH] = 1 } };
    lessons->move[MOVE_SHEATHED].keys = &WORN;
    SwordMove *draw = &lessons->move[MOVE_DRAW], *draw_cut = &lessons->move[MOVE_DRAW_CUT];
    draw->keys = DRAW_KEYS;
    draw->count = 5;
    draw->gather_s = 0.12f;
    draw->reaches_s = HAND_CLOSES_S;
    draw->reach.from_s = draw->reach.to_s = DRAWN_S;
    draw->over_s = DRAWN_S;
    draw->step_m = STEP_IN_M;
    draw->lands_s = draw->over_s + DRAW_CUT_MEETS_S;
    draw_cut->keys = DRAW_CUT_KEYS;
    draw_cut->count = 4;
    draw_cut->gather_s = 0.36f; /* her hand rises all through the turn, not before it */
    draw_cut->from_deg = DRAW_CUT_FROM_DEG;
    draw_cut->over_s = 0.58f;
    draw_cut->lands_s = DRAW_CUT_MEETS_S;
    SwordMove *shake = &lessons->move[MOVE_SHAKE_OFF], *sheathe = &lessons->move[MOVE_SHEATHE];
    shake->keys = SHAKE_OFF_KEYS;
    shake->from_deg = 180;
    shake->hands_low_m = 0.20f;
    shake->point_low = 0.08f;
    shake->count = 3;
    shake->gather_s = 0.40f;
    shake->over_s = 0.52f;
    sheathe->keys = SHEATHE_KEYS;
    sheathe->count = 6;
    sheathe->gather_s = COMES_TO_MOUTH_S;
    sheathe->over_s = 2.32f;
    lessons->move[MOVE_SHEATHED].gather_s = 0.55f;
    for (int32_t i = 0; i < LESSON_COUNT; i++, moment += MOMENTS) {
        if (!learn(&LESSONS[i], moment)) {
            hero_sword_forget(lessons);
            return NULL;
        }
        lessons->move[LESSONS[i].id].moment = moment;
        lessons->move[LESSONS[i].id].moments = MOMENTS;
    }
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
        if (lesson->id != MOVE_HIGH_PARRY) {
            creep_back(&out[i].hold, lesson->pace.meets_s - time_s);
        }
        keep_off_her(&out[i].hold);
        out[i].hold.base.z += lesson->id == MOVE_HIGH_PARRY ? PARRY_HIGHER_M : 0;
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

/* He who was recorded stands still with the blade over his shoulder. Hers goes on back until the
 * blow takes it along. */
static void creep_back(SwordHold *hold, float before_s) {
    const float back = shape_smooth(0.45f, CREEPS_UNTIL_S, before_s);
    const float taken = shape_smooth(CREEPS_UNTIL_S, 0.03f, before_s);
    const float share = back * (1 - taken);
    hold->axes = axes_turned(&hold->axes, (Vec3){ 0, -CREEPS_RAD * share, 0 });
    hold->base = vec3_add(hold->base, (Vec3){ -CREEPS_M * share, 0, 0 });
}

/* He wore no wide skirt: at the end of his cut the hilt is at his hip, and her left hand would
 * be in the cloth. She holds it farther out and higher. */
static void keep_off_her(SwordHold *hold) {
    const Vec3 left = vec3_sub(hold->base, vec3_scale(hold->axes.fwd, LEFT_GRIP_M));
    const float inside_m = fmaxf(CLEARS_HER_M - left.x, 0) * shape_smooth(-0.2f, -0.4f, left.z);
    hold->base = vec3_add(hold->base, (Vec3){ inside_m, 0, inside_m });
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
