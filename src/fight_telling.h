/* fight_telling: what the parts of the story share: who is who, where places are as she faces, how
 * a man is sent somewhere, how her sword goes from one pose to the next. Only for fight_tale*.c. */
#ifndef FIGHT_TELLING_H
#define FIGHT_TELLING_H
#include "fight_tale.h"

#define TALE_SHE BANDIT_KINDS
#define TALE_RUSH_MPS 3.5f /* the heavy one, all his weight in it */

typedef struct { /* one step of it */
    Fight *fight;
    FightTale *tale;
    FighterWish *wish;
    const Terrain *terrain;
    float dt_s;
} Telling;

/* one hand, the point low beside her: all she does while nothing has to be done */
extern const MovePose TALE_AT_REST;

/* The beats, in the order in which they are told. Each says what everybody wants in this step and
 * goes on to the next one when it is over. */
void tale_they_come(const Telling *t);
void tale_he_rushes(const Telling *t);
void tale_stopped(const Telling *t);
void tale_thrown(const Telling *t);
void tale_still(const Telling *t);
void tale_both_come(const Telling *t);
void tale_gone(const Telling *t);
void tale_behind_them(const Telling *t);
void tale_gather(const Telling *t);
void tale_all_come(const Telling *t);
void tale_all_on_her(const Telling *t);
void tale_they_lie(const Telling *t);
void tale_they_rise(const Telling *t);
void tale_last_rush(const Telling *t);
void tale_leap(const Telling *t);
void tale_landed(const Telling *t);
void tale_wipes(const Telling *t);
void tale_sheathes(const Telling *t);
void tale_all_fall(const Telling *t);
/* she stands, and leaps past them the way she faces */
void tale_leaps(FightTale *tale);
/* the end: all three where they were as she passed, their swords still raised */
void tale_they_stand(const Telling *t);
/* besides: the first man who was thrown gets up and takes his sword */
void tale_first_man_returns(const Telling *t);

static inline Fighter *tale_man(const Telling *t, BanditKind kind) {
    return &t->fight->all[t->tale->of[kind]];
}
static inline Fighter *tale_her(const Telling *t) {
    return &t->fight->all[t->tale->of[TALE_SHE]];
}
static inline FighterWish *tale_wish(const Telling *t, int32_t who) { /* a BanditKind or TALE_SHE */
    return &t->wish[t->tale->of[who]];
}
static inline Vec2 tale_level(Vec3 v) {
    return (Vec2){ v.x, v.y };
}

void tale_next(FightTale *tale, TaleBeat beat);
void tale_sign(FightTale *tale, TaleSignKind kind, Vec3 at, Vec3 to, float hard);
/* her sword sets out for that pose and is there in in_s */
void tale_hold(FightTale *tale, const MovePose *pose, float in_s);
void tale_she_faces_them(const Telling *t);

/* a place, from hers: along the way they come, and to the left of that */
Vec2 tale_beside_her(const FightTale *tale, float ahead_m, float left_m);
/* on the line the quick one comes in by: behind her and aslant, so that his blade and the thrower's
 * cross and do not lie along each other */
Vec2 tale_quick_from(const FightTale *tale, float far_m);

/* He walks or runs to `to` and stands there, looking at her; returns how far it is. */
float tale_goes_to(const Telling *t, BanditKind kind, Vec2 to, float mps);
/* He runs at her and begins the blow while he runs, to land it at `to`. */
void tale_runs_in(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to);
/* until that blow lands, if he does so from now on */
float tale_lands_in_s(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to);
float tale_blow_s(const Fighter *f, FighterMove move); /* from its beginning to where it lands */
/* He goes to where his sword stands and pulls it out; true while he is at it. */
bool tale_fetches_sword(const Telling *t, BanditKind kind);
#endif
