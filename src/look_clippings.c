#include "look_clippings.h"

#include <stdlib.h>
#include <string.h>

#include "ground.h"
#include "hash.h"

#define PILE_SHOWS                                                                \
    2 /* the first to come down in a cell; the rest sinks in between the stubble: \
       */
#define LIES_IN_SIGHT_S 3.5f /* longer than any two of one blow come down after each other */
#define SINKS_IN_S 2.0f
#define COMES_TO_REST_S 0.3f /* so long the light of the open air takes to leave it */

static bool is_under_others(LookClippings *look, const Clipping *piece);
static float smooth(float t);

bool look_clippings_init(LookClippings *look) {
    *look = (LookClippings){ .pieces = malloc(CLIPPINGS_MAX * sizeof *look->pieces) };
    return look->pieces != NULL;
}

void look_clippings_shutdown(LookClippings *look) {
    free(look->pieces);
    *look = (LookClippings){ 0 };
}

void look_clippings_collect(LookClippings *look, const Clippings *clippings,
                            const LookMoment *moment) {
    look->count = 0;
    memset(look->lying, 0, sizeof look->lying);
    for (uint32_t n = clippings->made - clippings_count(clippings); n != clippings->made; n++) {
        const Clipping *piece = &clippings->pieces[n % CLIPPINGS_MAX];
        const float down_s = fmaxf(piece->down_s - moment->before_s, 0);
        const bool is_under = piece->down_s > 0 && is_under_others(look, piece);
        const float shown = is_under ? 1 - smooth((down_s - LIES_IN_SIGHT_S) / SINKS_IN_S) : 1;
        if (shown <= 0) {
            continue;
        }
        look->pieces[look->count++] = (LookPiece){
            .at = vec3_sub(clipping_at(piece, moment->before_s), moment->origin),
            .way = clipping_way(piece, moment->before_s),
            .length_m = piece->length_m,
            .dryness = clipping_dryness(piece, moment->calendar_day),
            .lies = smooth(down_s / COMES_TO_REST_S),
            .shown = shown,
        };
    }
}

/* Cells may share a count, far apart: there some fewer are shown. */
static bool is_under_others(LookClippings *look, const Clipping *piece) {
    const GroundCell cell = ground_cell_of((Vec2){ piece->at.x, piece->at.y });
    uint8_t *shown = &look->lying[(hash_u32((uint32_t)cell.ix) ^ (uint32_t)cell.iy) % LOOK_PILES];
    if (*shown >= PILE_SHOWS) {
        return true;
    }
    (*shown)++;
    return false;
}

/* 0 .. 1, level at both ends */
static float smooth(float t) {
    const float s = clampf(t, 0, 1);
    return s * s * (3 - 2 * s);
}
