#include "sword_room.h"

#include <math.h>

#include "blade_strike.h"
#include "hero_sword_place.h"
#include "rotation.h"

#define KEEPS_OFF_M 0.03f /* on guard */
#define RAISE_MOST (0.5f * PI_F)
#define RAISE_TRY (RAISE_MOST / 6)
#define RAISE_ROUNDS 5 /* halvings of RAISE_TRY */

typedef struct {
    SwordMoveId move;
    float raise_rad; /* the point, above where the table has it */
} Begin;

static float begins_off_m(const HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                          Begin at);

bool sword_has_room(const HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                    SwordMoveId id) {
    return begins_off_m(sword, body, colliders, (Begin){ id, 0 }) > 0;
}

float sword_guard_raise(const HeroSword *sword, const Skeleton *body, const Colliders *colliders) {
    float low = 0, high = 0;
    while (begins_off_m(sword, body, colliders, (Begin){ MOVE_GUARD, high }) < KEEPS_OFF_M) {
        if (high >= RAISE_MOST) {
            return RAISE_MOST;
        }
        low = high;
        high += RAISE_TRY;
    }
    for (int32_t i = 0; i < RAISE_ROUNDS && high > 0; i++) {
        const float middle = 0.5f * (low + high);
        if (begins_off_m(sword, body, colliders, (Begin){ MOVE_GUARD, middle }) < KEEPS_OFF_M) {
            low = middle;
        } else {
            high = middle;
        }
    }
    return high;
}

/* how far her arms and the blade would be from everything where the move has them as it begins; a
 * cut waits there for the blow */
static float begins_off_m(const HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                          Begin at) {
    const SwordMove *move = hero_sword_move(sword, at.move);
    const float *key = move->keys[0].channel;
    /* her chest will have turned about the upright */
    const float chest_rad =
        move->moment ? move->moment[0].chest_rad : key[SWORD_CHEST] * RAD_PER_DEG;
    const Vec3 turn = { 0, 0, chest_rad - sword->channel[SWORD_CHEST] };
    const BodyAxes chest = body_axes_from(rotation_apply(turn, body->chest.left),
                                          rotation_apply(turn, body->chest.up));
    const SwordHold hold =
        move->moment
            ? hero_sword_first_hold(move, at.raise_rad)
            : hero_sword_move_hold(move,
                                   (SwordPlace){ move->from_deg * RAD_PER_DEG,
                                                 key[SWORD_ARM] * RAD_PER_DEG, key[SWORD_REACH],
                                                 key[SWORD_BLADE] * RAD_PER_DEG + at.raise_rad },
                                   &chest, &sword->ground);
    Vec3 from = hero_shoulders_middle(body);
    if (move->hands_low_m > 0) { /* and she will have gone down */
        from.z -= key[SWORD_SINK] - sword->channel[SWORD_SINK];
    }
    const Vec3 base = vec3_add(from, body_axes_vector(&chest, hold.base));
    const Vec3 tip = vec3_add(base, vec3_scale(body_axes_vector(&chest, hold.axes.fwd), BLADE_M));
    return fminf(blade_gap_m(&(BladeLine){ base, tip }, colliders),
                 blade_gap_m(&(BladeLine){ from, base }, colliders));
}
