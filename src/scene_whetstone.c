/* scene whetstone: the night garden of scene lane. She kneels at the pond beside the stone lantern
 * with a sword that has seen hard use, and sharpens it. A headless run plays what a careful hand
 * would do. */
#include "lane_set.h"
#include "scene_list.h"

#define WORN 0.88f
#define STANDS_M { 1.62f, 0.45f } /* from LANE_AT_M; grass comes down to the water before her */

static void setup(Sim *sim);
static void kneel(Sim *sim);
static void work(Input *in, uint32_t step);

const SceneDef scene_whetstone = {
    .name = "whetstone",
    .summary = "she sharpens her sword at a pond by night: E, E, then S and W; --view world",
    .setup = setup,
    .placed = kneel,
    .script = work,
    .places = { { "by the pond", { 64.0f, 64.0f } } },
    .dress = lane_dress,
};

static void setup(Sim *sim) {
    scene_find("lane")->setup(sim);
}

static void kneel(Sim *sim) {
    const Vec2 lane = LANE_AT_M, off = STANDS_M;
    sim->edge = (BladeEdge){ { WORN, WORN } };
    sim_place_hero(sim, vec2_add(lane, off));
    sim->hero.facing_rad = -0.5f * PI_F;
    sim_place_hero(sim, vec2_add(lane, off)); /* now her feet stand that way */
    (void)sim_kneel(sim);
}

/* Steps are 1/60 s: down, the stone, water, five strokes on each side, three more on the
 * first, and a look along the steel.
 * The keys are those of the ground here: she faces south. */
static void work(Input *in, uint32_t step) {
    enum {
        STONE = 200,
        WATER = 300, /* she does it when the stone lies */
        DRAWS = 600,
        GRINDS = 775,
        STROKE = 84, /* one way */
        STROKES = 5,
        TURNS = GRINDS + STROKE * STROKES,
        AGAIN = TURNS + 100,
        BACK = AGAIN + STROKE * STROKES, /* to the first side */
        LAST = BACK + 100,
        LOOKS = LAST + 3 * STROKE + 20,
        ENDS = LOOKS + 420
    };
    in->pressed[ACT_INTERACT] = step == STONE || step == WATER;
    in->pressed[ACT_ATTACK] = step == TURNS || step == BACK;
    in->move = (Vec2){ 0, 0 };
    const bool first = step >= GRINDS && step < TURNS;
    if (step == DRAWS) {
        in->move.y = -1;
    } else if (first || (step >= AGAIN && step < BACK) || (step >= LAST && step < LOOKS - 20)) {
        /* one goes on where the last one ended: away first */
        const uint32_t nth = step < TURNS  ? (step - GRINDS) / STROKE
                             : step < BACK ? (step - AGAIN) / STROKE + 1
                                           : (step - LAST) / STROKE;
        in->move.y = nth % 2 == 0 ? -1.0f : 1.0f;
    }
    in->held[ACT_JUMP] = step >= LOOKS && step < ENDS;
    if (in->held[ACT_JUMP] && step > LOOKS + 60) { /* the lantern runs along the steel */
        in->move.y = step % 240 < 120 ? -0.5f : 0.5f;
    }
    in->pressed[ACT_SIT] = step == ENDS + 30;
}
