#include "look_flames.h"

#include "hanging_cut.h"
#include "look_scene.h"
#include "sim.h"

#define CLOTH_FLAME_M 1.1f

typedef struct {
    LookFlame *out;
    int32_t count;
} FlameList;

static void add_of_cloth(FlameList *to, const HungCloth *hung, int32_t number);

static void add(FlameList *to, LookFlame flame) {
    if (to->count < LOOK_FLAMES_MAX) {
        to->out[to->count++] = flame;
    }
}

int32_t look_flames_gather(const LookScene *look, const Sim *sim, LookFlame out[LOOK_FLAMES_MAX]) {
    (void)sim;
    FlameList to = { out, 0 };
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (look->hangings.which[i] >= 0 && look->hangings.awake[i].burns) {
            add_of_cloth(&to, &look->hangings.awake[i], i);
        }
    }
    return to.count;
}

/* at the end of each thread that burns */
static void add_of_cloth(FlameList *to, const HungCloth *hung, int32_t number) {
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        const ClothPiece *piece = &hung->cloth.pieces[i];
        for (int32_t k = 0; k < threads_of(hung, piece); k++) {
            const int32_t end = node_on(hung, piece, k, nodes_along(hung, piece) - 1);
            if (hung->parts[i].burns[k]) {
                add(to, (LookFlame){
                            .who = 1 + (uint32_t)(k + HANGING_THREADS_MAX *
                                                          (i + CLOTH_PIECES_MAX * number)),
                            .foot_m = vec3_add(hung->origin, hung->cloth.pos[end]),
                            .long_m = CLOTH_FLAME_M,
                            .burns = 1 });
            }
        }
    }
}
