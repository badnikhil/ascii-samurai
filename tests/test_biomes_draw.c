/* the map of the island in the pictures: the ground of each kind of country in both views, and the
 * map that the player opens, with its legend */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scene.h"
#include "scene_panel.h"
#include "view_grounds.h"

#define CPM 16.0f
#define BORDER_X 64 /* west of it one kind of country, meadow from there on */

static bool lay_country(Sim *sim, Biome west);
static ViewFrame draw_border(Sim *sim, ViewKind view, ViewOut *out);
static int32_t material_of(LookCode code);
static float share_of(const GroundSheet *sheet, float from_m, GroundMaterial material);
static float distance_of(Rgbf a, Rgbf b);
static bool has_text(const Grid *grid, const char *text);

TEST(from_above_every_kind_of_country_has_its_own_ground) {
    static Sim sim;
    static const struct {
        Biome biome;
        GroundMaterial material;
    } GROUNDS[] = { { BIOME_FOREST, GROUND_LITTER },   { BIOME_BAMBOO, GROUND_SHEATHS },
                    { BIOME_WETLAND, GROUND_MUD },     { BIOME_PATH, GROUND_TRODDEN },
                    { BIOME_VILLAGE, GROUND_TRODDEN }, { BIOME_RIVER, GROUND_PEBBLES },
                    { BIOME_BEACH, GROUND_SAND } };
    ViewOut out;
    REQUIRE(view_out_init(&out, 160, 45));
    for (size_t i = 0; i < sizeof GROUNDS / sizeof GROUNDS[0]; i++) { /* one sheet for all maps */
        REQUIRE(lay_country(&sim, GROUNDS[i].biome));
        draw_border(&sim, VIEW_TOPDOWN, &out);
        const GroundMaterial material = GROUNDS[i].material;
        CHECK_NEAR(share_of(&out.ground_sheet, BORDER_X - 3.5f, material), 1, 0);
        CHECK_NEAR(share_of(&out.ground_sheet, BORDER_X + 2, material), 0, 0);
        const float at_border = share_of(&out.ground_sheet, BORDER_X - 0.6f, material);
        CHECK(at_border > 0.3f && at_border < 0.7f);
    }
    view_out_free(&out);
}

/* the land behind the cut and the uppermost layer of the cut itself */
TEST(from_the_side_a_path_is_another_colour_than_the_meadow_beside_it) {
    static Sim sim;
    REQUIRE(lay_country(&sim, BIOME_PATH));
    ViewOut out;
    REQUIRE(view_out_init(&out, 160, 45));
    const ViewFrame frame = draw_border(&sim, VIEW_SIDE, &out);
    const int32_t surface = (int32_t)view_project(&frame, (Vec3){ BORDER_X, 60, 5 }).row;
    const int32_t from[] = { surface - 2, surface + 1 }; /* rows: a slope behind, topsoil */
    for (int32_t i = 0; i < 2; i++) {
        const Rgbf west = mean_paper(&out.world, (CellPos){ 10, from[i] }, (CellPos){ 30, 1 });
        const Rgbf east = mean_paper(&out.world, (CellPos){ 120, from[i] }, (CellPos){ 30, 1 });
        CHECK(distance_of(west, east) > 0.1f);
    }
    view_out_free(&out);
}

TEST(legend_of_the_map_names_all_places_and_shows_the_colours_of_the_map) {
    static Scene scene;
    REQUIRE(
        scene_init(&scene, &(SceneConfig){ scene_find("island"), { .seed = 7 }, VIEW_SIDE, 16 }));
    ViewOut out;
    Grid hud;
    REQUIRE(view_out_init(&out, 320, 90));
    REQUIRE(grid_init(&hud, 160, 45));
    scene.map = true;
    scene_draw(&scene, 1, &out);
    scene_panel_map(&scene, &out, &hud);
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        char line[32];
        snprintf(line, sizeof line, "%d  %s", i + 1, PLACE_NAMES[i]);
        CHECK(has_text(&hud, line));
        const Vec2 at = scene_map_point(&scene, &out, scene.sim.biomes.places[i].at_m);
        const Cell mark = hud.cells[(int32_t)(at.x * 160) + (int32_t)(at.y * 45) * hud.cols];
        CHECK_INT(mark.glyph + GLYPH_FIRST, '1' + i);
    }
    static const Biome KINDS[] = { BIOME_MEADOW,  BIOME_FOREST, BIOME_BAMBOO, BIOME_WETLAND,
                                   BIOME_VILLAGE, BIOME_BEACH,  BIOME_ROCK };
    for (size_t i = 0; i < sizeof KINDS / sizeof KINDS[0]; i++) {
        CHECK(has_text(&hud, BIOME_NAMES[KINDS[i]]));
        for (size_t k = 0; k < i; k++) { /* told apart at a glance */
            const Rgb a = ground_map_colour(KINDS[i]), b = ground_map_colour(KINDS[k]);
            CHECK(abs(a.r - b.r) + abs(a.g - b.g) + abs(a.b - b.b) > 40);
        }
    }
    grid_free(&hud);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* cell for cell, but for the sea, which is told apart by its depth */
TEST(map_shows_the_kind_of_country_that_is_there) {
    static Scene scene;
    REQUIRE(
        scene_init(&scene, &(SceneConfig){ scene_find("island"), { .seed = 7 }, VIEW_SIDE, 16 }));
    ViewOut out;
    REQUIRE(view_out_init(&out, 320, 90));
    scene.map = true;
    scene_draw(&scene, 1, &out);
    const GroundSheet *sheet = &out.ground_sheet;
    int32_t wrong = 0, land = 0;
    for (int32_t row = sheet->known.row0; row < sheet->known.row1; row++) {
        for (int32_t col = sheet->known.col0; col < sheet->known.col1; col++) {
            const int32_t paper = material_of(sheet->code[ground_sheet_index(sheet, col, row)]);
            const Biome biome = biomes_at(&scene.sim.biomes, look_x(&sheet->source.lattice, col),
                                          look_y(&sheet->source.lattice, row));
            wrong += paper != GROUND_SEA && paper != GROUND_ON_MAP + (int32_t)biome;
            land += paper != GROUND_SEA;
        }
    }
    CHECK_INT(wrong, 0);
    CHECK(land > 3000);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* Asked point by point the ground is made of what the view from above shows there, but for the
 * frays of the borders: round the ford, the shrine hill, the wood, the beach and on the ridge. */
TEST(ground_place_at_a_point_is_that_of_the_picture) {
    static Sim sim;
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND }));
    GroundSheet sheet;
    REQUIRE(ground_sheet_init(&sheet, 160));
    const LookLattice lattice = { 1 / 8.0f, 1 / 4.0f, { 0, 0 } };
    const NamedPlace *places = sim.biomes.places;
    const Vec2 spots_m[] = { places[PLACE_FORD].at_m,
                             places[PLACE_SHRINE].at_m,
                             places[PLACE_FOREST].at_m,
                             places[PLACE_BEACH].at_m,
                             { 500, 585 } };
    int32_t shown[GROUND_PAPERS] = { 0 }, asked[GROUND_PAPERS] = { 0 }, same = 0, cells = 0;
    for (size_t i = 0; i < sizeof spots_m / sizeof spots_m[0]; i++) {
        const int32_t col = (int32_t)(spots_m[i].x * 8), row = -(int32_t)(spots_m[i].y * 4);
        const SheetRect rect = { col - 80, row - 60, col + 80, row + 60 };
        ground_sheet_cover(&sheet, sim_land(&sim), &lattice, rect);
        for (int32_t k = 0; k < 160 * 120; k++) {
            const int32_t c = rect.col0 + k % 160, r = rect.row0 + k / 160;
            const LookCode code = sheet.code[ground_sheet_index(&sheet, c, r)];
            const Vec2 point_m = { look_x(&lattice, c), look_y(&lattice, r) };
            const GroundPlace place =
                ground_place_at(sim_land(&sim), point_m, hash_u32((uint32_t)k));
            if (code & GROUND_TIDAL) {
                continue;
            }
            const int32_t material = (int32_t)ground_material_at(place);
            same += material == material_of(code);
            shown[material_of(code)]++;
            asked[material]++;
            cells++;
        }
    }
    printf("    %.3f of the cells agree; pebbles %d and %d, rock %d and %d\n", (double)same / cells,
           asked[GROUND_PEBBLES], shown[GROUND_PEBBLES], asked[GROUND_ROCK], shown[GROUND_ROCK]);
    CHECK((float)same > 0.85f * (float)cells);
    CHECK(shown[GROUND_PEBBLES] > 1000);
    CHECK_REL((double)asked[GROUND_PEBBLES] / shown[GROUND_PEBBLES], 1.0, 0.15);
    CHECK(shown[GROUND_ROCK] > 1000);
    CHECK_REL((double)asked[GROUND_ROCK] / shown[GROUND_ROCK], 1.0, 0.15);
    ground_sheet_free(&sheet);
    sim_shutdown(&sim);
}

/* ground without a map has nothing to explain */
TEST(level_ground_has_no_legend) {
    static Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ scene_find("flat"), { .seed = 1 }, VIEW_SIDE, 16 }));
    ViewOut out;
    Grid hud;
    REQUIRE(view_out_init(&out, 320, 90));
    REQUIRE(grid_init(&hud, 160, 45));
    const uint32_t empty = grid_hash(&hud);
    scene_panel_map(&scene, &out, &hud);
    CHECK_INT(grid_hash(&hud), empty);
    grid_free(&hud);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* ground 5 m high that rises a little to the north, so that the side view shows it behind the cut
 */
static bool lay_country(Sim *sim, Biome west) {
    ground_level(sim, 5);
    Terrain *t = &sim->terrain;
    Biomes *biomes = &sim->biomes;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] += 0.02f * (float)(i / t->posts_x - 60);
    }
    terrain_update_height_bounds(t);
    if (!biomes->biome) {
        biomes->biome = malloc((size_t)(t->posts_x * t->posts_y));
        biomes->posts_x = t->posts_x;
        biomes->posts_y = t->posts_y;
    }
    for (int32_t i = 0; biomes->biome && i < t->posts_x * t->posts_y; i++) {
        biomes->biome[i] = (uint8_t)(i % t->posts_x < BORDER_X ? west : BIOME_MEADOW);
    }
    biomes->hash++; /* another map */
    return biomes->biome != NULL;
}

static ViewFrame draw_border(Sim *sim, ViewKind view, ViewOut *out) {
    const Vec3 at = { BORDER_X, 60, 5 };
    const Camera camera = { at, at, CPM };
    const ViewScene scene = { .sim = sim, .camera = &camera, .alpha = 1, .focus = at };
    view_draw(view, &scene, out);
    return view_frame_make(view, &scene, &out->world);
}

static int32_t material_of(LookCode code) {
    return (int32_t)code / (GROUND_MARKS * GROUND_SHADES);
}

/* of the cells of a strip half a metre wide, in all rows */
static float share_of(const GroundSheet *sheet, float from_m, GroundMaterial material) {
    int32_t found = 0, cells = 0;
    for (int32_t row = sheet->known.row0; row < sheet->known.row1; row++) {
        for (int32_t i = 0; i < 8; i++, cells++) {
            const int32_t at = ground_sheet_index(sheet, (int32_t)(from_m * CPM) + i, row);
            found += material_of(sheet->code[at]) == (int32_t)material;
        }
    }
    return (float)found / (float)cells;
}

/* as a part of the brighter one */
static float distance_of(Rgbf a, Rgbf b) {
    const float apart = fabsf(a.r - b.r) + fabsf(a.g - b.g) + fabsf(a.b - b.b);
    return apart / fmaxf(a.r + a.g + a.b, b.r + b.g + b.b);
}

static bool has_text(const Grid *grid, const char *text) {
    const int32_t length = (int32_t)strlen(text);
    for (int32_t at = 0; at + length <= grid->cols * grid->rows; at++) {
        int32_t same = 0;
        while (same < length &&
               (grid->cells[at + same].glyph + GLYPH_FIRST == text[same] || text[same] == ' ')) {
            same++;
        }
        if (same == length) {
            return true;
        }
    }
    return false;
}
