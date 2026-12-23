#include "ground_palette.h"

#include <math.h>

#include "rgbf.h"
#include "vec.h"

#define EDGE_LUMINANCE 0.25f /* of the line along the cut */
#define AIR_M 25.0f          /* the land behind has 1/e of its own colour left at this distance */
#define AIR_DIMS_INK 10.0f   /* steps of cell_paper that its marks lose */

typedef struct {
    char glyph;     /* a space: only the paper */
    uint8_t to_ink; /* step of cell_paper: the smaller, the brighter the ink */
    float paper;    /* times the paper of the look */
} Mark;

typedef struct {
    Rgbf paper; /* linear, on level ground */
    Mark marks[GROUND_MARKS];
} Look;

#define PLAIN(paper) { ' ', 8, paper }
#define LINE_MARKS(first, to_ink, paper)                                      \
    [first] = { '_', to_ink, paper }, [(first) + 1] = { '/', to_ink, paper }, \
    [(first) + 2] = { '|', to_ink, paper }, [(first) + 3] = { '\\', to_ink, paper }

#define MAP_LOOK(r, g, b)                            \
    {                                                \
        { r, g, b }, {                               \
            PLAIN(1), LINE_MARKS(MARK_CONTOUR, 8, 1) \
        }                                            \
    }

static const Look LOOKS[GROUND_PAPERS] = {
    [GROUND_EARTH] = { { 0.0060f, 0.0041f, 0.0024f },
                       { PLAIN(1),
                         { '.', 6, 1 },
                         { ',', 7, 1 },
                         { '\'', 8, 1 },
                         { '`', 9, 1 },
                         { '.', 9, 1 },
                         { '.', 5, 1 },
                         { 'o', 7, 1 },
                         LINE_MARKS(MARK_CONTOUR, 8, 1) } },
    /* a ripple from its crest to the next one: the lee in shade, then up into the light */
    [GROUND_SAND] = { { 0.0130f, 0.0090f, 0.0046f },
                      { { '_', 5, 1 },
                        PLAIN(0.60f),
                        PLAIN(0.62f),
                        PLAIN(0.75f),
                        PLAIN(0.90f),
                        PLAIN(1.08f),
                        PLAIN(1.25f),
                        { '-', 5, 1.35f },
                        PLAIN(0.9f),
                        { '.', 5, 0.9f },
                        { '.', 8, 0.9f } } },
    [GROUND_WET_SAND] = { { 0.0044f, 0.0038f, 0.0030f },
                          { PLAIN(1), { '-', 5, 1.25f }, { '.', 5, 1 } } },
    [GROUND_ROCK] = { { 0.0034f, 0.0034f, 0.0037f },
                      { PLAIN(0.65f),
                        PLAIN(0.95f),
                        PLAIN(1.15f),
                        PLAIN(1.60f),
                        LINE_MARKS(MARK_CRACK, 6, 0.7f),
                        { '.', 6, 1 },
                        LINE_MARKS(MARK_CONTOUR, 8, 1) } },
    [GROUND_PEBBLES] = { { 0.0040f, 0.0041f, 0.0041f },
                         { PLAIN(0.6f),
                           { 'o', 6, 1.2f },
                           PLAIN(1.5f),
                           PLAIN(0.9f),
                           { '.', 6, 0.7f },
                           { 'o', 5, 0.8f },
                           { 'O', 8, 1.6f },
                           { '`', 7, 1.1f } } },
    /* leaves of last autumn, one here and there that is still bright */
    [GROUND_LITTER] = { { 0.0052f, 0.0036f, 0.0019f },
                        { PLAIN(1),
                          { ',', 9, 1 },
                          { '`', 10, 1.1f },
                          { '\'', 11, 0.9f },
                          { '~', 11, 1 },
                          { '"', 12, 1 },
                          { ',', 7, 1.1f },
                          { '.', 11, 0.9f },
                          LINE_MARKS(MARK_CONTOUR, 9, 1) } },
    /* long narrow leaves and pale sheaths, criss-cross */
    [GROUND_SHEATHS] = { { 0.0088f, 0.0072f, 0.0036f },
                         { PLAIN(1),
                           { '/', 8, 1.1f },
                           { '\\', 8, 1 },
                           { '-', 7, 1.1f },
                           { '_', 8, 0.95f },
                           { '/', 10, 0.95f },
                           { '=', 9, 1.1f },
                           { '-', 10, 1 },
                           LINE_MARKS(MARK_CONTOUR, 9, 1) } },
    [GROUND_MUD] = { { 0.0027f, 0.0026f, 0.0019f },
                     { PLAIN(1),
                       { '~', 8, 1.1f },
                       { '.', 7, 1 },
                       { '-', 7, 1.2f },
                       { ',', 9, 1 },
                       { '.', 9, 0.9f },
                       { '_', 8, 1.1f },
                       { 'o', 9, 1 } } },
    [GROUND_TRODDEN] = { { 0.0092f, 0.0068f, 0.0042f },
                         { PLAIN(1),
                           { '.', 9, 1 },
                           PLAIN(1.08f),
                           { '.', 11, 1 },
                           PLAIN(0.92f),
                           { ',', 10, 1 },
                           PLAIN(1.04f),
                           { 'o', 9, 1.05f },
                           LINE_MARKS(MARK_CONTOUR, 11, 1) } },
    [GROUND_SUBSOIL] = { { 0.0078f, 0.0050f, 0.0026f },
                         { PLAIN(1),
                           { '.', 8, 1 },
                           { ',', 10, 1 },
                           { 'o', 10, 1.1f },
                           { '.', 11, 1 },
                           PLAIN(0.88f),
                           PLAIN(1.10f),
                           { 'O', 11, 1.2f } } },
    [GROUND_TURF] = { { 0.0042f, 0.0062f, 0.0024f }, { PLAIN(1), LINE_MARKS(MARK_CONTOUR, 8, 1) } },
    /* its paper goes from this to SEA_DEEP with the depth */
    [GROUND_SEA] = { { 0.0024f, 0.0058f, 0.0078f },
                     { PLAIN(0.80f),
                       PLAIN(0.95f),
                       PLAIN(1.10f),
                       PLAIN(1.25f),
                       { '_', 7, 1.2f },
                       { '~', 7, 1.2f },
                       { '-', 7, 1.2f },
                       { '_', 4, 1.4f },
                       { '~', 4, 1.4f },
                       { '-', 4, 1.4f },
                       { '-', 9, 1 },
                       PLAIN(1.7f),
                       { '~', 5, 2 },
                       { '~', 3, 2.6f } } },
    [GROUND_ON_MAP + BIOME_MEADOW] = MAP_LOOK(0.0095f, 0.0190f, 0.0060f),
    [GROUND_ON_MAP + BIOME_SEA] = MAP_LOOK(0.0038f, 0.0093f, 0.0125f),
    [GROUND_ON_MAP + BIOME_BEACH] = MAP_LOOK(0.0420f, 0.0300f, 0.0140f),
    [GROUND_ON_MAP + BIOME_ROCK] = MAP_LOOK(0.0170f, 0.0170f, 0.0190f),
    [GROUND_ON_MAP + BIOME_RIVER] = MAP_LOOK(0.0100f, 0.0260f, 0.0420f),
    [GROUND_ON_MAP + BIOME_POND] = MAP_LOOK(0.0040f, 0.0120f, 0.0330f),
    [GROUND_ON_MAP + BIOME_WETLAND] = MAP_LOOK(0.0036f, 0.0165f, 0.0150f),
    [GROUND_ON_MAP + BIOME_FOREST] = MAP_LOOK(0.0022f, 0.0072f, 0.0032f),
    [GROUND_ON_MAP + BIOME_BAMBOO] = MAP_LOOK(0.0240f, 0.0330f, 0.0028f),
    [GROUND_ON_MAP + BIOME_PATH] = MAP_LOOK(0.0600f, 0.0500f, 0.0320f),
    [GROUND_ON_MAP + BIOME_VILLAGE] = MAP_LOOK(0.0400f, 0.0120f, 0.0060f),
    [GROUND_ON_MAP + BIOME_BROOK] = MAP_LOOK(0.0090f, 0.0200f, 0.0110f),
};
/* times the light of a paper: what the grade of the map makes of it, measured on a still */
#define MAP_GAIN 7.0f
static const Rgbf SEA_DEEP = { 0.0008f, 0.0017f, 0.0042f };

static const Mark BEHIND[BEHIND_MARKS] = {
    PLAIN(0.55f),
    PLAIN(0.68f),
    PLAIN(0.80f),
    PLAIN(0.90f),
    PLAIN(1.00f),
    PLAIN(1.12f),
    PLAIN(1.25f),
    PLAIN(1.40f),
    [BEHIND_DOT] = { '.', 10, 1 },
    [BEHIND_TUFT] = { '\'', 10, 1 },
    [BEHIND_PROFILE] = { '_', 11, 1 },
    [BEHIND_CREST] = { '_', 6, 1 },
    [BEHIND_EDGE] = { '_', 1, 1 },
};
static const Rgbf AIR = { 0.0115f, 0.0150f, 0.0200f }; /* about the clear sky low down */

static FlaggedCell cell_on_paper(Rgbf paper, Mark mark);
static uint8_t srgb(float linear);

void ground_palette_make(GroundPalette *palette) {
    for (int32_t i = 0; i < GROUND_PAPERS * GROUND_MARKS * GROUND_SHADES; i++) {
        const int32_t shade = i % GROUND_SHADES;
        const Look *look = &LOOKS[i / (GROUND_MARKS * GROUND_SHADES)];
        Mark mark = look->marks[i / GROUND_SHADES % GROUND_MARKS];
        Rgbf paper;
        if (look == &LOOKS[GROUND_SEA]) {
            const float up = 1 - (float)shade / (GROUND_SHADES - 1), shallow = up * up;
            paper = rgbf_add(rgbf_scaled(look->paper, shallow), rgbf_scaled(SEA_DEEP, 1 - shallow));
        } else {
            const float stops = (float)(shade - GROUND_LEVEL_SHADE) / GROUND_SHADES_PER_STOP;
            paper = rgbf_scaled(look->paper, exp2f(stops));
            if (stops < 0 && mark.to_ink > 0) { /* in the shade the marks stay as bright */
                mark.to_ink = (uint8_t)(mark.to_ink * exp2f(stops / 2) + 0.5f);
            }
        }
        palette->cells[i] = cell_on_paper(rgbf_scaled(paper, mark.paper), mark);
    }
}

/* the colour of the ink, so that cell_paper finds the paper again */
static FlaggedCell cell_on_paper(Rgbf paper, Mark mark) {
    if (mark.to_ink == 0) {
        return (FlaggedCell){ { 0 }, 0 }; /* a mark this look does not have */
    }
    const float step = (float)mark.to_ink / CELL_PAPER_STEPS;
    const Rgbf ink = rgbf_scaled(paper, 1 / (step * step));
    const uint8_t glyph = mark.glyph == ' ' ? GLYPH_PAPER : (uint8_t)(mark.glyph - GLYPH_FIRST);
    return (FlaggedCell){ cell_glyph(glyph, (Rgb){ srgb(ink.r), srgb(ink.g), srgb(ink.b) }),
                          (uint8_t)(CELL_SOLID | cell_paper(mark.to_ink)) };
}

void ground_behind_make(BehindPalette *palette) {
    for (int32_t i = 0; i < (BEHIND_MAX_M + 1) * GROUND_NEAR_PAPERS * BEHIND_MARKS; i++) {
        const int32_t far_m = i / (GROUND_NEAR_PAPERS * BEHIND_MARKS);
        const int32_t paper = i / BEHIND_MARKS % GROUND_NEAR_PAPERS;
        const float left = expf(-(float)far_m / AIR_M);
        const Rgbf seen =
            rgbf_add(rgbf_scaled(LOOKS[paper].paper, left), rgbf_scaled(AIR, 1 - left));
        Mark mark = BEHIND[i % BEHIND_MARKS];
        if (i % BEHIND_MARKS != BEHIND_EDGE) {
            mark.to_ink = (uint8_t)(mark.to_ink + (1 - left) * AIR_DIMS_INK); /* ink fades too */
        } else {
            const float part = sqrtf(rgbf_luminance(seen) / EDGE_LUMINANCE);
            mark.to_ink = (uint8_t)(part * CELL_PAPER_STEPS + 0.5f);
        }
        palette->cells[far_m][paper][i % BEHIND_MARKS] =
            cell_on_paper(rgbf_scaled(seen, mark.paper), mark);
    }
}

Rgbf ground_paper(GroundMaterial material) {
    return LOOKS[material].paper;
}

Rgb ground_map_colour(Biome biome) {
    const Rgbf paper = rgbf_scaled(LOOKS[GROUND_ON_MAP + biome].paper, MAP_GAIN);
    return (Rgb){ srgb(paper.r), srgb(paper.g), srgb(paper.b) };
}

static uint8_t srgb(float linear) {
    return (uint8_t)(255 * powf(clampf(linear, 0, 1), 1 / 2.2f) + 0.5f);
}
