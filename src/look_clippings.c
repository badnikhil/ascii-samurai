#include "look_clippings.h"

#include <stdlib.h>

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
    look->count = (int32_t)clippings_count(clippings);
    for (int32_t i = 0; i < look->count; i++) {
        const Clipping *piece = &clippings->pieces[i];
        look->pieces[i] = (LookPiece){
            .at = vec3_sub(clipping_at(piece, moment->before_s), moment->origin),
            .way = clipping_way(piece, moment->before_s),
            .length_m = piece->length_m,
            .dryness = clipping_dryness(piece, moment->calendar_day),
            .lies = piece->is_down,
        };
    }
}
