/* Her figure on her own grid: as tall as she is, on the ground that is drawn, the near arm before
 * the body. Who hides whom between the grids is in test_view_hero.c. */
#include "check.h"

#include "hero_draw.h"
#include "sim.h"
#include "view.h"
#include "view_grounds.h"

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define CPM 16.0f
#define ROWS_PER_M 24.0f /* her cells: CPM / 2 x HERO_SCALE */
#define TALL_M 1.65f

typedef struct {
    Sim sim;
    ViewOut out;
    ViewFrame frame, hers;
} Portrait;

typedef struct {
    int32_t top, bottom, left, right;
} Box;

static bool portrait_setup(Portrait *fixture);
static void portrait_teardown(Portrait *fixture);
static void draw_her(Portrait *p, ViewKind kind, Vec3 at, uint32_t debug_layers);
static Box ink_box(const Grid *grid);
static int32_t ink_cells(const Grid *grid);
static int32_t cells_to_the_right(const Portrait *p, float height_m);
static CellPos cell_of_joint(const Portrait *p, Joint joint);
static float depth_at(const Grid *grid, CellPos at);

FIXTURE(Portrait, portrait_setup, portrait_teardown)

/* The side view shows her whole height, 0.7 of it the view from above; and there the hem of
 * her hakama, up to 0.2 m to the south, hangs lower on the screen. */
TEST_F(Portrait, she_is_as_tall_as_a_woman_of_1_65_m) {
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    Box side = ink_box(&fixture->out.hero);
    CHECK_NEAR(side.bottom - side.top + 1, TALL_M * ROWS_PER_M, 1);
    draw_her(fixture, VIEW_TOPDOWN, (Vec3){ 60, 50, 0 }, 0);
    Box above = ink_box(&fixture->out.hero);
    CHECK_NEAR(above.bottom - above.top + 1, (TALL_M * 0.7f + 0.15f) * ROWS_PER_M, 3);
}

/* wherever in a row of the picture the height of the ground lies */
TEST_F(Portrait, she_stands_on_the_ground_line_of_the_side_view) {
    for (int32_t i = 0; i < 8; i++) {
        const float ground_m = 1 + (float)i / 8 / 8; /* a world row is 1 / 8 m */
        ground_level(&fixture->sim, ground_m);
        draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, ground_m }, 0);
        const ScreenPos surface = view_project(&fixture->frame, (Vec3){ 60, 50, ground_m });
        const float line = (surface.row - fixture->frame.scroll.y) * HERO_SCALE;
        const float soles =
            (float)(ink_box(&fixture->out.hero).bottom + 1) - fixture->hers.scroll.y * HERO_SCALE;
        CHECK_NEAR(soles, line, 0.75);
    }
}

/* facing east her right arm is towards the viewer in the south, her left hand is behind her */
TEST_F(Portrait, the_near_arm_is_in_front_of_the_body) {
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    const Grid *grid = &fixture->out.hero;
    const float arm = depth_at(grid, cell_of_joint(fixture, joint_of(JOINT_ELBOW, SIDE_RIGHT)));
    const float neck = depth_at(grid, cell_of_joint(fixture, JOINT_NECK));
    const float head = depth_at(grid, cell_of_joint(fixture, JOINT_HEAD));
    CHECK(arm < neck && arm < head);
    CHECK(head < 50 && arm > 50 - DEPTH_EPSILON_M); /* none of her far from the line she walks */
}

/* a dark blade is lost against the sky: on her far side it is as bright as on the near one */
TEST_F(Portrait, steel_is_as_bright_behind_her_as_in_front) {
    int32_t bright[2] = { 0 };
    for (int32_t far = 0; far < 2; far++) {
        draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
        HeroSword *sword = &fixture->sim.sword;
        sword->sweep.base = sword->sweep.prev_base = (Vec3){ 60.6f, far ? 50.4f : 49.6f, 1.2f };
        sword->axes = sword->prev_axes = body_axes_from((Vec3){ 0, 1, 0 }, (Vec3){ 0, 0, 1 });
        grid_clear(&fixture->out.hero);
        hero_draw(
            &(HeroFigure){ &fixture->sim.gait, &fixture->sim.outfit, sword, NULL, NULL, false },
            &fixture->hers, &fixture->out.hero);
        const ScreenPos middle = view_project(&fixture->hers, (Vec3){ 60.95f, 50, 1.2f });
        const int32_t col = floor_to_i32(middle.col * HERO_SCALE);
        for (int32_t row = 0; row < fixture->out.hero.rows; row++) {
            const Cell cell = fixture->out.hero.cells[col + row * fixture->out.hero.cols];
            bright[far] = cell.glyph != GLYPH_NONE && cell.g > bright[far] ? cell.g : bright[far];
        }
    }
    CHECK(bright[0] > 100);
    CHECK_INT(bright[1], bright[0]);
}

/* whatever order the parts are drawn in: from behind the dark ponytail, 0.2 m behind her spine,
 * covers the white shirt, 0.07 m behind it */
TEST_F(Portrait, the_ponytail_hangs_in_front_of_the_back) {
    fixture->sim.hero.heading_rad = PI_F / 2;
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    const Grid *grid = &fixture->out.hero;
    CellPos back = cell_of_joint(fixture, JOINT_NECK);
    back.row += 2;
    const Cell cell = grid->cells[back.col + back.row * grid->cols];
    CHECK(cell.r + cell.g + cell.b < 300);
    CHECK_NEAR(depth_at(grid, back), 50 - 0.2f * 0.2f, 0.01); /* a fifth of the distance counts */
}

/* The hakama goes all the way round: from in front the panel from its last column to its first is
 * nearer than her legs and the back of the cloth. */
TEST_F(Portrait, the_hakama_is_closed_in_front) {
    enum { COLS = 24, ROW = 5 };
    fixture->sim.hero.heading_rad = -PI_F / 2;
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    const HeroCloth *outfit = &fixture->sim.outfit;
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + ROW * COLS;
    const Vec3 middle = vec3_lerp(hero_cloth_at(outfit, first + COLS - 1, 1),
                                  hero_cloth_at(outfit, first, 1), 0.5f);
    const ScreenPos at = view_project(&fixture->hers, middle);
    const CellPos cell = { floor_to_i32(at.col * HERO_SCALE), floor_to_i32(at.row * HERO_SCALE) };
    CHECK(middle.y < 49.95f); /* in the fold between her legs */
    CHECK_NEAR(depth_at(&fixture->out.hero, cell), 50 + 0.2f * (middle.y - 50), 0.01);
}

/* From the front, arms aside and without the hakama, whose shape test_hero_cloth.c looks at: the
 * outline goes in at the waist and is widest at the hips, with shoulders about as broad. */
TEST_F(Portrait, she_has_a_waist_from_the_front) {
    HeroGait *gait = &fixture->sim.gait;
    fixture->sim.hero.heading_rad = -PI_F / 2;
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        for (int32_t i = JOINT_ELBOW; i <= JOINT_HAND; i += SIDE_COUNT) {
            gait->body.joint[i + side] = gait->body.joint[JOINT_SHOULDER + side];
        }
    }
    static const HeroCloth NOTHING;
    grid_clear(&fixture->out.hero);
    hero_draw(&(HeroFigure){ gait, &NOTHING, &fixture->sim.sword, NULL, NULL, false },
              &fixture->hers, &fixture->out.hero);
    const int32_t waist = cells_to_the_right(fixture, 1.08f),
                  hips = cells_to_the_right(fixture, 0.88f);
    const int32_t shoulders = cells_to_the_right(fixture, 1.31f);
    CHECK(waist > 1 && waist * 4 <= hips * 3);
    CHECK(shoulders > waist && shoulders <= hips + 1);
}

/* the skeleton is thin rods in the same place */
TEST_F(Portrait, bones_are_a_thin_figure_inside_the_body) {
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    const Box body = ink_box(&fixture->out.hero);
    const int32_t body_cells = ink_cells(&fixture->out.hero);
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, DEBUG_LAYER_BONES);
    const Box bones = ink_box(&fixture->out.hero);
    const int32_t bone_cells = ink_cells(&fixture->out.hero);
    CHECK(bone_cells > 60 && bone_cells < body_cells * 2 / 3);
    CHECK(bones.left >= body.left && bones.right <= body.right);
    CHECK(bones.top > body.top); /* they end in the middle of the skull */
    CHECK_NEAR(bones.bottom, body.bottom, 1);
}

/* half way between two steps every part is half way: nothing of her trembles at 144 Hz */
TEST_F(Portrait, a_frame_between_two_steps_shows_the_middle) {
    HeroGait *gait = &fixture->sim.gait;
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    const uint32_t still = grid_hash(&fixture->out.hero);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        gait->body.prev[i].x -= 0.5f;
        gait->body.joint[i].x += 0.5f;
    }
    Cloth *cloth = &fixture->sim.outfit.cloth;
    for (int32_t i = 0; i < cloth->node_count; i++) {
        cloth->prev[i].x -= 0.5f;
        cloth->pos[i].x += 0.5f;
    }
    grid_clear(&fixture->out.hero);
    ViewFrame hers = fixture->hers;
    hers.alpha = 0.5f;
    const Sim *sim = &fixture->sim;
    hero_draw(&(HeroFigure){ gait, &sim->outfit, &sim->sword, NULL, NULL, false }, &hers,
              &fixture->out.hero);
    CHECK_INT(grid_hash(&fixture->out.hero), still);
}

/* a figure at an edge of the screen is cut off there, not before and not behind */
TEST_F(Portrait, what_is_off_the_grid_is_not_drawn) {
    draw_her(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, 0);
    Grid *grid = &fixture->out.hero;
    const int32_t whole = ink_cells(grid);
    const float width_m = (float)grid->cols / HERO_SCALE / CPM;
    const float height_m = (float)grid->rows / ROWS_PER_M;
    const Vec3 corners[] = { { 60, 0, 0.8f + height_m }, { 60 - width_m, 0, 0.8f + height_m } };
    /* her hips are in the bottom left corner, then in the right */
    for (int32_t i = 0; i < 2; i++) {
        ViewFrame hers = fixture->hers;
        hers.origin = corners[i];
        grid_clear(grid);
        const Sim *sim = &fixture->sim;
        hero_draw(&(HeroFigure){ &sim->gait, &sim->outfit, &sim->sword, NULL, NULL, false }, &hers,
                  grid);
        const Box box = ink_box(grid);
        CHECK(ink_cells(grid) > 20 && ink_cells(grid) < whole / 2);
        CHECK_INT(i == 0 ? box.left : box.right, i == 0 ? 0 : grid->cols - 1);
        CHECK_INT(box.bottom, grid->rows - 1);
    }
}

static bool portrait_setup(Portrait *fixture) {
    ground_level(&fixture->sim, 0);
    return view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS);
}

static void portrait_teardown(Portrait *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

/* standing still, facing east; only her layer, nothing hidden */
static void draw_her(Portrait *p, ViewKind kind, Vec3 at, uint32_t debug_layers) {
    p->sim.world.nents = 0;
    sim_set_hero(&p->sim, world_add_entity(&p->sim.world, at, 0.3f, 1.7f));
    Camera camera = { at, at, CPM };
    ViewScene scene = {
        .sim = &p->sim, .camera = &camera, .alpha = 1, .focus = at, .debug_layers = debug_layers
    };
    p->frame = view_frame_make(kind, &scene, &p->out.world);
    p->hers = view_hero_frame(&p->frame);
    grid_clear(&p->out.hero);
    view_draw_hero(&scene, &p->frame, &p->out);
}

static Box ink_box(const Grid *grid) {
    Box box = { grid->rows, -1, grid->cols, -1 };
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        if (grid->cells[i].glyph != GLYPH_NONE) {
            const int32_t col = i % grid->cols, row = i / grid->cols;
            box.top = row < box.top ? row : box.top;
            box.bottom = row;
            box.left = col < box.left ? col : box.left;
            box.right = col > box.right ? col : box.right;
        }
    }
    return box;
}

static int32_t ink_cells(const Grid *grid) {
    int32_t ink = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        ink += grid->cells[i].glyph != GLYPH_NONE;
    }
    return ink;
}

/* How broad she is on the row that is so high above the ground, from her middle to her right: the
 * sword is on the left. She looks at the viewer, so her right is on the left. */
static int32_t cells_to_the_right(const Portrait *p, float height_m) {
    const Grid *grid = &p->out.hero;
    const int32_t row =
        floor_to_i32(view_project(&p->hers, (Vec3){ 60, 50, height_m }).row * HERO_SCALE);
    const float middle_m = p->sim.gait.body.joint[JOINT_PELVIS].x;
    int32_t col = floor_to_i32(view_project(&p->hers, (Vec3){ middle_m, 50, 0 }).col * HERO_SCALE);
    int32_t ink = 0;
    while (grid->cells[col - ink + row * grid->cols].glyph != GLYPH_NONE) {
        ink++;
    }
    return ink;
}

static CellPos cell_of_joint(const Portrait *p, Joint joint) {
    const ScreenPos at = view_project(&p->hers, p->sim.gait.body.joint[joint]);
    return (CellPos){ floor_to_i32(at.col * HERO_SCALE), floor_to_i32(at.row * HERO_SCALE) };
}

static float depth_at(const Grid *grid, CellPos at) {
    return grid->depth_m[at.col + at.row * grid->cols];
}
