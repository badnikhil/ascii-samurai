#include "fight_looks.h"

#include "fighter.h"
#include "hash.h"
#include "hero_shape.h"

#define HEAD_RADPS 15.0f
#define HEAD_MOST_RADPS 7.0f
#define HEAD_TURNS_RAD 1.1f /* against the trunk */
#define HER_HEAD_RADPS 6.0f /* she is in no hurry */
#define HER_HEAD_TURNS_RAD 0.55f
#define CHEST_AFTER_S 0.12f
#define CHEST_ALL_S 0.40f
#define CHEST_FROM_RAD 0.35f /* so far the eyes and the neck do it alone */
#define CHEST_MOST_RAD 0.50f
#define FEET_AFTER_S 0.32f
#define ANEW_RAD 0.60f /* so much farther round it is something new that he turns to */
#define FEAR_PER_S 3.0f
#define BACK_M 0.36f
#define GLANCES_S 2.6f /* her, the thrown one, the other, and again */

static const MovePose AFRAID = { { 0.24f, -0.06f, -0.44f },
                                 { 0.86f, 0.10f, -0.50f },
                                 { -0.50f, 0, -0.86f },
                                 -0.20f,
                                 -0.25f,
                                 -0.07f,
                                 0.05f };

static float angle_to(float from_rad, float to_rad) {
    return remainderf(to_rad - from_rad, TAU_F);
}

static float way_to(const Fighter *f, const Fighter *o) {
    return atan2f(o->hips.y - f->hips.y, o->hips.x - f->hips.x);
}

void fight_look_begin(FighterLook *look, float face_rad) {
    *look = (FighterLook){ .faces_rad = face_rad, .wants_rad = face_rad, .looks_rad = face_rad };
    look->wanted_s = look->looked_s = 9;
}

/* whom he glances at in his fear: -1 nobody, he keeps his eyes on her */
static int32_t glances_at(const Fight *fight, int32_t which) {
    const FighterLook *look = &fight->all[which].look;
    if (look->fear < 0.3f) {
        return -1;
    }
    const float later_s = 0.5f * hash_unit(which, 5, fight->seed);
    const float t = fmodf(look->afraid_s + later_s, GLANCES_S);
    const bool at_fallen = t > 0.6f && t < 1.3f, at_other = t >= 1.3f && t < 1.95f;
    for (int32_t k = 0; k < fight->count; k++) {
        const Fighter *o = &fight->all[k];
        const bool is_down = o->phase == PHASE_FALLS;
        if (k != which && !o->make.legend && ((at_fallen && is_down) || (at_other && !is_down))) {
            return k;
        }
    }
    return -1;
}

static void feel_fear(Fight *fight, int32_t which, float to_face_rad, float dt_s) {
    Fighter *f = &fight->all[which];
    FighterLook *look = &f->look;
    const float wants = clampf(f->wish.fear, 0, 1), was = look->fear;
    look->fear += clampf(wants - was, -FEAR_PER_S * dt_s, FEAR_PER_S * dt_s);
    look->afraid_s = look->fear > 0 ? look->afraid_s + dt_s : 0;
    if (was <= 0 && look->fear > 0) {
        const Vec2 back = { -cosf(to_face_rad), -sinf(to_face_rad) };
        look->back_to = vec2_add((Vec2){ f->hips.x, f->hips.y }, vec2_scale(back, BACK_M * wants));
    }
}

void fight_look_step(Fight *fight, int32_t which, float to_face_rad, float dt_s) {
    Fighter *f = &fight->all[which];
    FighterLook *look = &f->look;
    const FighterWish *wish = &f->wish;
    feel_fear(fight, which, to_face_rad, dt_s);
    const int32_t at = wish->looks ? wish->looks_at : glances_at(fight, which);
    const bool is_one = at >= 0 && at < fight->count && at != which;
    const float looks_rad = is_one ? way_to(f, &fight->all[at]) : to_face_rad;
    look->looked_s =
        fabsf(angle_to(look->looks_rad, looks_rad)) > 0.5f * ANEW_RAD ? 0 : look->looked_s + dt_s;
    look->looks_rad = looks_rad;
    look->wanted_s =
        fabsf(angle_to(look->wants_rad, to_face_rad)) > ANEW_RAD ? 0 : look->wanted_s + dt_s;
    look->wants_rad = to_face_rad;
    if (look->wanted_s > FEET_AFTER_S || fabsf(angle_to(f->face_rad, to_face_rad)) < ANEW_RAD) {
        look->faces_rad = to_face_rad;
    }
    const float off = angle_to(f->face_rad, looks_rad);
    const float after = shape_smooth(CHEST_AFTER_S, CHEST_ALL_S, look->looked_s);
    const float far = clampf(fabsf(off) - CHEST_FROM_RAD, 0, CHEST_MOST_RAD);
    /* until it follows it stays as it was turned */
    look->chest_rad += clampf(after * (copysignf(far, off) - look->chest_rad), -4 * dt_s, 4 * dt_s);
    const float turns = f->make.legend ? HER_HEAD_TURNS_RAD : HEAD_TURNS_RAD;
    const float w = f->make.legend ? HER_HEAD_RADPS : HEAD_RADPS;
    const float trunk = f->make.legend ? 0 : f->chest_rad;
    const float to = clampf(off, trunk - turns, trunk + turns);
    look->head_radps += (w * w * (to - look->head_rad) - 2 * w * look->head_radps) * dt_s;
    look->head_radps = clampf(look->head_radps, -HEAD_MOST_RADPS, HEAD_MOST_RADPS);
    look->head_rad += look->head_radps * dt_s;
}

MovePose fight_look_posture(const FighterLook *look, const MovePose *posture) {
    return move_between(posture, &AFRAID, 0.8f * look->fear);
}
