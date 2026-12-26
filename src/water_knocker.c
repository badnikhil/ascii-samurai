#include "water_knocker.h"

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

#define BORE_M 0.060f /* the hollow, across */
#define BORE_M2 (0.25f * PI_F * BORE_M * BORE_M)
#define NODE_M (-0.08f) /* the wall inside the culm that closes it */
#define HOLLOW_M (KNOCKER_LIP_M - NODE_M)
#define WATER_KGM3 1000.0f

/* A culm of that size with a wall of 9 mm and a tail left solid: worked out, not weighed. */
#define TUBE_KG 1.0f
#define BALANCE_M (-0.10f)
#define TUBE_KGM2 0.105f /* about the axle */
#define AXLE_NMS 0.018f  /* wood that turns in wet wood */

/* Bamboo on stone: the second knock is as much weaker as people like it (TASTE, 0.25 to 0.4 look
 * right); on the wooden frame, full of water, it hardly springs. */
#define SPRINGS_ON_STONE 0.32f
#define SPRINGS_ON_FRAME 0.12f
#define LIES_RADPS 0.12f /* slower than this it does not spring at all */

/* TASTE: 6 litres a minute in dry weather, as garden books have it, and what rain adds */
#define STREAM_KGPS 0.10f
#define SWELLS_MOST 1.4f      /* so many times that comes in addition in the hardest rain */
#define SWELLS_HALF_MM_H 8.0f /* half of it comes at this */
#define SWELLS_S 25.0f        /* it follows the rain so slowly */
#define FIRST_WATER_KG 0.45f

#define POURS 0.6f /* of the speed of Torricelli: a sharp lip */
#define DROP_STEPS 2
#define DROP_LEAST_KG 0.0015f
#define LIP_UNEVEN \
    0.36f /* TASTE: by so much one drop leaves it faster and more aside than another */
/* what springs up where a drop comes down: TASTE, but for the way it falls */
#define SPRAY_KG 0.001f /* and nothing springs up from this */
#define SPRAY_UP_MPS 1.0f
#define SPRAY_ASIDE_MPS 0.5f
#define PARTS 4 /* of a step: the moment of a blow counts */

/* A hand gives way like a spring; so strong at the most. */
#define HAND_N 45.0f
#define HAND_NM_RAD 60.0f
#define HAND_NMS 4.0f
#define ROD_FASTEST_RADPS 12.0f
#define ROD_ARM_LEAST_M 0.05f

static void swell(WaterKnocker *k, float rain_mm_h, float dt_s);
static void run_through(WaterKnocker *k, float dt_s);
static void turn(WaterKnocker *k, const KnockerAround *around, float dt_s);
static void stop_at(WaterKnocker *k, float end_rad, float springs, KnockerBlow *blow);
static void meet_rod(WaterKnocker *k, const KnockerRod *rod, float dt_s);
static void fall(WaterKnocker *k, float dt_s);
static void leave_lip(WaterKnocker *k);

void water_knocker_set_up(WaterKnocker *knocker, Vec3 foot, Vec2 way, float pond_m) {
    *knocker = (WaterKnocker){ .is_there = true,
                               .axle = { foot.x, foot.y, foot.z + KNOCKER_AXLE_UP_M },
                               .way = vec2_norm(way),
                               .pond_m = pond_m,
                               .turn_rad = KNOCKER_REST_RAD,
                               .prev_rad = KNOCKER_REST_RAD,
                               .water_kg = FIRST_WATER_KG };
}

void water_knocker_step(WaterKnocker *knocker, const KnockerAround *around, float dt_s) {
    if (!knocker->is_there) {
        return;
    }
    knocker->prev_rad = knocker->turn_rad;
    knocker->stone = knocker->frame = knocker->steel = (KnockerBlow){ 0 };
    if (around->is_held && !knocker->was_held) {
        knocker->held_rad = knocker->turn_rad;
    }
    knocker->was_held = around->is_held;
    swell(knocker, around->rain_mm_h, dt_s);
    for (int32_t part = 0; part < PARTS; part++) {
        run_through(knocker, dt_s / PARTS);
        turn(knocker, around, dt_s / PARTS);
    }
    if (around->rod) {
        meet_rod(knocker, around->rod, dt_s);
    }
    fall(knocker, dt_s);
}

/* The spring that feeds it takes up the rain bit by bit; what it begins with fits the weather. */
static void swell(WaterKnocker *k, float rain_mm_h, float dt_s) {
    const float more = SWELLS_MOST * rain_mm_h / (rain_mm_h + SWELLS_HALF_MM_H);
    const float to = STREAM_KGPS * (1 + more);
    k->stream_kgps = k->stream_kgps > 0 ? lerpf(k->stream_kgps, to, dt_s / SWELLS_S) : to;
}

/* The level surface of the water leaves the lower lip and meets the upper wall so far behind it.
 * ponytail: the tube counts as a flat box in all that follows; a round one holds some 5 % else. */
static float slant_m(float turn_rad) {
    return turn_rad > 0 ? BORE_M / tanf(turn_rad) : INFINITY;
}

float knocker_holds_kg(float turn_rad) {
    const float slant = slant_m(turn_rad);
    const float full_m =
        slant < HOLLOW_M ? HOLLOW_M - 0.5f * slant : 0.5f * HOLLOW_M * HOLLOW_M / slant;
    return WATER_KGM3 * BORE_M2 * full_m;
}

float knocker_water_at_m(float water_kg, float turn_rad) {
    const float holds_kg = knocker_holds_kg(turn_rad), slant = slant_m(turn_rad);
    const float lies_kg = fminf(water_kg, holds_kg);
    const float long_m = lies_kg / (WATER_KGM3 * BORE_M2);
    float middle_m = 0;                        /* from the node */
    if (long_m > 0 && long_m > 0.5f * slant) { /* it wets the upper wall too */
        const float low = long_m + 0.5f * slant, high = long_m - 0.5f * slant;
        middle_m = (low * low + low * high + high * high) / (3 * (low + high));
    } else if (long_m > 0) { /* a wedge */
        middle_m = sqrtf(2 * long_m * slant) / 3;
    }
    /* what is on its way out lies along the whole hollow */
    const float out_kg = water_kg - lies_kg;
    return water_kg > 0 ? NODE_M + (lies_kg * middle_m + out_kg * 0.5f * HOLLOW_M) / water_kg
                        : NODE_M;
}

/* in from the spout, and what it does not hold out over the lip */
static void run_through(WaterKnocker *k, float dt_s) {
    k->water_kg += k->stream_kgps * dt_s;
    const float over_kg = k->water_kg - knocker_holds_kg(k->turn_rad);
    if (over_kg <= 0) {
        return;
    }
    const float over_m = over_kg / (WATER_KGM3 * BORE_M2), share = fminf(over_m / HOLLOW_M, 1);
    const float head_m = BORE_M * share + HOLLOW_M * fmaxf(-sinf(k->turn_rad), 0);
    const float opening_m2 = BORE_M2 * fminf(2 * share, 1);
    k->lip_mps = POURS * sqrtf(2 * GRAVITY_MPS2 * head_m);
    const float out_kg = fminf(k->lip_mps * opening_m2 * WATER_KGM3 * dt_s, over_kg);
    k->water_kg -= out_kg;
    k->at_lip_kg += out_kg;
}

static void turn(WaterKnocker *k, const KnockerAround *around, float dt_s) {
    const float at_m = knocker_water_at_m(k->water_kg, k->turn_rad);
    float torque_nm =
        -GRAVITY_MPS2 * cosf(k->turn_rad) * (TUBE_KG * BALANCE_M + k->water_kg * at_m);
    torque_nm -= AXLE_NMS * k->turn_radps;
    if (around->is_held) {
        const float most_nm = HAND_N * fabsf(around->held_m);
        torque_nm += clampf(HAND_NM_RAD * (k->held_rad - k->turn_rad) - HAND_NMS * k->turn_radps,
                            -most_nm, most_nm);
    }
    k->turn_radps += torque_nm / (TUBE_KGM2 + k->water_kg * at_m * at_m) * dt_s;
    k->turn_rad += k->turn_radps * dt_s;
    if (k->turn_rad >= KNOCKER_REST_RAD) {
        stop_at(k, KNOCKER_REST_RAD, SPRINGS_ON_STONE, &k->stone);
        k->stone.at = knocker_place(k, k->turn_rad, -KNOCKER_TAIL_M, -KNOCKER_RADIUS_M);
    } else if (k->turn_rad <= KNOCKER_DOWN_RAD) {
        stop_at(k, KNOCKER_DOWN_RAD, SPRINGS_ON_FRAME, &k->frame);
        k->frame.at = k->axle;
    }
}

static void stop_at(WaterKnocker *k, float end_rad, float springs, KnockerBlow *blow) {
    const float came_radps = fabsf(k->turn_radps);
    k->turn_rad = end_rad;
    k->turn_radps = came_radps > LIES_RADPS ? -springs * k->turn_radps : 0;
    if (came_radps > LIES_RADPS) {
        blow->mps = fmaxf(blow->mps, came_radps * KNOCKER_TAIL_M);
    }
}

/* where the rod passes the plane in which the tube turns, against the tube */
static Vec2 rod_from_tube(const WaterKnocker *k, const Vec3 rod[2], float turn_rad) {
    const Vec3 a = vec3_sub(rod[0], k->axle), by = vec3_sub(rod[1], rod[0]);
    const Vec3 beside = { -k->way.y, k->way.x, 0 };
    const float goes = vec3_dot(by, beside);
    const float share = fabsf(goes) > 1e-4f ? clampf(-vec3_dot(a, beside) / goes, 0, 1) : 0.5f;
    const Vec3 at = vec3_add(a, vec3_scale(by, share));
    const float c = cosf(turn_rad), s = sinf(turn_rad), out = at.x * k->way.x + at.y * k->way.y;
    return fabsf(vec3_dot(at, beside)) < KNOCKER_RADIUS_M
               ? (Vec2){ out * c + at.z * s, at.z * c - out * s }
               : (Vec2){ INFINITY, 0 };
}

/* The tube gives way to it and cannot pass it: it is held by two hands and many times as heavy
 * where they meet. */
static void meet_rod(WaterKnocker *k, const KnockerRod *rod, float dt_s) {
    const Vec2 was = rod_from_tube(k, rod->from, k->prev_rad);
    const Vec2 is = rod_from_tube(k, rod->to, k->turn_rad);
    if (!isfinite(is.x) || is.x < -KNOCKER_TAIL_M || is.x > KNOCKER_LIP_M ||
        fabsf(is.x) < ROD_ARM_LEAST_M) {
        return;
    }
    const float side = copysignf(1, isfinite(was.x) ? was.y : is.y);
    const float in_m = KNOCKER_RADIUS_M - side * is.y;
    if (in_m <= 0) {
        return;
    }
    const float was_radps = k->turn_radps;
    const float to_rad =
        clampf(k->turn_rad - side * in_m / is.x, KNOCKER_DOWN_RAD, KNOCKER_REST_RAD);
    k->turn_rad = to_rad;
    k->turn_radps = clampf((to_rad - k->prev_rad) / dt_s, -ROD_FASTEST_RADPS, ROD_FASTEST_RADPS);
    k->steel = (KnockerBlow){ fabsf(k->turn_radps - was_radps) * fabsf(is.x),
                              knocker_place(k, to_rad, is.x, side * KNOCKER_RADIUS_M) };
}

/* on the pond: rings, and a little of it springs up */
static void come_down(WaterKnocker *k, KnockerDrop *drop, uint32_t nth) {
    if (drop->kg <= SPRAY_KG) {
        drop->kg = 0;
        return;
    }
    k->landed_kg += drop->kg;
    k->landed_at = (Vec3){ drop->at.x, drop->at.y, k->pond_m };
    const float turn = TAU_F * hash_unit(0, 1, nth), hard = 0.5f + hash_unit(0, 2, nth);
    drop->at = k->landed_at;
    drop->vel = (Vec3){ hard * SPRAY_ASIDE_MPS * cosf(turn), hard * SPRAY_ASIDE_MPS * sinf(turn),
                        hard * SPRAY_UP_MPS };
    drop->kg = SPRAY_KG;
}

static void fall(WaterKnocker *k, float dt_s) {
    k->landed_kg = 0;
    for (int32_t i = 0; i < KNOCKER_DROPS; i++) {
        KnockerDrop *drop = &k->drops[i];
        if (drop->kg <= 0) {
            continue;
        }
        drop->prev = drop->at;
        drop->vel.z -= GRAVITY_MPS2 * dt_s;
        drop->at = vec3_add(drop->at, vec3_scale(drop->vel, dt_s));
        if (drop->at.z <= k->pond_m) {
            come_down(k, drop, k->dropped + (uint32_t)i);
        }
    }
    leave_lip(k);
}

/* What has come over the lip leaves it as drops, one behind the other. */
static void leave_lip(WaterKnocker *k) {
    k->lip_steps = k->lip_steps > 0 ? k->lip_steps - 1 : 0;
    if (k->lip_steps > 0 || k->at_lip_kg < DROP_LEAST_KG) {
        return;
    }
    const float c = cosf(k->turn_rad), s = sinf(k->turn_rad);
    const float faster = k->lip_mps * (1 + LIP_UNEVEN * (hash_unit(1, 0, k->dropped) - 0.5f));
    const float aside = k->lip_mps * LIP_UNEVEN * (hash_unit(2, 0, k->dropped) - 0.5f);
    const Vec3 vel = { k->way.x * c * faster - k->way.y * aside,
                       k->way.y * c * faster + k->way.x * aside, s * faster };
    const Vec3 lip = knocker_place(k, k->turn_rad, KNOCKER_LIP_M, -0.5f * BORE_M);
    k->drops[k->dropped++ % KNOCKER_DROPS] = (KnockerDrop){ lip, lip, vel, k->at_lip_kg };
    k->at_lip_kg = 0;
    k->lip_steps = DROP_STEPS;
}

uint32_t water_knocker_hash(const WaterKnocker *k) {
    const float state[] = { k->turn_rad,  k->turn_radps, k->water_kg, k->stream_kgps,
                            k->at_lip_kg, k->lip_mps,    k->held_rad };
    const uint8_t was_held = k->was_held;
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state);
    hash = fnv1a_bytes(hash, &was_held, sizeof was_held);
    hash = fnv1a_bytes(hash, &k->lip_steps, sizeof k->lip_steps);
    hash = fnv1a_bytes(hash, &k->dropped, sizeof k->dropped);
    return fnv1a_bytes(hash, k->drops, sizeof k->drops); /* floats alone: no padding */
}
