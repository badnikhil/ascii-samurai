#include "look_blow.h"

#include "hash.h"
#include "hero_sword_draw.h"
#include "look_scene.h"
#include "sim.h"

#define WAY_AGAIN_M                                                              \
    4096.0f /* then the letters are dealt anew, once; a float knows it to 0.5 mm \
             */
#define ARC_ROWS_MAX 16
#define LETTER_M 0.10f /* the height of a letter as the usual camera sees it, 14 pixels */
#define LETTER_USUAL_M 24.0f
#define LETTER_POWER 0.6f   /* taste: close by they are larger, but not as large as they would be */
#define LETTER_BROAD 0.5f   /* of its height, as the glyphs are baked */
#define ARC_ROW_APART 0.75f /* of a letter's height */
#define ARC_CLOSEST \
    0.60f               /* of that: seen aslant, letters come no closer; every second is left out */
#define ARC_STEPS 14.0f /* it goes out in so many: longer than in the flat views, taste */
#define ARC_INNER_LIGHT 0.12f /* of the light at the tip */
#define ARC_SALT 0xa4cu
#define MARK_STEPS 30.0f
#define MARK_BRIGHT_STEPS 10.0f /* until then it is as bright as it was */
#define MARK_OPENS_STEPS 4.0f   /* the letters come one after the other, the way the blade went */
#define MARK_FROM_J 3.0f        /* less is a touch */
#define MARK_FULL_J 60.0f
#define MARK_LEAST 0.45f
#define MARK_OFF_M 0.015f       /* so far off the thing */
#define MARK_LEAST_LETTERS 1.7f /* its radius: a loop round a thin thing must still be one */
#define MARK_LETTER 0.8f        /* of the arc's */
#define MARK_PART_M 0.45f       /* round a thick thing it is no loop: so far to each side */
#define MARK_LINE_M 0.30f       /* half of a line on a wall */
#define MARK_STEEPEST                                                                         \
    0.35f                /* m/m; one that rises as the blow does is often seen as a mere line \
                          */
#define SAME_CUT_STEPS 8 /* the edge on its way through one thing is one mark */

/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char TIP_SIGNS[] = "=#%=", OUTER_SIGNS[] = "+=x-", INNER_SIGNS[] = "-:.'";
static const char MARK_SIGNS[] = "#%#X";

typedef struct { /* a place of the arc, along the way of the tip */
    BladeLine blade;
    float light;
} ArcPlace;

static void note_way(Blow *blow, const HeroSword *sword);
static void note_mark(Blow *blow, const struct Sim *sim);
static BlowMark mark_of(const BladeStrike *strike, const HeroSword *sword, const struct Sim *sim);
static void lay_round(BlowMark *mark, const Shape *shape, Vec3 plane);
static void lay_on_wall(BlowMark *mark, const Shape *shape, Vec3 plane, Vec3 normal);
static float letter_height(const LookScene *look);
static void add_arc(LookScene *look, const Blow *blow, const HeroSword *sword, float alpha);
static ArcPlace arc_place(const HeroSword *sword, int32_t back, float share, float alpha);
static void add_arc_column(LookScene *look, const ArcPlace *at, const ArcPlace *next, int32_t nth);
static int32_t every_nth(float seen);
static void add_mark(LookScene *look, const BlowMark *mark, float alpha);
static Vec3 mark_place(const BlowMark *mark, float share, float least_m);
static void add_letter(LookScene *look, BlowLetter letter);
static int32_t trail_slot(const HeroSword *sword, int32_t back);
static float sign_of(const char signs[5], uint32_t pick);

void blow_step(Blow *blow, const Sim *sim) {
    for (int32_t i = 0; i < blow->mark_count; i++) {
        blow->marks[i].age++;
    }
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    note_way(blow, &sim->sword);
    if (sim->sword.steps_since_strike == 0 && sim->sword.last_strike.kind != STRIKE_NONE) {
        note_mark(blow, sim);
    }
}

static void note_way(Blow *blow, const HeroSword *sword) {
    const int32_t now = trail_slot(sword, 0), before = trail_slot(sword, 1);
    const float by_m = vec3_len(vec3_sub(sword->trail[now][1], sword->trail[before][1]));
    blow->tip_way_m[now] = blow->tip_way_m[before] + by_m;
    if (blow->tip_way_m[now] > WAY_AGAIN_M) {
        for (int32_t i = 0; i < SWORD_TRAIL_STEPS; i++) {
            blow->tip_way_m[i] -= WAY_AGAIN_M;
        }
    }
}

static void note_mark(Blow *blow, const Sim *sim) {
    const BladeStrike *strike = &sim->sword.last_strike;
    for (int32_t i = 0; i < blow->mark_count; i++) {
        const BlowMark *old = &blow->marks[i];
        if (strike->collider != COLLIDER_NONE && old->thing == strike->collider &&
            old->age <= SAME_CUT_STEPS) {
            return;
        }
    }
    if (strike->energy_j < MARK_FROM_J) {
        return;
    }
    blow->marks[blow->next_mark] = mark_of(strike, &sim->sword, sim);
    blow->next_mark = (blow->next_mark + 1) % BLOW_MARKS;
    blow->mark_count += blow->mark_count < BLOW_MARKS;
}

static BlowMark mark_of(const BladeStrike *strike, const HeroSword *sword, const Sim *sim) {
    const SwordSweep *sweep = &sword->sweep;
    const Vec3 blade = vec3_sub(sweep->prev_tip, sweep->prev_base);
    /* square to the surface that the blade goes along */
    const Vec3 plane = vec3_norm(vec3_cross(blade, sweep->edge));
    BlowMark mark = { .strength = clampf(sqrtf(strike->energy_j / MARK_FULL_J), MARK_LEAST, 1),
                      .thing = strike->collider };
    Shape shape = shape_ball(vec3_sub(strike->at, vec3_scale(strike->normal, STONE_RADIUS_M)),
                             STONE_RADIUS_M);
    if (strike->collider != COLLIDER_NONE) { /* its shape is there even if it fell in this step */
        shape = colliders_get(&sim->colliders, strike->collider)->shape;
    } else if (strike->body != BODY_NONE) {
        shape.radius_m = sim->bodies.radius_m[strike->body];
    }
    mark.middle = strike->at;
    if (shape.half_m.x > 0 || shape.half_m.y > 0) {
        lay_on_wall(&mark, &shape, plane, strike->normal);
        return mark;
    }
    lay_round(&mark, &shape, plane);
    const Vec3 out = vec3_sub(strike->at, mark.middle);
    const float at_rad = atan2f(vec3_dot(out, mark.ahead), vec3_dot(out, mark.right));
    const float half_rad = fminf(MARK_PART_M / fmaxf(vec3_len(mark.right), 1e-3f), PI_F);
    mark.from_rad = at_rad - half_rad;
    mark.to_rad = at_rad + half_rad;
    return mark;
}

/* where the plane of the blow cuts a post or a ball */
static void lay_round(BlowMark *mark, const Shape *shape, Vec3 plane) {
    const Vec3 at = mark->middle;
    float r = shape->radius_m + MARK_OFF_M;
    if (shape->round_ends) {
        const Vec3 centre = { shape->at.x, shape->at.y, clampf(at.z, shape->z0, shape->z1) };
        const float off_m = vec3_dot(vec3_sub(at, centre), plane);
        const Vec3 any = fabsf(plane.z) < 0.9f ? (Vec3){ 0, 0, 1 } : (Vec3){ 1, 0, 0 };
        r = sqrtf(fmaxf(r * r - off_m * off_m, 0));
        mark->middle = vec3_add(centre, vec3_scale(plane, off_m));
        mark->right = vec3_scale(vec3_norm(vec3_cross(any, plane)), r);
        mark->ahead = vec3_cross(plane, mark->right);
        return;
    }
    const float up = copysignf(fmaxf(fabsf(plane.z), 1e-3f), plane.z);
    Vec2 rise = { -plane.x / up, -plane.y / up };
    rise = vec2_scale(rise, fminf(1, MARK_STEEPEST / fmaxf(vec2_len(rise), 1e-3f)));
    const Vec2 out = { at.x - shape->at.x, at.y - shape->at.y };
    mark->middle = (Vec3){ shape->at.x, shape->at.y, at.z - vec2_dot(out, rise) };
    mark->right = (Vec3){ r, 0, r * rise.x };
    mark->ahead = (Vec3){ 0, r, r * rise.y };
}

/* a short line on the side that was hit */
static void lay_on_wall(BlowMark *mark, const Shape *shape, Vec3 plane, Vec3 normal) {
    Vec3 along = vec3_cross(plane, normal);
    const float len = vec3_len(along);
    along = len > 1e-3f ? vec3_scale(along, 1 / len) : (Vec3){ 0, 0, 1 };
    float half_m = MARK_LINE_M;
    const float wide[2] = { shape->half_m.x + shape->radius_m, shape->half_m.y + shape->radius_m };
    const float room[3] = { wide[0] - fabsf(mark->middle.x - shape->at.x),
                            wide[1] - fabsf(mark->middle.y - shape->at.y),
                            fminf(shape->z1 - mark->middle.z, mark->middle.z - shape->z0) };
    const float goes[3] = { fabsf(along.x), fabsf(along.y), fabsf(along.z) };
    for (int32_t i = 0; i < 3; i++) { /* it does not stick out over an edge */
        half_m = goes[i] > 0.05f ? fminf(half_m, fmaxf(room[i], 0.04f) / goes[i]) : half_m;
    }
    mark->is_line = true;
    mark->right = vec3_scale(along, half_m);
    mark->middle = vec3_add(mark->middle, vec3_scale(normal, MARK_OFF_M));
}

void look_blow_collect(LookScene *look, const Blow *blow, const Sim *sim) {
    look->blow.letter_count = 0;
    if (!look->has_her) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    add_arc(look, blow, &sim->sword, alpha);
    for (int32_t i = 0; i < blow->mark_count; i++) {
        add_mark(look, &blow->marks[i], alpha);
    }
}

/* In steps, so that a camera that breathes does not deal the letters anew all the time. */
static float letter_height(const LookScene *look) {
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float size = LETTER_POWER * log2f(far_m / LETTER_USUAL_M);
    return LETTER_M * exp2f(roundf(3 * size) / 3);
}

/* Columns of letters stand where the way of the tip is a whole number of letters: they keep their
 * places whatever the blade does next. */
static void add_arc(LookScene *look, const Blow *blow, const HeroSword *sword, float alpha) {
    const float broad_m = LETTER_BROAD * letter_height(look);
    for (int32_t back = 0; back <= (int32_t)ARC_STEPS; back++) {
        const float from_m = blow->tip_way_m[trail_slot(sword, back + 1)];
        const float by_m = blow->tip_way_m[trail_slot(sword, back)] - from_m;
        const int32_t first = (int32_t)ceilf(from_m / broad_m);
        for (int32_t nth = first; by_m > 0 && (float)nth * broad_m < from_m + by_m; nth++) {
            const float share = ((float)nth * broad_m - from_m) / by_m;
            const ArcPlace at = arc_place(sword, back, share, alpha);
            if (at.light > 0) {
                const ArcPlace next = arc_place(sword, back, share + 0.5f * broad_m / by_m, alpha);
                add_arc_column(look, &at, &next, nth);
            }
        }
    }
}

/* `share` of the way through the step that was `back` steps before the last; no light before the
 * blade as it is drawn has come there */
static ArcPlace arc_place(const HeroSword *sword, int32_t back, float share, float alpha) {
    const int32_t from = trail_slot(sword, back + 1), to = trail_slot(sword, back);
    const BladeLine a = { sword->trail[from][0], sword->trail[from][1] };
    const BladeLine b = { sword->trail[to][0], sword->trail[to][1] };
    const float age = (float)back - share + alpha;
    const float mps = lerpf(sword->trail_mps[from], sword->trail_mps[to], share);
    const float fast =
        clampf((mps - SWORD_ARC_FROM_MPS) / (SWORD_ARC_FULL_MPS - SWORD_ARC_FROM_MPS), 0, 1);
    const float left = clampf(1 - age / ARC_STEPS, 0, 1);
    const bool is_seen = age >= 0 && sword->trail_cuts[to]; /* not while she only raises it */
    return (ArcPlace){ blade_line_between(&a, &b, share), is_seen ? fast * left : 0 };
}

/* The letters face the eye and run along the way of the blade. */
static void add_arc_column(LookScene *look, const ArcPlace *at, const ArcPlace *next, int32_t nth) {
    const Vec3 blade = vec3_sub(at->blade.tip, at->blade.base);
    const float high_m = letter_height(look), row_m = ARC_ROW_APART * high_m;
    const Vec3 to_eye = vec3_norm(vec3_sub(look->camera.eye, at->blade.tip));
    const Vec3 goes = vec3_sub(next->blade.tip, at->blade.tip);
    const Vec3 seen = vec3_sub(goes, vec3_scale(to_eye, vec3_dot(goes, to_eye)));
    const float seen_m = fmaxf(vec3_len(seen), 1e-4f);
    const Vec3 along = vec3_scale(seen, 1 / seen_m), over = vec3_cross(to_eye, along);
    const float row_seen = fabsf(vec3_dot(blade, over)) / BLADE_M;
    const int32_t rows_apart = every_nth(row_seen);
    if (nth % every_nth(seen_m / vec3_len(goes)) != 0) {
        return;
    }
    for (int32_t row = 0; row < ARC_ROWS_MAX; row += rows_apart) {
        const float in_m = ((float)row + 0.5f) * row_m, share = 1 - in_m / BLADE_M;
        if (share < SWORD_ARC_ROOT) {
            return;
        }
        const float inner = (1 - share) / (1 - SWORD_ARC_ROOT);
        const char *signs = row == 0 ? TIP_SIGNS : inner < 0.5f ? OUTER_SIGNS : INNER_SIGNS;
        const float dim = lerpf(1, ARC_INNER_LIGHT, inner);
        add_letter(look, (BlowLetter){ .pos = vec3_lerp(at->blade.base, at->blade.tip, share),
                                       .along = vec3_scale(along, 0.5f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = at->light * dim,
                                       .white = row == 0 ? at->light : 0,
                                       .glyph = sign_of(signs, hash2_u32(nth, row, ARC_SALT)) });
    }
}

/* which of the letters are drawn where aslant only `seen` of the way between two is left */
static int32_t every_nth(float seen) {
    int32_t nth = 1;
    while (nth < ARC_ROWS_MAX && (float)nth * seen < ARC_CLOSEST) {
        nth *= 2;
    }
    return nth;
}

static void add_mark(LookScene *look, const BlowMark *mark, float alpha) {
    const float age = (float)mark->age - 1 + alpha;
    const float left = clampf((MARK_STEPS - age) / (MARK_STEPS - MARK_BRIGHT_STEPS), 0, 1);
    if (age < 0 || left <= 0) {
        return;
    }
    const float high_m = MARK_LETTER * letter_height(look), broad_m = LETTER_BROAD * high_m;
    const float least_m = MARK_LEAST_LETTERS * high_m;
    const float r = fmaxf(vec3_len(mark->right), least_m);
    const float long_m = mark->is_line ? 2 * r : r * (mark->to_rad - mark->from_rad);
    const int32_t count = 1 + (int32_t)(long_m / broad_m);
    for (int32_t i = 0; i < count; i++) {
        const float share = ((float)i + 0.5f) / (float)count, half = 0.5f / (float)count;
        if (share * MARK_OPENS_STEPS > age) {
            return;
        }
        const Vec3 pos = mark_place(mark, share, least_m);
        const Vec3 along = vec3_sub(mark_place(mark, share + half, least_m), pos);
        const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
        const Vec3 over = vec3_scale(vec3_norm(vec3_cross(to_eye, along)), 0.5f * high_m);
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = along,
                                       .over = over,
                                       .light = left * left * mark->strength,
                                       .white = 1,
                                       .glyph = sign_of(MARK_SIGNS, hash2_u32(i, 0, ARC_SALT)) });
    }
}

static Vec3 mark_place(const BlowMark *mark, float share, float least_m) {
    if (mark->is_line) {
        return vec3_add(mark->middle, vec3_scale(mark->right, 2 * share - 1));
    }
    const float turn = lerpf(mark->from_rad, mark->to_rad, share);
    const float wider = fmaxf(1, least_m / fmaxf(vec3_len(mark->right), 1e-3f));
    return vec3_add(mark->middle, vec3_add(vec3_scale(mark->right, wider * cosf(turn)),
                                           vec3_scale(mark->ahead, wider * sinf(turn))));
}

static void add_letter(LookScene *look, BlowLetter letter) {
    LookBlow *out = &look->blow;
    if (out->letter_count < BLOW_LETTERS) {
        letter.pos = vec3_sub(letter.pos, look->origin);
        out->letters[out->letter_count++] = letter;
    }
}

static int32_t trail_slot(const HeroSword *sword, int32_t back) {
    return (sword->trail_head - back + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
}

static float sign_of(const char signs[5], uint32_t pick) {
    return (float)(signs[pick & 3u] - ' ');
}
