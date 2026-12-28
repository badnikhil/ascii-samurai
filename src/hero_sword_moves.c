#include "hero_sword_moves.h"

/* She raises the sword this long before each cut but the one out of the sheath: what a cut that
 * feels slow can lose. */
#define RAISE_S 0.14f
#define CUT_END_S (RAISE_S + 0.33f)

/* clang-format off */
/*    s      arm  reach blade  pelvis chest  lean  sink  split  right left mouth  turn  out */
static const SwordKey SHEATHED[] = {
    { 0,    {  0, 0.30f,   0,     0,    0,     0,    0,    0,     0, 0, 0,        0, 0 } },
};
static const SwordKey GUARD[] = {
    { 0,    { -46, 0.44f, 28,    -8,  -12, 0.03f, 0.05f, 0.34f,   1, 1, 0,        0, 0 } },
};
static const SwordKey CARRY[] = {
    { 0,    { 75, 0.47f, 142,     0,    0, 0.05f, 0.03f,    0,    1, 0, 0,        0, 0 } },
};
static const SwordKey DRAW[] = {
    { 0,    {  0, 0.30f,   0,    14,   22, 0.05f, 0.05f, 0.10f,   1, 0, 1,     0.6f, 0 } },
    { 0.04f, { 0, 0.30f,   0,    16,   26, 0.06f, 0.06f, 0.20f,   1, 0, 1,        1, 0.02f } },
    { 0.24f, { 0, 0.30f,   0,    10,   20, 0.08f, 0.07f, 0.34f,   1, 0, 1,        1, 0.80f } },
};
static const SwordKey DRAW_CUT[] = {
    { 0,    { 10, 0.54f, 126,    10,   20, 0.08f, 0.07f, 0.34f,   1, 0, 1,        1, 0 } },
    { 0.29f, { -40, 0.59f, -26, -18,  -28, 0.10f, 0.10f, 0.42f,   1, 0, 1,     0.7f, 0 } },
};
static const SwordKey FALLING_CUT[] = {
    { 0,    { 64, 0.32f, 112,   -24,  -38, -0.04f, 0.03f, 0.30f,  1, 1, 0,        0, 0 } },
    { RAISE_S, { 64, 0.32f, 112,  -24,  -38, -0.04f, 0.03f, 0.30f,  1, 1, 0,        0, 0 } },
    { CUT_END_S, { -56, 0.47f, -38,  18,   26, 0.18f, 0.12f, 0.50f,   1, 1, 0,        0, 0 } },
};
static const SwordKey RISING_CUT[] = {
    { 0,    { 56, 0.46f, 108,    22,   32, 0.14f, 0.12f, 0.50f,   1, 1, 0,        0, 0 } },
    { RAISE_S, { 56, 0.46f, 108,   22,   32, 0.14f, 0.12f, 0.50f,   1, 1, 0,        0, 0 } },
    { CUT_END_S, { -52, 0.50f, -40, -20,  -30, 0.00f, 0.03f, 0.40f,   1, 1, 0,        0, 0 } },
};
static const SwordKey RUNNING_CUT[] = {
    { 0,    { 68, 0.48f, 112,   -12,  -24, 0.08f, 0.05f, 0,       1, 0, 0,        0, 0 } },
    { RAISE_S, { 68, 0.48f, 112,  -12,  -24, 0.08f, 0.05f, 0,       1, 0, 0,        0, 0 } },
    { CUT_END_S, { -40, 0.52f, -32,  12,   20, 0.02f, 0.01f, 0,       1, 0, 0,        0, 0 } },
};
/* from low behind her up and ahead: what it cuts slides away from the horse. Always so far aside that neither the horse nor her leg is in the way */
static const SwordKey SADDLE_CUT[] = {
    { 0,    { 58, 0.50f, 104,   -10,  -16, 0.04f, 0,     0,       1, 0, 0,        0, 0 } },
    { RAISE_S, { 58, 0.50f, 104,  -10,  -16, 0.04f, 0,     0,       1, 0, 0,        0, 0 } },
    { CUT_END_S, { -8, 0.56f, -12,   4,    6, 0.06f, 0,     0,       1, 0, 0,        0, 0 } },
};
/* A deep lunge: the front knee bends by 104 to 113 degrees in studies of the exercise, and fencers
 * lean 21 to 43 degrees forward in theirs (abstracts only, see no more in it than the order). She is down before the blade comes round. */
static const SwordKey LOW_CUT[] = {
    { 0,    { 62, 0.44f, 118,   -20,  -36, 0.75f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
    { 0.24f, { 62, 0.44f, 118,  -20,  -36, 0.75f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
    { 0.59f, { -44, 0.46f, -50,  16,   26, 0.85f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
};
/* her hands stop sooner and her hips turn further, or her left arm would be in her front thigh */
static const SwordKey LOW_RETURN[] = {
    { 0,    { 62, 0.44f, 118,    20,   36, 0.75f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
    { 0.24f, { 62, 0.44f, 118,   20,   36, 0.75f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
    { 0.59f, { -34, 0.46f, -50, -24,  -26, 0.85f, 0.32f, 0.55f,   1, 1, 0,        0, 0 } },
};
/* both hands on the hilt so low at her right, her left arm would go through her belly */
static const SwordKey LOW_FINISH[] = {
    { 0,    { -62, 0.58f, -28,    0,   -6, 0.12f, 0.08f, 0.45f,   1, 0, 1,        0, 0 } },
};
static const SwordKey RAISED[] = {
    { 0,    { 74, 0.62f, 90,    -4,  -16, -0.05f, 0.00f, 0.22f,   1, 0, 1,        0, 0 } },
};
static const SwordKey SWEEPS_RAIN[] = {
    { 0,    { 60, 0.50f, 104,    20,   34, -0.04f, 0.02f, 0.26f,  1, 0, 1,        0, 0 } },
    { 0.45f, { 60, 0.50f, 104,   20,   34, -0.04f, 0.02f, 0.26f,  1, 0, 1,        0, 0 } },
    { 0.78f, { -54, 0.60f, -66, -14,  -24, 0.08f, 0.07f, 0.42f,   1, 0, 1,        0, 0 } },
};
static const SwordKey POINTS[] = {
    { 0,    { 76, 0.58f, 92,    -6,  -18, -0.05f, 0.00f, 0.24f,   1, 0, 1,        0, 0 } },
    { 0.12f, { 76, 0.58f, 92,   -6,  -18, -0.05f, 0.00f, 0.24f,   1, 0, 1,        0, 0 } },
    { 0.40f, { 26, 0.66f, 34,   16,   30, 0.10f, 0.08f, 0.50f,    1, 0, 1,        0, 0 } },
};
static const SwordKey SHAKE_OFF[] = {
    { 0,    { 12, 0.50f, 46,     -6,  -10, 0.02f, 0.05f, 0.34f,   1, 0, 1,        0, 0 } },
    { 0.12f, { 12, 0.50f, 46,    -6,  -10, 0.02f, 0.05f, 0.34f,   1, 0, 1,        0, 0 } },
    { 0.32f, { -46, 0.58f, -34, -10,  -18, 0.05f, 0.06f, 0.34f,   1, 0, 1,        0, 0 } },
    { 0.38f, { -46, 0.58f, -34, -10,  -18, 0.05f, 0.06f, 0.34f,   1, 0, 1,        0, 0 } },
    { 0.68f, { 20, 0.52f, 100,    6,   10, 0.03f, 0.05f, 0.26f,   1, 0, 1,        1, 0 } },
};
static const SwordKey SHEATHE[] = {
    { 0,    {  0, 0.30f,   0,    10,   18, 0.05f, 0.05f, 0.20f,   1, 0, 1,        1, 0.73f } },
    { 0.20f, { 0, 0.30f,   0,    10,   18, 0.05f, 0.05f, 0.20f,   1, 0, 1,        1, 0.73f } },
    { 0.86f, { 0, 0.30f,   0,     2,    4, 0.02f, 0.02f, 0.06f,   1, 0, 1,        0, 0 } },
};
/* clang-format on */

#define KEYS(table) .keys = table, .count = (int32_t)(sizeof table / sizeof table[0])

const SwordMove SWORD_MOVES[MOVE_COUNT] = {
    [MOVE_SHEATHED] = { "in its sheath", KEYS(SHEATHED), .in_line = true, .gather_s = 0.25f,
                        .then = MOVE_SHEATHED, .next = MOVE_DRAW },
    [MOVE_GUARD] = { "on guard", KEYS(GUARD), .from_deg = 90, .gather_s = 0.40f, .then = MOVE_GUARD,
                     .next = MOVE_FALLING_CUT },
    [MOVE_CARRY] = { "carried", KEYS(CARRY), .from_deg = 315, .gather_s = 0.35f, .then = MOVE_CARRY,
                     .next = MOVE_RUNNING_CUT },
    [MOVE_DRAW] = { "draw", KEYS(DRAW), .in_line = true, .gather_s = 0.13f, .over_s = 0.16f,
                    .then = MOVE_DRAW_CUT, .next = MOVE_FALLING_CUT, .step_m = 0.25f,
                    .reach = { 0.67f, 0.20f, 0.20f } },
    [MOVE_DRAW_CUT] = { "draw cut", KEYS(DRAW_CUT), .cut_key = 1, .from_deg = 195,
                        .gather_s = 0.12f, .over_s = 0.42f, .then = MOVE_GUARD,
                        .next = MOVE_FALLING_CUT, .reach = { 0.54f, 0.04f, 0.16f } },
    [MOVE_FALLING_CUT] = { "falling cut", KEYS(FALLING_CUT), .cut_key = 2, .from_deg = 55,
                           .gather_s = 0.18f, .over_s = CUT_END_S + 0.15f, .then = MOVE_GUARD,
                           .waits_in = MOVE_LOW_FINISH, .next = MOVE_RISING_CUT, .step_m = 0.25f,
                           .reach = { 0.48f, 0.28f, 0.34f } },
    [MOVE_RISING_CUT] = { "rising cut", KEYS(RISING_CUT), .cut_key = 2, .from_deg = 235,
                          .gather_s = 0.18f, .over_s = CUT_END_S + 0.15f, .then = MOVE_GUARD,
                          .next = MOVE_FALLING_CUT, .reach = { 0.52f, 0.28f, 0.34f } },
    [MOVE_RUNNING_CUT] = { "running cut", KEYS(RUNNING_CUT), .cut_key = 2, .from_deg = 315,
                           .gather_s = 0.15f, .over_s = CUT_END_S + 0.10f, .then = MOVE_CARRY,
                           .next = MOVE_FALLING_CUT, .reach = { 0.52f, 0.28f, 0.34f } },
    [MOVE_SHAKE_OFF] = { "shakes it off", KEYS(SHAKE_OFF), .from_deg = 130, .gather_s = 0.18f,
                         .over_s = 0.55f, .then = MOVE_SHEATHE, .next = MOVE_FALLING_CUT },
    [MOVE_SHEATHE] = { "puts it away", KEYS(SHEATHE), .in_line = true, .gather_s = 0.24f,
                       .over_s = 0.88f, .then = MOVE_SHEATHED, .next = MOVE_DRAW },
    [MOVE_LOW_CUT] = { "low cut", KEYS(LOW_CUT), .cut_key = 2, .from_deg = 0, .gather_s = 0.40f,
                       .over_s = 0.74f, .then = MOVE_GUARD, .next = MOVE_FALLING_CUT,
                       .reach = { 0.62f, 0.36f, 0.44f }, .hands_low_m = 0.51f, .point_low = 0.21f },
    [MOVE_LOW_RETURN] = { "low cut back", KEYS(LOW_RETURN), .cut_key = 2, .from_deg = 180,
                          .gather_s = 0.40f, .over_s = 0.74f, .then = MOVE_GUARD,
                          .next = MOVE_FALLING_CUT, .reach = { 0.62f, 0.36f, 0.44f },
                          .hands_low_m = 0.54f, .point_low = 0.21f },
    [MOVE_SADDLE_CUT] = { "cut from the saddle", KEYS(SADDLE_CUT), .cut_key = 2, .from_deg = 322,
                          .gather_s = 0.18f, .over_s = CUT_END_S + 0.15f, .then = MOVE_CARRY,
                          .next = MOVE_SADDLE_CUT },
    [MOVE_LOW_FINISH] = { "low finish", KEYS(LOW_FINISH), .from_deg = 125, .gather_s = 0.45f,
                          .over_s = 2.2f, /* she looks at what she did */
                          .then = MOVE_GUARD, .next = MOVE_RISING_CUT },
    [MOVE_RAISED] = { "to the sky", KEYS(RAISED), .from_deg = 62, .gather_s = 0.9f,
                      .over_s = 0.9f, .then = MOVE_GUARD, .next = MOVE_FALLING_CUT },
    [MOVE_SWEEPS_RAIN] = { "sweeps the rain away", KEYS(SWEEPS_RAIN), .from_deg = 130,
                           .gather_s = 0.40f, .over_s = 0.78f, .then = MOVE_GUARD,
                           .next = MOVE_RISING_CUT },
    [MOVE_POINTS] = { "points: strike there", KEYS(POINTS), .from_deg = 62, .gather_s = 0.35f,
                      .over_s = POINT_IS_DOWN_S + 1.5f, .then = MOVE_GUARD,
                      .next = MOVE_RISING_CUT },
};
