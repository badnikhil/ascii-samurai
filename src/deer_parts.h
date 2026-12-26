/* deer_parts: between the files of the herd: deer.c, which steps it, deer_mind.c, which notices and
 * decides, deer_day.c, what the hours bring and the tame one does, deer_move.c and deer_head.c. For
 * these only. */
#ifndef DEER_PARTS_H
#define DEER_PARTS_H
#include "deer.h"

#define DEER_ALARM_MOST 2.0f
#define WADES_M 0.35f
#define SAFE_M 60.0f /* so far they run */
#define FAR_FROM_PLACE_M 7.0f
#define DEER_BOW_DOWN_S 2.0f /* with the moment below; taste */
#define DEER_BOW_S 3.9f
#define STEEPEST 0.60f /* rise over run they still climb */

typedef struct { /* the herd as it was at the start of the step: all decide by the same */
    DeerMood mood[DEER_MAX];
    float mood_s[DEER_MAX];
    Vec2 at_m[DEER_MAX], feared_m[DEER_MAX];
} Seen;

typedef struct {
    DeerHerd *herd;
    const DeerSurroundings *around;
    const Bodies *bodies;
    Seen seen;
} Moment;

void deer_mind_step(const Moment *now); /* what each of them notices, then what it does about it */
HerdHour deer_hour_at(const DeerHerd *herd, const DeerSurroundings *around);
void deer_find_water(DeerHerd *herd, MappedLand land);
/* 0..1: how little it minds her, as she goes just now */
float deer_familiar(const Moment *now, const Deer *deer);
void deer_know_her(const Moment *now); /* they get used to her, and see her bow */
bool deer_tame_decides(const Moment *now, Deer *deer); /* false: it does as the others */
DeerBearing deer_bearing_of(const DeerHerd *herd, const Deer *deer, int32_t self);
void deer_go(const Moment *now, Deer *deer, int32_t self);
void deer_keep_apart(DeerHerd *herd);
void deer_give_way(const DeerSurroundings *around, Deer *deer); /* to her */
void deer_carry_balls(const Deer *deer, Bodies *bodies, float dt_s);
Vec3 deer_ball_of(const Deer *deer, int32_t ball, Vec3 pos);
#define BALL_RADIUS 0.19f /* of the withers */
void deer_change_to(DeerHerd *herd, Deer *deer, DeerMood mood);
/* each has its own place round the middle of the herd */
Vec2 deer_place_in_herd(const DeerHerd *herd, Vec2 middle_m, int32_t self);

static inline Vec2 at_of(const Deer *deer) {
    return (Vec2){ deer->body.pos.x, deer->body.pos.y };
}
#endif
