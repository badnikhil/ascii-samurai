/* How the culms move: each swings in the wind and knocks against its neighbours. */
#include <math.h>
#include <string.h>

#include "bamboo.h"

#define DAMPING_RATIO 0.05f /* of the wood and the twigs; the air adds its own */

/* Leaves fold as it blows harder: from a square law in a breeze to a straight one in a gale. */
#define FOLDING_MPS 9.0f
/* wind at the crowns against that at 10 m over open land: the log law 2.5 m over the plane at which
 * the canopy (0.67 of its height) stops the wind, roughness 0.5 m */
#define CROWN_WIND 0.54f
/* bent so far it is twice as stiff: the leaves no longer face the wind */
#define STIFFER_RAD 1.0f
#define CROSSING_M 1e-4f
#define KNOCK_MPS 0.12f   /* a softer touch makes no sound */
#define KNOCK_BOUNCE 0.4f /* speed after a knock against before */

typedef struct { /* two culms that have come into each other */
    int32_t a, b;
    float up_m;            /* how high */
    float arm_a, arm_b;    /* metres aside there for each radian of lean */
    float dist_m, reach_m; /* between their axes, and what it must be */
    Vec2 to_other;         /* from a to b */
} Touch;

static void fall_asleep(Bamboo *bamboo, const BambooTiles *awake);
static bool is_awake(const Bamboo *bamboo, int32_t culm);
static void sway(Bamboo *bamboo, const WindField *wind, BambooRun run, float dt_s);
static void knock(Bamboo *bamboo, BambooRun run);
static void meet(Bamboo *bamboo, int32_t a, int32_t b);
static void part(Bamboo *bamboo, const Touch *touch);

void bamboo_step(Bamboo *bamboo, const WindField *wind, Vec2 centre_m, float dt_s) {
    bamboo->step++;
    if (bamboo->count == 0) {
        return;
    }
    const BambooTiles awake = {
        floor_to_i32((centre_m.x - BAMBOO_AWAKE_M) / BAMBOO_TILE_M),
        floor_to_i32((centre_m.x + BAMBOO_AWAKE_M) / BAMBOO_TILE_M),
        floor_to_i32((centre_m.y - BAMBOO_AWAKE_M) / BAMBOO_TILE_M),
        floor_to_i32((centre_m.y + BAMBOO_AWAKE_M) / BAMBOO_TILE_M),
    };
    fall_asleep(bamboo, &awake);
    for (int32_t row = awake.y0; row <= awake.y1; row++) {
        sway(bamboo, wind, bamboo_run(bamboo, row, awake.x0, awake.x1), dt_s);
    }
    for (int32_t row = awake.y0; row <= awake.y1; row++) {
        knock(bamboo, bamboo_run(bamboo, row, awake.x0, awake.x1));
    }
}

/* Those that were awake and are too far away now stop where they are. */
static void fall_asleep(Bamboo *bamboo, const BambooTiles *awake) {
    const BambooTiles was = bamboo->awake;
    bamboo->awake = *awake;
    if (memcmp(&was, awake, sizeof was) == 0) {
        return;
    }
    for (int32_t row = was.y0; row <= was.y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, was.x0, was.x1);
        for (int32_t i = run.from; i < run.to; i++) {
            if (!is_awake(bamboo, i)) {
                bamboo->rate_x[i] = bamboo->rate_y[i] = 0;
            }
        }
    }
}

static bool is_awake(const Bamboo *bamboo, int32_t culm) {
    const int32_t x = floor_to_i32(bamboo->culms[culm].x_m / BAMBOO_TILE_M);
    const int32_t y = floor_to_i32(bamboo->culms[culm].y_m / BAMBOO_TILE_M);
    const BambooTiles *awake = &bamboo->awake;
    return x >= awake->x0 && x <= awake->x1 && y >= awake->y0 && y <= awake->y1;
}

static void sway(Bamboo *bamboo, const WindField *wind, BambooRun run, float dt_s) {
    for (int32_t i = run.from; i < run.to; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        const float spring = bamboo->spring[i];
        if (spring <= 0) {
            continue;
        }
        const float lean_x = bamboo->lean_x[i], lean_y = bamboo->lean_y[i];
        const float rate_x = bamboo->rate_x[i], rate_y = bamboo->rate_y[i];
        /* against the crown, which moves itself: so the air damps the sway */
        const float crown_m = culm->height_m * (1.0f / 6); /* aside for each radian */
        const Vec2 blows = wind_at_ref(wind, culm->x_m, culm->y_m);
        const float u = CROWN_WIND * blows.x - crown_m * rate_x;
        const float v = CROWN_WIND * blows.y - crown_m * rate_y;
        const float speed = sqrtf(u * u + v * v);
        const float push = bamboo->push[i] * speed / (1 + speed * (1 / FOLDING_MPS));
        const float bent2 = lean_x * lean_x + lean_y * lean_y;
        const float back = spring * (1 + bent2 * (1 / (STIFFER_RAD * STIFFER_RAD)));
        const float damping = 2 * DAMPING_RATIO * sqrtf(spring);
        const float turn_x = push * u - back * (lean_x - bamboo->rest_x[i]) - damping * rate_x;
        const float turn_y = push * v - back * (lean_y - bamboo->rest_y[i]) - damping * rate_y;
        bamboo->rate_x[i] = rate_x + turn_x * dt_s;
        bamboo->rate_y[i] = rate_y + turn_y * dt_s;
        bamboo->lean_x[i] = lean_x + bamboo->rate_x[i] * dt_s;
        bamboo->lean_y[i] = lean_y + bamboo->rate_y[i] * dt_s;
    }
}

static void knock(Bamboo *bamboo, BambooRun run) {
    for (int32_t i = run.from; i < run.to; i++) {
        for (int32_t k = bamboo->near_first[i]; k < bamboo->near_first[i + 1]; k++) {
            const bool stand = bamboo->mobility[i] > 0 && bamboo->mobility[bamboo->near[k]] > 0;
            if (stand && is_awake(bamboo, bamboo->near[k])) {
                meet(bamboo, i, bamboo->near[k]);
            }
        }
    }
}

/* Every culm is aside by its height cubed times a vector, so the way from one to the other grows
 * by the cube of the height too, along a straight line: the place where they are nearest is found
 * without a search. */
static void meet(Bamboo *bamboo, int32_t a, int32_t b) {
    const BambooCulm *one = &bamboo->culms[a], *other = &bamboo->culms[b];
    const float top_m = fminf(one->height_m, other->height_m);
    Touch touch = { .a = a, .b = b };
    touch.arm_a = bamboo_aside_m(one->height_m, top_m);
    touch.arm_b = bamboo_aside_m(other->height_m, top_m);
    const Vec2 feet = { other->x_m - one->x_m, other->y_m - one->y_m };
    const Vec2 by = { touch.arm_b * bamboo->lean_x[b] - touch.arm_a * bamboo->lean_x[a],
                      touch.arm_b * bamboo->lean_y[b] - touch.arm_a * bamboo->lean_y[a] };
    const float along = -vec2_dot(feet, by), way2 = vec2_dot(by, by);
    if (along <= 0) { /* they lean apart */
        return;
    }
    const float cubed = along < way2 ? along / way2 : 1;
    const Vec2 apart = vec2_add(feet, vec2_scale(by, cubed));
    const float dist2 = vec2_dot(apart, apart), thickest_m = one->radius_m + other->radius_m;
    if (dist2 >= thickest_m * thickest_m) {
        return;
    }
    touch.up_m = top_m * cbrtf(cubed);
    touch.reach_m = bamboo_radius_m(one, touch.up_m) + bamboo_radius_m(other, touch.up_m);
    touch.dist_m = sqrtf(dist2);
    if (touch.dist_m >= touch.reach_m) {
        return;
    }
    /* where the axes cross, the way between them is nothing but rounding: back to the own side */
    touch.to_other =
        touch.dist_m > CROSSING_M ? vec2_scale(apart, 1 / touch.dist_m) : vec2_norm(feet);
    touch.arm_a *= cubed;
    touch.arm_b *= cubed;
    part(bamboo, &touch);
}

/* They are set beside each other and thrown back, the lighter one more: what is pushed is the same
 * on both sides. */
static void part(Bamboo *bamboo, const Touch *touch) {
    const int32_t a = touch->a, b = touch->b;
    const float gives_a = touch->arm_a * bamboo->mobility[a];
    const float gives_b = touch->arm_b * bamboo->mobility[b];
    const float gives = touch->arm_a * gives_a + touch->arm_b * gives_b;
    const Vec2 rate = { touch->arm_b * bamboo->rate_x[b] - touch->arm_a * bamboo->rate_x[a],
                        touch->arm_b * bamboo->rate_y[b] - touch->arm_a * bamboo->rate_y[a] };
    const float closing_mps = -vec2_dot(rate, touch->to_other);
    const float blow = closing_mps > 0 ? (1 + KNOCK_BOUNCE) * closing_mps / gives : 0;
    const Vec2 moved = vec2_scale(touch->to_other, (touch->reach_m - touch->dist_m) / gives);
    const Vec2 thrown = vec2_scale(touch->to_other, blow);
    bamboo->lean_x[a] -= gives_a * moved.x;
    bamboo->lean_y[a] -= gives_a * moved.y;
    bamboo->lean_x[b] += gives_b * moved.x;
    bamboo->lean_y[b] += gives_b * moved.y;
    bamboo->rate_x[a] -= gives_a * thrown.x;
    bamboo->rate_y[a] -= gives_a * thrown.y;
    bamboo->rate_x[b] += gives_b * thrown.x;
    bamboo->rate_y[b] += gives_b * thrown.y;
    if (closing_mps > KNOCK_MPS) {
        const BambooCulm *one = &bamboo->culms[a];
        const Vec3 at = { one->x_m + touch->arm_a * bamboo->lean_x[a],
                          one->y_m + touch->arm_a * bamboo->lean_y[a],
                          one->ground_m + touch->up_m };
        bamboo_note(
            bamboo,
            (BambooKnock){ .at_m = at, .speed_mps = closing_mps, .radius_m = touch->reach_m / 2 });
    }
}
