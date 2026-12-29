#include "showcase.h"

#include <math.h>
#include <string.h>

#include "leaves.h"

#define NAME_STAYS_S 1.5f
#define NAME_ROW 2
#define LETTER_CELLS 5 /* a big letter is so many cells wide and high, each the letter itself */
#define LETTER_PITCH (LETTER_CELLS + 1)
#define WATER_SEEN_M 5.0f /* from her */
#define FOG_SEEN 0.05f
#define LEAVES_SEEN 10 /* in the air: with fewer the step shows nothing */
static const Rgb NAME = { 255, 236, 190 }, SAYS = { 225, 228, 236 }, LISTED = { 150, 156, 172 };

static bool has_water(const LookScene *look);
static bool has_wet_things(const LookScene *look);
static bool has_sun(const LookScene *look);
static bool has_particles(const LookScene *look);
static bool has_fog(const LookScene *look);
static bool has_lens(const LookScene *look);
static bool has_motion_blur(const LookScene *look);

static const struct {
    const char *name, *says;
    uint64_t rows;                        /* of look_tricks.h, that this step brings back */
    bool (*is_here)(const LookScene *look); /* NULL: it shows in every place */
} STEPS[] = {
    { "PLAIN", "every effect is off", 0, NULL },
    { "DYNAMIC LIGHTS", "sun, moon and every lantern light the world",
      LOOK_HOUR | LOOK_LIGHTS | LOOK_SKY | LOOK_CLOUDS | LOOK_STORM, NULL },
    { "SOFT SHADOWS", "sharp where they touch, soft far away", LOOK_SHADOW | LOOK_SOFT | LOOK_CONTACT,
      NULL },
    { "AMBIENT OCCLUSION", "corners get less light", LOOK_CORNERS | LOOK_SKYSHADE, NULL },
    { "GLOBAL ILLUMINATION", "lit things light their neighbours", LOOK_BOUNCE | LOOK_SKYLIGHT, NULL },
    { "SURFACE SHADING", "cloth, wood and steel catch the light", LOOK_FILL | LOOK_RIM | LOOK_OUTLINE,
      NULL },
    { "GRASS AND WIND", "every blade bends in the wind",
      LOOK_GRASS | LOOK_REEDS | LOOK_SEEDS | LOOK_CLOTH, NULL },
    { "REFLECTIONS", "water shows what stands round it", LOOK_RAYS, has_water },
    { "WATER SIMULATION", "waves run and meet on the water", LOOK_RINGS | LOOK_CATCH | LOOK_SKIM,
      has_water },
    { "WET MATERIALS", "rain darkens cloth and makes it shine", LOOK_WET, has_wet_things },
    { "LIGHT THROUGH LEAVES", "the sun glows through what is thin", LOOK_BACKLIT, has_sun },
    { "PARTICLES AND FIRE", "flames, sparks, leaves and snow in the air",
      LOOK_FIRE | LOOK_FIREWORKS | LOOK_LEAVES | LOOK_SNOW | LOOK_BLOW, has_particles },
    { "VOLUMETRIC FOG", "light hangs in the air", LOOK_MIST, has_fog },
    { "BLOOM", "bright things glow", LOOK_GLOW | LOOK_AIR, NULL },
    { "DEPTH OF FIELD", "far and near go out of focus", LOOK_LENS, has_lens },
    { "MOTION BLUR", "what is fast draws a streak", LOOK_MOTION, has_motion_blur },
    { "COLOR GRADE", "the colours of the hour", LOOK_GRADE | LOOK_TOE, NULL },
};
enum { STEP_COUNT = sizeof STEPS / sizeof STEPS[0] };

/* five rows of five cells each */
static const char *const BIG_LETTERS[26] = {
    " ### #   #######   ##   #", "#### #   ##### #   ##### ", " #####    #    #     ####", /* ABC */
    "#### #   ##   ##   ##### ", "######    #### #    #####", "######    #### #    #    ", /* DEF */
    " #####    #  ###   # ####", "#   ##   #######   ##   #", "#####  #    #    #  #####", /* GHI */
    "#####   #    #  #  #  ## ", "#   ##  # ###  #  # #   #", "#    #    #    #    #####", /* JKL */
    "#   ### ### # ##   ##   #", "#   ###  ## # ##  ###   #", " ### #   ##   ##   # ### ", /* MNO */
    "#### #   ##### #    #    ", " ### #   ## # ##  #  ## #", "#### #   ##### #  # #   #", /* PQR */
    " #####     ###     ##### ", "#####  #    #    #    #  ", "#   ##   ##   ##   # ### ", /* STU */
    "#   ##   ##   # # #   #  ", "#   ##   ## # ### ###   #", "#   # # #   #   # # #   #", /* VWX */
    "#   # # #   #    #    #  ", "#####   #   #   #   #####",                              /* YZ */
};

static int32_t next_step(int32_t step, int32_t way, const LookScene *look);
static bool is_here(int32_t index, const LookScene *look);
static int32_t draw_name(Grid *text, const char *name);
static void draw_big(Grid *text, CellPos at, const char *word, int32_t chars);
static void draw_list(const Showcase *show, const LookScene *look, Grid *text);

bool showcase_begin(Showcase *show, int32_t step) {
    *show = (Showcase){ step, INFINITY };
    return step >= 1 && step <= STEP_COUNT;
}

void showcase_frame(Showcase *show, const InputState *input, const LookScene *look,
                    float elapsed_s) {
    show->name_left_s -= elapsed_s;
    if (input_frame_pressed(input, ACT_SHOWCASE)) {
        const int32_t way = input_is_down(input, ACT_RUN) ? -1 : 1;
        *show = (Showcase){ next_step(show->step, way, look), NAME_STAYS_S };
    }
}

static int32_t next_step(int32_t step, int32_t way, const LookScene *look) {
    do {
        step = (step + way + STEP_COUNT + 1) % (STEP_COUNT + 1);
    } while (step > 0 && !is_here(step - 1, look));
    return step;
}

static bool is_here(int32_t index, const LookScene *look) {
    return !STEPS[index].is_here || STEPS[index].is_here(look);
}

uint64_t showcase_left_out(const Showcase *show) {
    uint64_t rows = 0;
    for (int32_t i = show->step; show->step > 0 && i < STEP_COUNT; i++) {
        rows |= STEPS[i].rows;
    }
    return rows;
}

void showcase_draw(const Showcase *show, const LookScene *look, Grid *text) {
    if (show->step == 0) {
        return;
    }
    if (show->name_left_s > 0) {
        const int32_t row = draw_name(text, STEPS[show->step - 1].name);
        const char *says = STEPS[show->step - 1].says;
        grid_text(text, (CellPos){ (text->cols - (int32_t)strlen(says)) / 2, row }, says, SAYS);
    }
    draw_list(show, look, text);
}

/* In the middle; a name too long for one line has a line for each word. Returns the row below. */
static int32_t draw_name(Grid *text, const char *name) {
    const bool is_one_line = (int32_t)strlen(name) * LETTER_PITCH <= text->cols;
    int32_t row = NAME_ROW;
    while (*name) {
        const int32_t chars = (int32_t)(is_one_line ? strlen(name) : strcspn(name, " "));
        draw_big(text, (CellPos){ (text->cols - chars * LETTER_PITCH + 1) / 2, row }, name, chars);
        row += LETTER_PITCH;
        name += chars;
        name += *name == ' ';
    }
    return row;
}

/* on a dark plate, one cell wider all round */
static void draw_big(Grid *text, CellPos at, const char *word, int32_t chars) {
    for (int32_t row = -1; row <= LETTER_CELLS; row++) {
        for (int32_t col = -1; col < chars * LETTER_PITCH; col++) {
            const int32_t x = col % LETTER_PITCH;
            const char letter = col < 0 ? ' ' : word[col / LETTER_PITCH];
            const bool is_ink = letter != ' ' && row >= 0 && row < LETTER_CELLS && x < LETTER_CELLS &&
                                BIG_LETTERS[letter - 'A'][row * LETTER_CELLS + x] == '#';
            grid_put(text, (CellPos){ at.col + col, at.row + row },
                     is_ink ? cell_of(letter, NAME) : (Cell){ GLYPH_PLATE, 0, 0, 0 });
        }
    }
}

/* What is on, in the lower left corner, the newest at the bottom. */
static void draw_list(const Showcase *show, const LookScene *look, Grid *text) {
    int32_t row = text->rows - 2;
    for (int32_t i = show->step - 1; i >= 0; i--) {
        if (is_here(i, look) && (i > 0 || show->step == 1)) {
            grid_text(text, (CellPos){ 2, row-- }, STEPS[i].name, i == show->step - 1 ? NAME : LISTED);
        }
    }
}

static bool has_water(const LookScene *look) {
    return look->set.pond.z > 0 || look->has_puddles ||
           look_land_has_water_within(&look->land, (Vec2){ look->her.x, look->her.y }, WATER_SEEN_M);
}

static bool has_wet_things(const LookScene *look) {
    return look->wetness.hers.hard > 0 || look->wetness.open.hard > 0;
}

static bool has_sun(const LookScene *look) {
    return look->light.to_sun.z > 0;
}

static bool has_particles(const LookScene *look) {
    for (int32_t i = 0; i < look->fires.fire_count; i++) {
        if (look->fires.fire[i].roof_m == 0 || look->cut.moves.y > 0) { /* its house is open */
            return true;
        }
    }
    return look->grass_fire.spot_count > 0 || snow_lies(look->snow) || look->snow->rate_mm_h > 0 ||
           (look->leaves && look->leaves->shown_count > LEAVES_SEEN);
}

static bool has_fog(const LookScene *look) {
    return look->mist > FOG_SEEN;
}

static bool has_lens(const LookScene *look) {
    return look->has_lens;
}

static bool has_motion_blur(const LookScene *look) {
    return look->has_motion_blur;
}
