#include "look_clippings.h"

#include <stdlib.h>
#include <string.h>

#include "ground.h"
#include "hash.h"

#define PILE_SHOWS 2 /* what lies on top; the rest is dark between the stubble */

static bool is_under_others(LookClippings *look, const Clipping *piece);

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
    for (uint32_t i = 0; i < clippings_count(clippings); i++) {
        const Clipping *piece = &clippings->pieces[i];
        if (piece->is_down && is_under_others(look, piece)) {
            continue;
        }
        look->pieces[look->count++] = (LookPiece){
            .at = vec3_sub(clipping_at(piece, moment->before_s), moment->origin),
            .way = clipping_way(piece, moment->before_s),
            .length_m = piece->length_m,
            .dryness = clipping_dryness(piece, moment->calendar_day),
            .lies = piece->is_down,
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
