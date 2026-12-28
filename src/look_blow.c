#include "look_boat.h"
#include "look_blow.h"

#include "look_bell.h"

#include "hash.h"
#include "hero_sword_draw.h"
#include "look_blow_flying.h"
#include "look_blow_letters.h"
#include "look_village_fire.h"
#include "look_blow_trace.h"
#include "look_scene.h"
#include "look_storm.h"
#include "look_swim.h"
#include "look_jars.h"
#include "look_wood.h"
#include "sim.h"

#define ARC_ROWS_MAX 16
#define ARC_ROW_APART 0.75f  /* of a letter's height */
#define ARC_STEPS 14.0f      /* it goes out in so many: longer than in the flat views, taste */
#define ARC_BAND_ROWS 4.0f   /* bright from the tip inwards where it is fastest; it tapers off */
#define ARC_BAND_INNER 0.55f /* the light of the innermost of them, of the outermost's */
#define ARC_LEAN 0.60f    /* m/m; seen edge on, the band leans so far to the eye: never a thread */
#define ARC_CLOSEST 0.60f /* m/m; letters seen along their way come no closer */
#define ARC_HALO_EVERY 3  /* columns */
#define ARC_HALO_LETTERS 3.5f /* the glow round it, half its size in letter heights */
#define ARC_INNER_LIGHT 0.12f /* of the light at the tip */
#define ARC_SALT 0xa4cu
#define EDGE_LETTER 0.7f /* of the arc's: the line of light along the blade itself */
#define SPARKS 900 /* of the hardest blow on stone */
#define SPLINTERS 60 /* and on wood */
#define SPARK_MPS 9.0f /* the fastest */
#define MARK_STEPS 30.0f
#define MARK_BRIGHT_STEPS 10.0f /* until then it is as bright as it was */
#define MARK_OPENS_STEPS 4.0f   /* the letters come one after the other, the way the blade went */
#define MARK_LEAST_LETTERS 1.7f /* its radius: a loop round a thin thing must still be one */
#define MARK_LETTER 0.8f        /* of the arc's */

/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char TIP_SIGNS[] = "=#%=", OUTER_SIGNS[] = "+=x-", INNER_SIGNS[] = "-:.'",
                  MARK_SIGNS[] = "#%#X";

typedef struct { /* a place of the arc, along the way of the tip */
    BladeLine blade;
    float light;
} ArcPlace;

static void add_arc(LookScene *look, const Blow *blow, const HeroSword *sword, float alpha);
static ArcPlace arc_place(const HeroSword *sword, int32_t back, float share, float alpha);
static void add_arc_column(LookScene *look, const ArcPlace *at, const ArcPlace *next, int32_t nth);
static float band_light(float row, float light, float inner);
static int32_t every_nth(float seen);
static void add_halo(LookScene *look, Vec3 at, float light);
static void throw_sparks(LookScene *look, const BlowMark *mark, Vec3 from);
static void add_edge(LookScene *look, const HeroSword *sword, float alpha);
static void add_mark(LookScene *look, const BlowMark *mark, const BlowTrace *trace, float alpha);

void look_blow_collect(LookScene *look, const Blow *blow, const Sim *sim, bool dims) {
    look->blow.letter_count = 0;
    look->blow.dim = 0;
    if (!look->has_her) {
        return;
    }
    const float alpha = 1 - look->back_s / SIM_DT_S;
    look->blow.dim = dims ? blow_dim(blow, alpha) : 0;
    add_arc(look, blow, &sim->sword, alpha);
    add_edge(look, &sim->sword, alpha);
    look_flash_add(look, sim);
    look_storm_add(look, sim);
    look_blow_add_catch(look, sim);
    look_swim_drops(look, sim);
    look_boat_drops(look, sim);
    look_village_fire(look, sim);
    look_horse_letters(look, sim);
    look_wood_add_blow(look, &sim->wood, &sim->trees, alpha);
    look_jars_add_letters(look, sim, alpha);
    look_bell_ring(look, sim);
    for (int32_t i = 0; i < WORLD_DUST_MAX && i < sim->fight_world.dusts; i++) {
        look_blow_add_dust(look, &sim->fight_world.dust[i], (uint32_t)(i + KNOCKS_MAX), alpha);
    }
    for (int32_t i = 0; i < KNOCKS_MAX && i < sim->bandits.knocks; i++) {
        const BanditKnock *knock = &sim->bandits.knock[i];
        if (!knock->is_blade) {
            look_blow_add_dust(look, knock, (uint32_t)i, alpha);
        }
    }
    for (int32_t i = 0; i < blow->mark_count; i++) {
        const BlowTrace *trace = look_blow_trace(look, &blow->marks[i], i);
        if (!trace->is_bare && !blow->marks[i].flies && !blow->marks[i].is_board) {
            add_mark(look, &blow->marks[i], trace, alpha);
        }
        const Vec3 from = trace->count > 0 ? trace->at[trace->count / 2] : blow->marks[i].hit;
        throw_sparks(look, &blow->marks[i], from);
    }
}

/* once, in the first picture that knows the mark */
static void throw_sparks(LookScene *look, const BlowMark *mark, Vec3 from) {
    if (mark->age < look->fires.new_steps) {
        const float most = mark->is_wood ? SPLINTERS : SPARKS;
        look_fires_burst(&look->fires, (LookBurst){ .at = vec3_sub(from, look->origin),
                                                    .mps = vec3_scale(mark->away, SPARK_MPS),
                                                    .count = (int32_t)(most * mark->strength),
                                                    .is_wood = mark->is_wood });
    }
}

/* Columns of letters stand where the way of the tip is a whole number of letters: they keep their
 * places whatever the blade does next. */
static void add_arc(LookScene *look, const Blow *blow, const HeroSword *sword, float alpha) {
    const float broad_m = LETTER_BROAD * letter_height(look);
    for (int32_t back = 0; back <= (int32_t)ARC_STEPS; back++) {
        const float from_m = blow->tip_way_m[blow_trail_slot(sword, back + 1)];
        const float by_m = blow->tip_way_m[blow_trail_slot(sword, back)] - from_m;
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

/* The light on its edge while it cuts, where the blade is now: a line of letters along it. */
static void add_edge(LookScene *look, const HeroSword *sword, float alpha) {
    const ArcPlace now = arc_place(sword, 0, alpha, alpha);
    const Vec3 way = vec3_sub(now.blade.tip, now.blade.base);
    const float high_m = EDGE_LETTER * letter_height(look), long_m = vec3_len(way);
    const int32_t count = now.light > 0 ? (int32_t)(long_m / (LETTER_BROAD * high_m)) : 0;
    for (int32_t i = 0; i < count; i++) {
        const float share = ((float)i + 0.5f) / (float)count;
        const Vec3 pos = vec3_add(now.blade.base, vec3_scale(way, share));
        const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
        const Vec3 over = vec3_norm(vec3_cross(to_eye, way));
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(way, 0.5f / (float)count),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = sqrtf(now.light),
                                       .white = 1,
                                       .glyph = sign_of(TIP_SIGNS, hash2_u32(i, 1, ARC_SALT)) });
    }
}

/* `share` of the way through the step that was `back` steps before the last; no light before the
 * blade as it is drawn has come there */
static ArcPlace arc_place(const HeroSword *sword, int32_t back, float share, float alpha) {
    const int32_t from = blow_trail_slot(sword, back + 1), to = blow_trail_slot(sword, back);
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

static void add_mark(LookScene *look, const BlowMark *mark, const BlowTrace *trace, float alpha) {
    const float age = (float)mark->age - 1 + alpha;
    const float left = clampf((MARK_STEPS - age) / (MARK_STEPS - MARK_BRIGHT_STEPS), 0, 1);
    if (age < 0 || left <= 0) {
        return;
    }
    const float high_m = MARK_LETTER * letter_height(look), broad_m = LETTER_BROAD * high_m;
    const float least_m = MARK_LEAST_LETTERS * high_m;
    const Vec3 ends[2] = { look_blow_stroke_place(mark, trace, 0, least_m),
                           look_blow_stroke_place(mark, trace, 1, least_m) };
    const float long_m = look_blow_is_whole(mark) ? TAU_F * fmaxf(vec3_len(mark->right), least_m)
                                                  : vec3_len(vec3_sub(ends[1], ends[0]));
    const int32_t count = 1 + (int32_t)(long_m / broad_m);
    for (int32_t i = 0; i < count; i++) {
        const float share = ((float)i + 0.5f) / (float)count, half = 0.5f / (float)count;
        if (share * MARK_OPENS_STEPS > age) {
            return;
        }
        const Vec3 pos = look_blow_stroke_place(mark, trace, share, least_m);
        const Vec3 along =
            vec3_sub(look_blow_stroke_place(mark, trace, share + half, least_m), pos);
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
