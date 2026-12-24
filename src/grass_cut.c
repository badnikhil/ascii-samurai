#include "grass_cut.h"

#include "fnv.h"
#include "grass_blade.h"
#include "grass_trail.h"
#include "hash.h"

/* past 45 degrees the flat of the blade goes first */
#define HASUJI_CUTS 0.7f
/* the drag of the air lets nothing fling a tuft faster than this (as in grass_bodies.c) */
#define FLUNG_RAD_S 8.0f
#define LOWEST_PUSH_M 0.05f
#define PIECE_SALT 0x746f7073u
#define SHORTEST_PIECE_M 0.02f
#define KICK_SPREAD 0.5f /* of the blade's push, more or less */
#define ASTRAY_MPS 0.5f  /* and any way, as they brush against each other */
#define CELL_M2 (GROUND_CELL_M * GROUND_CELL_M)
/* The blade and the grass round it cover some 14 x 14 cells. A blade twice as long or fast needs
 * more: beyond this many the rest stays standing. */
enum { MAX_TUFTS = 512 };

typedef struct { /* one stands for the shoots of its cell */
    GroundCell cell;
    int32_t index;
    Vec3 foot, top;
} Tuft;

typedef struct { /* the blade where it meets a tuft */
    Vec3 mps;    /* over the ground */
    float edge_mps, hasuji;
    float height_m, share_up; /* over the foot of the tuft */
    float left_s;             /* of the step */
} Meeting;

typedef struct { /* what a cut takes off a tuft */
    GrassBlade blade[GRASS_CELL_BLADES];
    int32_t count;
    float length_m; /* of the stubble */
    float shoots;   /* that each blade stands for */
    float removed_m;
} Tops;

static int32_t tufts_near(const Grass *grass, const BladeCut *cut, const Terrain *terrain,
                          Tuft out[MAX_TUFTS]);
static Meeting meeting_of(const BladeCut *cut, int32_t piece, const Tuft *tuft, CutHit hit);
static Tops tops_over(const Grass *grass, const Tuft *tuft, float share_up);
static bool cuts_through(Grass *grass, const Tuft *tuft, const Meeting *by, const Tops *tops,
                         BladeCut *cut);
static void shorten(Grass *grass, Tuft *tuft, const Tops *tops);
static void throw_tops(const Grass *grass, const Tuft *tuft, const Meeting *by, const Tops *tops,
                       Clippings *clippings);
static Vec3 up_along(float length_m, Vec2 lean_rad);
static void push_aside(Grass *grass, Tuft *tuft, const Meeting *by);
static void stand_up(const Grass *grass, Tuft *tuft);

void grass_step_cuts(Grass *grass, BladeCut *cut, const Terrain *terrain, Clippings *clippings) {
    grass->mown = (GrassMown){ 0 };
    if (!grass->is_sown || cut->count == 0) {
        return;
    }
    Tuft tufts[MAX_TUFTS];
    const int32_t count = tufts_near(grass, cut, terrain, tufts);
    for (int32_t piece = 0; piece < cut->count; piece++) {
        for (int32_t i = 0; i < count; i++) {
            Tuft *tuft = &tufts[i];
            const CutHit hit = cut_sweep_hit_segment(&cut->sweep[piece], tuft->foot, tuft->top);
            if (!hit.is_hit) {
                continue;
            }
            const Meeting by = meeting_of(cut, piece, tuft, hit);
            const Tops tops = tops_over(grass, tuft, by.share_up);
            if (tops.count > 0 && cuts_through(grass, tuft, &by, &tops, cut)) {
                throw_tops(grass, tuft, &by, &tops, clippings);
                shorten(grass, tuft, &tops);
            } else {
                push_aside(grass, tuft, &by);
            }
        }
    }
}

/* those that stand under the blade's way or lean into it */
static int32_t tufts_near(const Grass *grass, const BladeCut *cut, const Terrain *terrain,
                          Tuft out[MAX_TUFTS]) {
    Vec3 min = cut->sweep[0].min, max = cut->sweep[0].max;
    for (int32_t i = 1; i < cut->count; i++) {
        const CutSweep *s = &cut->sweep[i];
        min = (Vec3){ fminf(min.x, s->min.x), fminf(min.y, s->min.y), fminf(min.z, s->min.z) };
        max = (Vec3){ fmaxf(max.x, s->max.x), fmaxf(max.y, s->max.y), fmaxf(max.z, s->max.z) };
    }
    const GroundRect near =
        ground_rect_covering((Vec2){ min.x - GRASS_TALLEST_M, min.y - GRASS_TALLEST_M },
                             (Vec2){ max.x + GRASS_TALLEST_M, max.y + GRASS_TALLEST_M });
    const GroundRect rect = ground_clip(grass->grid, ground_rect_intersect(near, grass->sway_rect));
    int32_t count = 0;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1 && count < MAX_TUFTS; ix++) {
            Tuft tuft = { .cell = { ix, iy }, .index = ground_index(grass->grid, ix, iy) };
            if (grass->cover[tuft.index] == 0) {
                continue;
            }
            const Vec2 at = ground_cell_centre(tuft.cell);
            tuft.foot = (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
            stand_up(grass, &tuft);
            const bool is_beside =
                fmaxf(tuft.foot.x, tuft.top.x) < min.x || fminf(tuft.foot.x, tuft.top.x) > max.x ||
                fmaxf(tuft.foot.y, tuft.top.y) < min.y || fminf(tuft.foot.y, tuft.top.y) > max.y;
            if (!is_beside && tuft.top.z > min.z && tuft.foot.z < max.z) {
                out[count++] = tuft;
            }
        }
    }
    return count;
}

/* a straight rod from its foot, as it leans now */
static void stand_up(const Grass *grass, Tuft *tuft) {
    const float length_m = (float)grass->length_cm[tuft->index] * GRASS_M_PER_CM;
    tuft->top = vec3_add(tuft->foot, up_along(length_m, grass_sway_at(grass, tuft->cell).lean_rad));
}

static Vec3 up_along(float length_m, Vec2 lean_rad) {
    const GrassTip tip = grass_tip(length_m, lean_rad);
    return (Vec3){ tip.east, tip.north, tip.up };
}

static Meeting meeting_of(const BladeCut *cut, int32_t piece, const Tuft *tuft, CutHit hit) {
    const CutSweep *sweep = &cut->sweep[piece];
    const Vec3 stem = vec3_sub(tuft->top, tuft->foot);
    const float share_up = hit.height_m / stem.z;
    const Vec3 at = vec3_add(tuft->foot, vec3_scale(stem, share_up));
    const Vec3 base = vec3_lerp(sweep->from.base, sweep->to.base, hit.share);
    const Vec3 blade = vec3_sub(vec3_lerp(sweep->from.tip, sweep->to.tip, hit.share), base);
    const float per_m2 = 1 / vec3_dot(blade, blade);
    const float out = vec3_dot(vec3_sub(at, base), blade) * per_m2;
    const Vec3 mps = vec3_lerp(sweep->vel_base, sweep->vel_tip, clampf(out, 0, 1));
    /* along itself the blade slices, whichever way the edge looks */
    const Vec3 across = vec3_sub(mps, vec3_scale(blade, vec3_dot(mps, blade) * per_m2));
    const float edge_mps = vec3_dot(across, sweep->edge);
    return (Meeting){ .mps = mps,
                      .edge_mps = edge_mps,
                      .hasuji = edge_mps / fmaxf(vec3_len(across), 1e-6f),
                      .height_m = hit.height_m,
                      .share_up = share_up,
                      .left_s = SIM_DT_S * (1 - ((float)piece + hit.share) / (float)cut->count) };
}

/* The blades that stand in the cell and reach over the cut. What lies on the ground is under it. */
static Tops tops_over(const Grass *grass, const Tuft *tuft, float share_up) {
    const int32_t i = tuft->index;
    const float length_m = (float)grass->length_cm[i] * GRASS_M_PER_CM;
    const float full_m = (float)grass->max_length_cm[i] * GRASS_M_PER_CM;
    const float stands = (float)grass->cover[i] / UINT8_MAX *
                         (1 - (float)grass->wear[i] / UINT8_MAX) *
                         (1 - grass_lying_share(grass->lying[i]));
    const float chance = hash_unit(tuft->cell.ix, tuft->cell.iy, PIECE_SALT);
    const int32_t blades = (int32_t)(stands * (GRASS_CELL_BLADES - 1) + chance);
    Tops tops = { .length_m = share_up * length_m };
    const GrassShoots shoots = grass_shoots(length_m, full_m);
    for (int32_t nth = 0; nth < blades; nth++) {
        const GrassBlade blade = grass_blade(grass->seed, tuft->cell, nth, shoots);
        if (blade.length_m > tops.length_m + SHORTEST_PIECE_M) {
            tops.blade[tops.count++] = blade;
            tops.removed_m += blade.length_m - tops.length_m;
        }
    }
    const float shoots_here = GRASS_SPECIES[grass->species[i]].shoots_per_m2 * CELL_M2 * stands;
    tops.shoots = blades > 0 ? shoots_here / (float)blades : 0;
    return tops;
}

/* Pays for the cut and for the push that the tops get. What the blade cannot pay it does not cut,
 * and it never gives its last: it does not stick in grass. */
static bool cuts_through(Grass *grass, const Tuft *tuft, const Meeting *by, const Tops *tops,
                         BladeCut *cut) {
    const float length_m = (float)grass->length_cm[tuft->index] * GRASS_M_PER_CM;
    if (by->hasuji < HASUJI_CUTS || by->edge_mps < grass_cut_mps(by->share_up, length_m)) {
        return false;
    }
    const float section_m2 = GRASS_SPECIES[grass->species[tuft->index]].section_m2;
    const float cut_m2 = tops->shoots * (float)tops->count * section_m2;
    const float thrown_kg = tops->shoots * tops->removed_m * section_m2 * GRASS_KG_M3;
    const float needs_j =
        cut_m2 * GRASS_CUT_J_PER_M2 + CLIPPING_KICK_ENERGY * thrown_kg * vec3_dot(by->mps, by->mps);
    if (needs_j >= cut->energy_j - cut->claimed_j) {
        return false;
    }
    cut_claim(cut, needs_j);
    GrassMown *mown = &grass->mown;
    const Vec3 at = vec3_lerp(tuft->foot, tuft->top, by->share_up);
    mown->energy_j += needs_j;
    mown->at = vec3_lerp(mown->at, at, needs_j / mown->energy_j);
    mown->shoots += tops->shoots * (float)tops->count;
    mown->kg += thrown_kg;
    return true;
}

static void throw_tops(const Grass *grass, const Tuft *tuft, const Meeting *by, const Tops *tops,
                       Clippings *clippings) {
    const GrassSway sway = grass_sway_at(grass, tuft->cell);
    for (int32_t i = 0; i < tops->count; i++) {
        const GrassBlade *blade = &tops->blade[i];
        const Vec2 lean = vec2_add(sway.lean_rad, blade->rest_lean_rad);
        const Vec3 way = vec3_norm(up_along(1, lean));
        const uint32_t salt = clippings->made ^ PIECE_SALT;
        const Vec3 astray = { hash_unit(tuft->cell.ix, tuft->cell.iy, salt) - 0.5f,
                              hash_unit(tuft->cell.iy, tuft->cell.ix, salt) - 0.5f,
                              hash_unit(tuft->cell.ix, i, salt) - 0.5f };
        const float push = 1 + KICK_SPREAD * (2 * hash_unit(i, tuft->cell.iy, salt) - 1);
        Clipping piece = { .way = way,
                           .length_m = blade->length_m - tops->length_m,
                           .cut_day = (float)grass->grid->calendar_day,
                           .vel_mps = vec3_scale(astray, 2 * ASTRAY_MPS) };
        const Vec3 foot = { blade->foot_m.x, blade->foot_m.y, tuft->foot.z };
        const float middle_m = tops->length_m + piece.length_m / 2;
        piece.at = vec3_add(foot, vec3_scale(way, middle_m));
        clipping_strike(&piece, vec3_scale(by->mps, push));
        clippings_add(clippings, &piece);
    }
}

/* The whole cell, what lies trodden in it too: it has one length.
 * trail_hash: so that the hash still knows of it when this ground sleeps */
static void shorten(Grass *grass, Tuft *tuft, const Tops *tops) {
    const float left_cm = roundf(tops->length_m / GRASS_M_PER_CM);
    grass->length_cm[tuft->index] = (uint8_t)fmaxf(left_cm, 1);
    grass->trail_hash = fnv1a_bytes(grass->trail_hash, &tuft->cell, sizeof tuft->cell);
    grass->trail_hash = fnv1a_bytes(grass->trail_hash, &grass->length_cm[tuft->index], 1);
    stand_up(grass, tuft);
}

/* For the rest of the step it goes along with the blade, and lets go with that speed. */
static void push_aside(Grass *grass, Tuft *tuft, const Meeting *by) {
    const float per_m = 1 / fmaxf(by->height_m, LOWEST_PUSH_M);
    Vec2 rate = { by->mps.x * per_m, by->mps.y * per_m };
    rate = vec2_scale(rate, fminf(1, FLUNG_RAD_S / fmaxf(vec2_len(rate), 1e-6f)));
    const int32_t i = grass_sway_index(grass, tuft->cell);
    Vec2 lean =
        vec2_add((Vec2){ grass->lean_x[i], grass->lean_y[i] }, vec2_scale(rate, by->left_s));
    lean = vec2_scale(lean, fminf(1, GRASS_MAX_LEAN_RAD / fmaxf(vec2_len(lean), 1e-6f)));
    grass->lean_x[i] = lean.x;
    grass->lean_y[i] = lean.y;
    grass->rate_x[i] = rate.x;
    grass->rate_y[i] = rate.y;
    stand_up(grass, tuft);
}
