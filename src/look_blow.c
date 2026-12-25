#include "look_blow.h"

#include <string.h>

#include "hash.h"
#include "hero_shape.h"
#include "hero_sword_draw.h"
#include "look_scene.h"
#include "physics_constants.h"
#include "sim.h"

#define WAY_AGAIN_M 4096.0f /* then the letters are dealt anew; a float knows it to 0.5 mm */
#define ARC_ROWS_MAX 16
#define LETTER_M 0.10f /* the height of a letter as the usual camera sees it, 14 pixels */
#define LETTER_USUAL_M 24.0f
#define LETTER_POWER 0.6f   /* taste: close by they are larger, but not as large as they would be */
#define LETTER_BROAD 0.5f   /* of its height, as the glyphs are baked */
#define ARC_ROW_APART 0.75f /* of a letter's height */
#define ARC_STEPS 14.0f     /* it goes out in so many: longer than in the flat views, taste */
#define ARC_BAND_ROWS 4.0f  /* bright from the tip inwards where it is fastest; it tapers off */
#define ARC_BAND_INNER 0.55f /* the light of the innermost of them, of the outermost's */
#define ARC_LEAN 0.60f    /* m/m; seen edge on, the band leans so far to the eye: never a thread */
#define ARC_CLOSEST 0.60f /* m/m; letters seen along their way come no closer */
#define ARC_HALO_EVERY 3  /* columns */
#define ARC_HALO_LETTERS 3.5f /* the glow round it, half its size in letter heights */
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
#define MARK_PART_M 0.16f       /* a stroke where the blade touched: so far to each side */
#define MARK_PART_MOST_RAD 1.2f /* of a thin thing only the side that was hit */
#define MARK_OUT_M 0.3f         /* what is seen may stand out so far from the solid thing */
#define MARK_DEEP_M 0.7f        /* and so far behind it: the doors behind the edge of a veranda */
#define MARK_FAN 5              /* ways to look for that, to each side */
#define MARK_FAN_RAD 0.22f      /* from one to the next */
#define MARK_BREAK_M 0.05f      /* a face so much deeper than the one beside it is another thing */
#define MARK_LEAST_PLACES 3
#define MARK_LINE_M 0.16f   /* half of a line on a wall */
#define MARK_STEEPEST 0.35f /* m/m; one as steep as the blow is often seen as a mere line */
#define DUST_S 1.6f
#define DUST_FROM 0.25f /* a hand raises none */
#define DUST_MOST 130
#define DUST_SIGNS ".:',"
#define SPARK_STEPS 24.0f /* what flies off is gone after so many */
#define SPARK_LETTER 1.0f /* of the arc's */
#define SPARK_MOST 10
#define SPLINTER_MOST 6
#define SPARK_SLOWEST_MPS 1.5f
#define SPARK_FASTEST_MPS 4.5f /* taste, as is how many there are; their way is a throw */
#define SPARK_SALT 0x5baau
#define CATCH_SPARKS 90 /* of a blade that is caught (add_catch) */
#define CATCH_LASTS_S 0.55f
#define CATCH_SLOWS_S 0.14f
#define CATCH_FLASH_S 0.0016f /* three pictures of a film that runs 34 times slower */
#define CATCH_RAYS 9
#define CATCH_LATE_S 0.0011f
#define CATCH_DROPS 160
#define CATCH_STRAWS 70
#define CATCH_SALT 0xca7cu
/* a culm of bamboo and more; a cut that lands gives 40 to 110 J, a graze or a twig less than 10 */
#define BREATH_FROM_J 10.0f
#define BREATH_AGAIN_STEPS 90
#define DIM_MOST 0.65f
#define DIM_FALLS_S 0.30f
#define DIM_HOLDS_S 0.20f
#define DIM_RISES_S 0.30f
#define SLOWEST 0.4f
#define SLOW_HOLDS_STEPS 4.0f /* with the ease 0.3 s for who plays */
#define SLOW_EASES_STEPS 6.0f
#define SAME_CUT_STEPS 8 /* the edge on its way through one thing is one mark */

/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char TIP_SIGNS[] = "=#%=", OUTER_SIGNS[] = "+=x-", INNER_SIGNS[] = "-:.'";
static const char MARK_SIGNS[] = "#%#X", SPARK_SIGNS[] = "*+'.", SPLINTER_SIGNS[] = "/-\\'",
                  CATCH_SIGNS[] = "----", DROP_SIGNS[] = "o'*o";

typedef struct { /* a place of the arc, along the way of the tip */
    BladeLine blade;
    float light;
} ArcPlace;

static void note_way(Blow *blow, const HeroSword *sword);
static void note_mark(Blow *blow, const struct Sim *sim);
static BlowMark mark_of(const Blow *blow, const BladeStrike *strike, const HeroSword *sword,
                        const struct Sim *sim);
static void lay_round(BlowMark *mark, const Shape *shape, Vec3 plane);
static void lay_on_wall(BlowMark *mark, const Shape *shape, Vec3 plane, Vec3 normal);
static float letter_height(const LookScene *look);
static void add_arc(LookScene *look, const Blow *blow, const HeroSword *sword, float alpha);
static ArcPlace arc_place(const HeroSword *sword, int32_t back, float share, float alpha);
static void add_arc_column(LookScene *look, const ArcPlace *at, const ArcPlace *next, int32_t nth);
static float band_light(float row, float light, float inner);
static int32_t every_nth(float seen);
static void add_halo(LookScene *look, Vec3 at, float light);
static const BlowTrace *trace_of(LookScene *look, const BlowMark *mark, int32_t nth);
static void note_near(LookScene *look, const BlowMark *mark);
static void trace_along(const LookScene *look, const BlowMark *mark, const Vec3 *way,
                        BlowTrace *trace);
static bool way_to_face(const LookScene *look, const BlowMark *mark, Vec3 *out_way);
static bool first_seen(const LookScene *look, Vec3 from, Vec3 way, float *in_out_m);
static void add_mark(LookScene *look, const BlowMark *mark, const BlowTrace *trace, float alpha);
static Vec3 stroke_place(const BlowMark *mark, const BlowTrace *trace, float share, float least_m);
static void add_sparks(LookScene *look, const BlowMark *mark, Vec3 from, float alpha);
static void add_catch(LookScene *look, const Sim *sim);
static void add_dust(LookScene *look, const BanditKnock *knock, uint32_t seed, float alpha);
static void add_streak(LookScene *look, Vec3 pos, Vec3 half_way, float half_thick_m, BlowLetter as);
static void add_catch_flash(LookScene *look, Vec3 at, float left);
static void add_catch_spark(LookScene *look, int32_t i, Vec3 from, Vec3 along, float held_s);
static void add_catch_straw(LookScene *look, int32_t i, Vec3 from, Vec3 along, float t);
static void add_catch_drop(LookScene *look, int32_t i, Vec3 from, float held_s);
static bool is_whole(const BlowMark *mark);
static Vec3 mark_place(const BlowMark *mark, float share, float least_m);
static void add_letter(LookScene *look, BlowLetter letter);
static int32_t trail_slot(const HeroSword *sword, int32_t back);
static float sign_of(const char signs[5], uint32_t pick);

void blow_step(Blow *blow, const Sim *sim) {
    for (int32_t i = 0; i < blow->mark_count; i++) {
        blow->marks[i].age++;
    }
    const bool holds = blow->breath_steps > 0 && blow->breath_steps < BREATH_AGAIN_STEPS;
    blow->breath_steps = holds ? blow->breath_steps + 1 : 0;
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    note_way(blow, &sim->sword);
    if (sim->sword.steps_since_strike == 0 && sim->sword.last_strike.kind != STRIKE_NONE) {
        note_mark(blow, sim);
        if (blow->breath_steps == 0 && sim->sword.last_strike.energy_j >= BREATH_FROM_J) {
            blow->breath_steps = 1;
        }
    }
}

float blow_dim(const Blow *blow, float alpha) {
    const float s = ((float)blow->breath_steps - 2 + alpha) * SIM_DT_S;
    const float back_s = DIM_FALLS_S + DIM_HOLDS_S;
    return blow->breath_steps == 0 ? 0
                                   : DIM_MOST * (shape_smooth(0, DIM_FALLS_S, s) -
                                                 shape_smooth(back_s, back_s + DIM_RISES_S, s));
}

float blow_pace(const Blow *blow) {
    const float eased = shape_smooth(SLOW_HOLDS_STEPS, SLOW_HOLDS_STEPS + SLOW_EASES_STEPS,
                                     (float)(blow->breath_steps - 1));
    return blow->breath_steps == 0 ? 1 : lerpf(SLOWEST, 1, eased);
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
    blow->marks[blow->next_mark] = mark_of(blow, strike, &sim->sword, sim);
    blow->next_mark = (blow->next_mark + 1) % BLOW_MARKS;
    blow->mark_count += blow->mark_count < BLOW_MARKS;
}

static BlowMark mark_of(const Blow *blow, const BladeStrike *strike, const HeroSword *sword,
                        const Sim *sim) {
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
    mark.middle = mark.hit = strike->at;
    mark.normal = strike->normal;
    mark.away = vec3_norm(vec3_add(strike->normal, vec3_scale(sweep->edge, 0.6f)));
    mark.is_wood = strike->collider != COLLIDER_NONE &&
                   colliders_get(&sim->colliders, strike->collider)->surface.cut_j_per_m2 > 0;
    mark.flies = strike->body != BODY_NONE;
    mark.seed = hash2_u32(blow->next_mark, (int32_t)(sim_step_count(sim) & INT32_MAX), SPARK_SALT);
    if (shape.half_m.x > 0 || shape.half_m.y > 0) {
        lay_on_wall(&mark, &shape, plane, strike->normal);
        return mark;
    }
    lay_round(&mark, &shape, plane);
    const Vec3 out = vec3_sub(strike->at, mark.middle);
    const float at_rad = atan2f(vec3_dot(out, mark.ahead), vec3_dot(out, mark.right));
    const float part_rad =
        fminf(MARK_PART_M / fmaxf(vec3_len(mark.right), 1e-3f), MARK_PART_MOST_RAD);
    const float half_rad = strike->kind == STRIKE_THROUGH ? PI_F : part_rad;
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

void look_blow_collect(LookScene *look, const Blow *blow, const Sim *sim, bool dims) {
    look->blow.letter_count = 0;
    look->blow.dim = 0;
    if (!look->has_her) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    look->blow.dim = dims ? blow_dim(blow, alpha) : 0;
    add_arc(look, blow, &sim->sword, alpha);
    add_catch(look, sim);
    for (int32_t i = 0; i < WORLD_DUST_MAX && i < sim->fight_world.dusts; i++) {
        add_dust(look, &sim->fight_world.dust[i], (uint32_t)(i + KNOCKS_MAX), alpha);
    }
    for (int32_t i = 0; i < KNOCKS_MAX && i < sim->bandits.knocks; i++) {
        const BanditKnock *knock = &sim->bandits.knock[i];
        if (!knock->is_blade) {
            add_dust(look, knock, (uint32_t)i, alpha);
        }
    }
    for (int32_t i = 0; i < blow->mark_count; i++) {
        const BlowTrace *trace = trace_of(look, &blow->marks[i], i);
        if (!trace->is_bare && !blow->marks[i].flies) {
            add_mark(look, &blow->marks[i], trace, alpha);
        }
        const Vec3 from = trace->count > 0 ? trace->at[trace->count / 2] : blow->marks[i].hit;
        add_sparks(look, &blow->marks[i], from, alpha);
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
    const float high_m = letter_height(look), row_m = ARC_ROW_APART * high_m;
    const Vec3 inwards = vec3_norm(vec3_sub(at->blade.base, at->blade.tip));
    const Vec3 to_eye = vec3_norm(vec3_sub(look->camera.eye, at->blade.tip));
    const Vec3 goes = vec3_sub(next->blade.tip, at->blade.tip);
    const Vec3 seen = vec3_sub(goes, vec3_scale(to_eye, vec3_dot(goes, to_eye)));
    const float seen_m = fmaxf(vec3_len(seen), 1e-4f);
    const Vec3 along = vec3_scale(seen, 1 / seen_m), over = vec3_cross(to_eye, along);
    if (nth % every_nth(seen_m / vec3_len(goes)) != 0) {
        return;
    }
    const float wide = vec3_dot(inwards, over); /* m of the band to be seen for each of the blade */
    const float lean = copysignf(fmaxf(ARC_LEAN - fabsf(wide), 0), wide);
    const Vec3 rows = vec3_scale(vec3_add(inwards, vec3_scale(over, lean)), row_m);
    for (int32_t row = 0; row < ARC_ROWS_MAX; row++) {
        const float inner = ((float)row + 0.5f) * row_m / (BLADE_M * (1 - SWORD_ARC_ROOT));
        if (inner > 1) {
            break;
        }
        const bool is_band = (float)row < ARC_BAND_ROWS * at->light;
        const char *signs = row == 0 ? TIP_SIGNS : is_band ? OUTER_SIGNS : INNER_SIGNS;
        const Vec3 pos = vec3_add(at->blade.tip, vec3_scale(rows, (float)row + 0.5f));
        const float light = band_light((float)row, at->light, inner);
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(along, 0.5f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = light,
                                       .white = is_band ? light : 0,
                                       .glyph = sign_of(signs, hash2_u32(nth, row, ARC_SALT)) });
    }
    if (nth % ARC_HALO_EVERY == 0) {
        add_halo(look, vec3_add(at->blade.tip, vec3_scale(rows, ARC_BAND_ROWS / 2)), at->light);
    }
}

/* a bright band at the tip, as broad as the blade was fast there, and little inside of it */
static float band_light(float row, float light, float inner) {
    const float reach = ARC_BAND_ROWS * light, veil = ARC_INNER_LIGHT * (1 - inner);
    const float edge = clampf(reach - row, 0, 1); /* the last row comes and goes softly */
    return light * fmaxf(edge * lerpf(1, ARC_BAND_INNER, row / ARC_BAND_ROWS), veil);
}

/* a soft light of its own round the band, as round her eyes */
static void add_halo(LookScene *look, Vec3 at, float light) {
    const float half_m = ARC_HALO_LETTERS * letter_height(look);
    const Vec3 to_eye = vec3_norm(vec3_sub(look->camera.eye, at));
    const Vec3 along = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, to_eye));
    add_letter(look, (BlowLetter){ .pos = at,
                                   .along = vec3_scale(along, half_m),
                                   .over = vec3_scale(vec3_cross(to_eye, along), half_m),
                                   .light = light,
                                   .glyph = BLOW_HALO });
}

/* which of the letters are drawn where aslant only `seen` of the way between two is left */
static int32_t every_nth(float seen) {
    int32_t nth = 1;
    while (nth < ARC_ROWS_MAX && (float)nth * seen < ARC_CLOSEST) {
        nth *= 2;
    }
    return nth;
}

/* Along the solid thing, and from there inwards to the first face of the scenery; if there is none
 * so near, to the nearest one about that way. Without any there is nothing to see a mark on. */
static const BlowTrace *trace_of(LookScene *look, const BlowMark *mark, int32_t nth) {
    BlowTrace *trace = &look->blow.traces[nth];
    if (trace->seed == mark->seed) {
        return trace;
    }
    *trace = (BlowTrace){ .seed = mark->seed };
    if (look->set.mesh.index_count == 0) { /* things are drawn as they are solid */
        return trace;
    }
    Vec3 way;
    note_near(look, mark);
    trace_along(look, mark, NULL, trace);
    if (trace->count == 0 && way_to_face(look, mark, &way)) {
        trace_along(look, mark, &way, trace);
    }
    trace->is_bare = trace->count == 0;
    return trace;
}

/* The faces that a ray of this mark can meet: 40 rays against all of the lane took 1 ms. */
static void note_near(LookScene *look, const BlowMark *mark) {
    const SolidMesh *mesh = &look->set.mesh;
    const Vec3 at = vec3_sub(mark->hit, look->set.at);
    const float reach_m =
        MARK_OUT_M + MARK_DEEP_M + (is_whole(mark) ? 2 * vec3_len(mark->right) : MARK_PART_M);
    const float middle[3] = { at.x, at.y, at.z };
    int32_t count = 0;
    /* ponytail: what is over BLOW_NEAR is not looked at; at the lantern there are 700 */
    for (int32_t i = 0; i + 2 < mesh->index_count && count < BLOW_NEAR; i += 3) {
        const Vec3 a = mesh->vertices[mesh->indices[i]].pos;
        const Vec3 b = mesh->vertices[mesh->indices[i + 1]].pos;
        const Vec3 c = mesh->vertices[mesh->indices[i + 2]].pos;
        const float corner[3][3] = { { a.x, b.x, c.x }, { a.y, b.y, c.y }, { a.z, b.z, c.z } };
        bool is_near = true;
        for (int32_t k = 0; k < 3 && is_near; k++) {
            const float *on = corner[k];
            is_near = fminf(on[0], fminf(on[1], on[2])) < middle[k] + reach_m &&
                      fmaxf(on[0], fmaxf(on[1], on[2])) > middle[k] - reach_m;
        }
        look->blow.near[count] = i;
        count += is_near;
    }
    look->blow.near_count = count;
}

/* Straight inwards, or all of it along `way`. Only the longest piece without a break is kept. */
static void trace_along(const LookScene *look, const BlowMark *mark, const Vec3 *way,
                        BlowTrace *trace) {
    Vec3 places[BLOW_TRACE], before = { 0, 0, 0 };
    int32_t run = 0;
    for (int32_t i = 0; i < BLOW_TRACE; i++) {
        const Vec3 at = mark_place(mark, (float)i / (BLOW_TRACE - 1), 0);
        const Vec3 off = vec3_sub(at, mark->middle);
        const Vec3 out = mark->is_line ? mark->normal : vec3_norm((Vec3){ off.x, off.y, 0 });
        const Vec3 in = way ? *way : vec3_scale(out, -1);
        const Vec3 from = vec3_sub(at, vec3_scale(in, MARK_OUT_M));
        const float deep_m = way ? MARK_DEEP_M : mark->is_line ? MARK_OUT_M : vec3_len(off);
        float in_m = MARK_OUT_M + deep_m;
        if (!first_seen(look, from, in, &in_m)) {
            run = 0;
            continue;
        }
        const Vec3 place = vec3_add(from, vec3_scale(in, in_m - MARK_OFF_M));
        const float apart_m = run > 0 ? vec3_len(vec3_sub(place, places[run - 1])) : 0;
        if (apart_m > MARK_BREAK_M + vec3_len(vec3_sub(at, before))) {
            run = 0;
        }
        places[run++] = place;
        before = at;
        if (run >= MARK_LEAST_PLACES && run > trace->count) {
            trace->count = run;
            memcpy(trace->at, places, (size_t)run * sizeof places[0]);
        }
    }
}

/* level, from where the blade hit: the nearest face about the way it went */
static bool way_to_face(const LookScene *look, const BlowMark *mark, Vec3 *out_way) {
    float near_m = MARK_DEEP_M;
    bool is_found = false;
    if (vec2_len((Vec2){ mark->normal.x, mark->normal.y }) < 0.1f) {
        return false;
    }
    for (int32_t i = -MARK_FAN; i <= MARK_FAN; i++) {
        const float to_rad = atan2f(-mark->normal.y, -mark->normal.x) + MARK_FAN_RAD * (float)i;
        const Vec3 way = { cosf(to_rad), sinf(to_rad), 0 };
        if (first_seen(look, mark->hit, way, &near_m)) {
            *out_way = way;
            is_found = true;
        }
    }
    return is_found;
}

/* whether a face lies within *in_out_m of `from`, and then how far (Moller and Trumbore 1997) */
static bool first_seen(const LookScene *look, Vec3 from, Vec3 way, float *in_out_m) {
    const LookSet *set = &look->set;
    const Vec3 at = vec3_sub(from, set->at);
    bool is_seen = false;
    for (int32_t i = 0; i < look->blow.near_count; i++) {
        const uint32_t *corner = &set->mesh.indices[look->blow.near[i]];
        const Vec3 a = set->mesh.vertices[corner[0]].pos;
        const Vec3 ab = vec3_sub(set->mesh.vertices[corner[1]].pos, a);
        const Vec3 ac = vec3_sub(set->mesh.vertices[corner[2]].pos, a);
        const Vec3 p = vec3_cross(way, ac), s = vec3_sub(at, a), q = vec3_cross(s, ab);
        const float det = vec3_dot(ab, p);
        if (fabsf(det) < 1e-9f) {
            continue;
        }
        const float u = vec3_dot(s, p) / det, v = vec3_dot(way, q) / det, m = vec3_dot(ac, q) / det;
        if (u >= 0 && v >= 0 && u + v <= 1 && m > 0 && m < *in_out_m) {
            *in_out_m = m;
            is_seen = true;
        }
    }
    return is_seen;
}

static void add_mark(LookScene *look, const BlowMark *mark, const BlowTrace *trace, float alpha) {
    const float age = (float)mark->age - 1 + alpha;
    const float left = clampf((MARK_STEPS - age) / (MARK_STEPS - MARK_BRIGHT_STEPS), 0, 1);
    if (age < 0 || left <= 0) {
        return;
    }
    const float high_m = MARK_LETTER * letter_height(look), broad_m = LETTER_BROAD * high_m;
    const float least_m = MARK_LEAST_LETTERS * high_m;
    const Vec3 ends[2] = { stroke_place(mark, trace, 0, least_m),
                           stroke_place(mark, trace, 1, least_m) };
    const float long_m = is_whole(mark) ? TAU_F * fmaxf(vec3_len(mark->right), least_m)
                                        : vec3_len(vec3_sub(ends[1], ends[0]));
    const int32_t count = 1 + (int32_t)(long_m / broad_m);
    for (int32_t i = 0; i < count; i++) {
        const float share = ((float)i + 0.5f) / (float)count, half = 0.5f / (float)count;
        if (share * MARK_OPENS_STEPS > age) {
            return;
        }
        const Vec3 pos = stroke_place(mark, trace, share, least_m);
        const Vec3 along = vec3_sub(stroke_place(mark, trace, share + half, least_m), pos);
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

/* Sparks off stone, splinters off wood: letters thrown from where the blade hit. */
static void add_sparks(LookScene *look, const BlowMark *mark, Vec3 from, float alpha) {
    const float age = (float)mark->age - 1 + alpha, left = 1 - age / SPARK_STEPS;
    if (age < 0 || left <= 0) {
        return;
    }
    const float t = age * SIM_DT_S, high_m = SPARK_LETTER * letter_height(look);
    const int32_t most = mark->is_wood ? SPLINTER_MOST : SPARK_MOST;
    const int32_t count = 4 + (int32_t)((float)(most - 4) * mark->strength);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t own = hash2_u32(i, 0, mark->seed);
        const Vec3 any = { hash_unit(i, 1, mark->seed) - 0.5f, hash_unit(i, 2, mark->seed) - 0.5f,
                           hash_unit(i, 3, mark->seed) - 0.2f };
        const float mps = lerpf(SPARK_SLOWEST_MPS, SPARK_FASTEST_MPS, unit_from_u32(own));
        const Vec3 way = vec3_norm(vec3_add(mark->away, vec3_scale(any, 1.4f)));
        Vec3 vel = vec3_scale(way, mps), pos = vec3_add(from, vec3_scale(vel, t));
        pos.z -= 0.5f * GRAVITY_MPS2 * t * t;
        vel.z -= GRAVITY_MPS2 * t;
        const Vec3 along = vec3_norm(vel), to_eye = vec3_sub(look->camera.eye, pos);
        const Vec3 over = vec3_norm(vec3_cross(to_eye, along));
        const char *signs = mark->is_wood ? SPLINTER_SIGNS : SPARK_SIGNS;
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(along, 0.5f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = left,
                                       .white = mark->is_wood ? BLOW_SPLINTER : BLOW_SPARK,
                                       .glyph = sign_of(signs, own >> 8) });
    }
}

/* A blade that is stopped between two fingers: a short flash, then sparks: long thin streaks the
 * way the steel went, falling as they cool. And the ring of the blow throws drops out of the water.
 * All from how long ago it was, nothing is stored. */
static void add_catch(LookScene *look, const Sim *sim) {
    const HeroSit *sit = &sim->sit;
    /* first one sees her fingers close */
    const float held_s = sit->held_s - look->back_s - CATCH_LATE_S;
    if (!sit->sits || sit->held_s < 0 || held_s < 0) {
        return;
    }
    const Vec3 along = vec3_scale(sit->to_thrower, -1);
    if (held_s < CATCH_FLASH_S) {
        add_catch_flash(look, sim->shock.at, 1 - held_s / CATCH_FLASH_S);
    }
    for (int32_t i = 0; i < CATCH_SPARKS && held_s < CATCH_LASTS_S; i++) {
        add_catch_spark(look, i, sim->shock.at, along, held_s);
    }
    for (int32_t i = 0; i < CATCH_STRAWS && sim->hero_has_hat; i++) {
        add_catch_straw(look, i, sim->shock.at, along, held_s - 0.004f);
    }
    for (int32_t i = 0; i < CATCH_DROPS; i++) {
        add_catch_drop(look, i, sim->shock.at, held_s);
    }
}

/* where a man comes down: a low ring of it goes out, slows and hangs for a moment */
static void add_dust(LookScene *look, const BanditKnock *knock, uint32_t seed, float alpha) {
    const float t = ((float)knock->steps + alpha) * SIM_DT_S, hard = fminf(knock->hard, 1.2f);
    if (t > DUST_S || hard < DUST_FROM) {
        return;
    }
    const float gone = 1 - expf(-3.5f * t);
    for (int32_t i = 0; i < (int32_t)(DUST_MOST * hard); i++) {
        const float turn = TAU_F * hash_unit(i, 1, seed), own = hash_unit(i, 2, seed);
        const float far_m = 0.10f + (0.25f + 0.75f * own) * 0.9f * hard * gone;
        const float up_m = 0.03f + (0.04f + 0.30f * hash_unit(i, 3, seed) * hard) * gone;
        const float half_m = lerpf(0.010f, 0.026f, hash_unit(i, 4, seed)) * (1 + t);
        const Vec3 pos = { knock->at.x + far_m * cosf(turn), knock->at.y + far_m * sinf(turn),
                           knock->at.z + up_m };
        const Vec3 across = { look->camera.eye.y - pos.y, pos.x - look->camera.eye.x, 0 };
        const float left = 1 - t / DUST_S;
        add_streak(look, pos, vec3_scale(vec3_norm(across), 0.6f * half_m), half_m,
                   (BlowLetter){ .light = left * left,
                                 .white = BLOW_DUST,
                                 .glyph = sign_of(DUST_SIGNS, hash2_u32(i, 5, seed)) });
    }
}

static void add_streak(LookScene *look, Vec3 pos, Vec3 half_way, float half_thick_m,
                       BlowLetter as) {
    const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
    as.pos = pos;
    as.along = half_way;
    as.over = vec3_scale(vec3_norm(vec3_cross(to_eye, half_way)), half_thick_m);
    add_letter(look, as);
}

static void add_catch_flash(LookScene *look, Vec3 at, float left) {
    const Vec3 right = look->camera.right, up = look->camera.up;
    for (int32_t i = 0; i < CATCH_RAYS; i++) {
        const float turn = PI_F * ((float)i + 0.5f * hash_unit(i, 1, CATCH_SALT)) / CATCH_RAYS;
        const float half_m =
            lerpf(0.03f, 0.085f, hash_unit(i, 2, CATCH_SALT)) * (0.4f + 0.6f * left);
        const Vec3 way = vec3_add(vec3_scale(right, cosf(turn)), vec3_scale(up, sinf(turn)));
        add_streak(look, at, vec3_scale(way, half_m), 0.007f,
                   (BlowLetter){ .light = left, .white = BLOW_SPARK, .glyph = '-' - ' ' });
    }
}

static void add_catch_spark(LookScene *look, int32_t i, Vec3 from, Vec3 along, float held_s) {
    const float slides = hash_unit(i, 1, CATCH_SALT); /* where of the blade, and when */
    const float t = held_s - 0.008f * slides * slides;
    const float lives_s = CATCH_LASTS_S * (0.2f + 0.8f * hash_unit(i, 2, CATCH_SALT));
    if (t < 0 || t > lives_s) {
        return;
    }
    const float any = hash_unit(i, 3, CATCH_SALT), mps = lerpf(2.0f, 11.0f, any * any);
    const float turn = TAU_F * hash_unit(i, 4, CATCH_SALT);
    const float wide = 0.75f * hash_unit(i, 5, CATCH_SALT);
    const Vec3 up = { 0, 0, 1 }, side = vec3_cross(up, along);
    /* on past her for most of them, back along the steel for some */
    const float goes = i % 5 == 0 ? -0.8f : 1;
    const Vec3 off = vec3_add(vec3_scale(side, cosf(turn)), vec3_scale(up, sinf(turn) + 0.35f));
    const Vec3 way = vec3_norm(vec3_add(vec3_scale(along, goes), vec3_scale(off, wide)));
    /* so light a crumb is slowed by the air */
    const float slowed = expf(-t / CATCH_SLOWS_S), way_m = mps * CATCH_SLOWS_S * (1 - slowed);
    Vec3 pos = vec3_add(from, vec3_scale(way, way_m)), vel = vec3_scale(way, mps * slowed);
    pos.z -= 0.45f * GRAVITY_MPS2 * t * t;
    vel.z -= 0.9f * GRAVITY_MPS2 * t;
    const float speed_mps = vec3_len(vel), left = 1 - t / lives_s;
    /* what an eye sees of it: the way it goes in a sixtieth of a second */
    const float half_m = clampf(0.5f * speed_mps / 60, 0.006f, 0.075f);
    add_streak(look, pos, vec3_scale(vel, half_m / fmaxf(speed_mps, 1e-3f)),
               lerpf(0.004f, 0.010f, hash_unit(i, 6, CATCH_SALT)) * (0.4f + 0.6f * left),
               (BlowLetter){ .light = left,
                             .white = BLOW_SPARK,
                             .glyph = sign_of(CATCH_SIGNS, (uint32_t)i) });
}

/* bits of straw and dust off the brim of her hat, that is a hand's breadth on */
static void add_catch_straw(LookScene *look, int32_t i, Vec3 from, Vec3 along, float t) {
    const float lives_s = lerpf(0.25f, 1.3f, hash_unit(i, 21, CATCH_SALT));
    if (t < 0 || t > lives_s) {
        return;
    }
    const Vec3 up = { 0, 0, 1 }, side = vec3_cross(up, along);
    const float aside = hash_unit(i, 22, CATCH_SALT) - 0.5f,
                mps = lerpf(0.8f, 3.4f, hash_unit(i, 23, CATCH_SALT));
    const Vec3 begins = vec3_add(vec3_add(from, vec3_scale(along, 0.09f + 0.10f * aside * aside)),
                                 vec3_scale(side, 0.26f * aside));
    const Vec3 way =
        vec3_norm(vec3_add(vec3_add(vec3_scale(along, 0.5f - hash_unit(i, 24, CATCH_SALT)),
                                    vec3_scale(side, 1.6f * aside)),
                           vec3_scale(up, 0.15f + 0.9f * hash_unit(i, 25, CATCH_SALT))));
    /* light: the air stops it, then it sinks */
    const float slow_s = 0.10f, way_m = mps * slow_s * (1 - expf(-t / slow_s));
    Vec3 pos = vec3_add(begins, vec3_scale(way, way_m));
    pos.z -= 0.45f * (t - 0.09f * (1 - expf(-t / 0.09f)));
    const float turn =
        9 * t * (hash_unit(i, 26, CATCH_SALT) - 0.5f) + 6 * hash_unit(i, 27, CATCH_SALT);
    const Vec3 lies = vec3_add(vec3_scale(look->camera.right, cosf(turn)),
                               vec3_scale(look->camera.up, sinf(turn)));
    const float half_m = lerpf(0.0015f, 0.0080f, powf(hash_unit(i, 28, CATCH_SALT), 2));
    add_streak(look, pos, vec3_scale(lies, half_m), 0.0028f,
               (BlowLetter){ .light = 0.8f * (1 - t / lives_s) * shape_smooth(0, 0.03f, t),
                             .white = BLOW_SPLINTER,
                             .glyph = sign_of(SPLINTER_SIGNS, (uint32_t)i) });
}

/* out of the water that is near her, as the ring comes by */
static void add_catch_drop(LookScene *look, int32_t i, Vec3 from, float held_s) {
    const float turn = TAU_F * hash_unit(i, 11, CATCH_SALT);
    const float far_m = lerpf(0.9f, 3.6f, hash_unit(i, 12, CATCH_SALT));
    const float t = held_s - far_m / SHOCK_MPS,
                up_mps = lerpf(1.2f, 3.2f, hash_unit(i, 13, CATCH_SALT)) / (0.7f + 0.3f * far_m);
    const Vec2 out = { cosf(turn), sinf(turn) };
    const Vec2 at = { from.x + far_m * out.x, from.y + far_m * out.y };
    float level_m;
    if (t < 0 || t > 2 * up_mps / GRAVITY_MPS2 ||
        !look_land_level_near(&look->land, (Vec3){ at.x, at.y, look->her.z }, &level_m) ||
        level_m < terrain_height(look->terrain, at.x, at.y) + 0.03f) {
        return;
    }
    const float out_mps = 0.3f + 0.7f * hash_unit(i, 14, CATCH_SALT);
    const Vec3 vel = { out_mps * out.x, out_mps * out.y, up_mps - GRAVITY_MPS2 * t };
    const Vec3 pos = { at.x + out_mps * t * out.x, at.y + out_mps * t * out.y,
                       level_m + up_mps * t - 0.5f * GRAVITY_MPS2 * t * t };
    const float size_m = lerpf(0.008f, 0.020f, hash_unit(i, 15, CATCH_SALT));
    add_streak(
        look, pos, vec3_scale(vec3_norm(vel), size_m * 1.3f), size_m * 0.8f,
        (BlowLetter){ .light = 0.35f, .white = 0.4f, .glyph = sign_of(DROP_SIGNS, (uint32_t)i) });
}

static bool is_whole(const BlowMark *mark) {
    return !mark->is_line && mark->to_rad - mark->from_rad > 2 * MARK_PART_MOST_RAD;
}

static Vec3 stroke_place(const BlowMark *mark, const BlowTrace *trace, float share, float least_m) {
    if (trace->count == 0) {
        return mark_place(mark, share, is_whole(mark) ? least_m : 0);
    }
    const float at = clampf(share, 0, 1) * (float)(trace->count - 1);
    const int32_t i = at < (float)(trace->count - 2) ? (int32_t)at : trace->count - 2;
    return vec3_lerp(trace->at[i], trace->at[i + 1], at - (float)i);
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
