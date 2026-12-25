/* fight_looks: where a fighter's eyes are, and what fear does to him. Whoever turns to something
 * turns his head first, then the trunk after it, and the feet last, when he has seen it. In fear
 * he goes half a step back, the point of his sword sinks, and he looks round for the others. */
#ifndef FIGHT_LOOKS_H
#define FIGHT_LOOKS_H
#include "fight_moves.h"

typedef struct {
    float head_rad, head_radps; /* against the hips */
    float chest_rad;            /* the trunk turns after the eyes by this, against the hips */
    float faces_rad;            /* in the world: where the hips are to face */
    float wants_rad, wanted_s;  /* where they will, and so long he has looked there */
    float looks_rad, looked_s;
    float fear, afraid_s; /* it comes and goes softly; since it came */
    Vec2 back_to;         /* half a step from her */
} FighterLook;

struct Fight;
void fight_look_begin(FighterLook *look, float face_rad);
/* to_face_rad: where he wants to face, in the world; at his own pace */
void fight_look_step(struct Fight *fight, int32_t which, float to_face_rad, float dt_s);
/* the posture he waits in, as fear leaves it */
MovePose fight_look_posture(const FighterLook *look, const MovePose *posture);
#endif
