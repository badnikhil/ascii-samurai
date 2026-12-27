/* knocker_hand: she bends down and lays her hand on the tube of the water knocker: it stands still
 * under it, runs over, and goes on when she lets go. She does it standing beside it with her sword
 * away, as long as the key is held (ACT_INTERACT).
 *
 * In a step: _wish before the gait, _stance into the gait's stance, _reach after the gait and the
 * sword, before the clothes. */
#ifndef KNOCKER_HAND_H
#define KNOCKER_HAND_H
#include "hero_gait.h"
#include "water_knocker.h"

typedef struct {
    float reach; /* 0 her arm is her own .. 1 on the tube */
    int32_t side;
    bool is_on; /* her palm lies on it */
} KnockerHand;

#define KNOCKER_HAND_AT_M 0.28f /* along the tube */

/* it is there, before her and in reach of her hand */
bool knocker_hand_is_near(const WaterKnocker *knocker, const Skeleton *body);
/* wants: she would, if it is there; body: hers after the last step */
void knocker_hand_wish(KnockerHand *hand, const WaterKnocker *knocker, const Skeleton *body,
                       bool wants, float dt_s);
void knocker_hand_stance(const KnockerHand *hand, HeroStance *stance);
void knocker_hand_reach(KnockerHand *hand, const WaterKnocker *knocker, Skeleton *body);
uint32_t knocker_hand_hash(const KnockerHand *hand);
#endif
