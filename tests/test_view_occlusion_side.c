#include <math.h>

#include "check.h"

#include "view.h"
#include "view_grounds.h"
#include "view_occlusion_fixture.h"

#define HIDDEN_HEIGHT_M 0.4f /* past the crest its head stays below the crest line */
#define HEIGHT_TOLERANCE_M 1e-3f

TEST(side_block_hides_shins_and_a_tall_post_is_a_ghost) {
    static Sim w;
    ground_level(&w, 0);
    Vec3 focus = { 40, 40, 0 };
    const float block_y_m = focus.y - 1.5f, post_y_m = focus.y - 1.0f;
    world_add_entity(&w.world, focus, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
    world_add_entity(&w.world, (Vec3){ focus.x, block_y_m, 0 }, 0.5f, 0.5f);
    world_add_entity(&w.world, (Vec3){ focus.x, post_y_m, 0 }, 0.1f, 2.0f);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Camera camera = { focus, focus, 16 };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &out.world);
    ScreenPos shin = view_project(&f, (Vec3){ focus.x + 0.25f, focus.y, 0.25f });
    CellPos shin_cell = { floor_to_i32(shin.col * FINE_SCALE),
                          floor_to_i32(shin.row * FINE_SCALE) };
    /* the low block in front covers her shins */
    CHECK_NEAR(out.fine.depth_m[shin_cell.col + shin_cell.row * out.fine.cols], block_y_m, 0.0);
    int32_t hers = 0, ghost_cells = 0, other = 0;
    ScreenPos chest = view_project(&f, (Vec3){ focus.x, focus.y, 1.2f });
    int32_t row = floor_to_i32(chest.row * FINE_SCALE), mid = floor_to_i32(chest.col * FINE_SCALE);
    for (int32_t col = mid - 1; col <= mid + 1; col++) {
        int32_t i = col + row * out.fine.cols;
        bool is_ghost = out.fine.depth_m[i] == post_y_m && (out.fine.flags[i] & CELL_GHOST) != 0;
        bool is_hers = out.fine.depth_m[i] == focus.y && out.fine.flags[i] == CELL_SOLID;
        ghost_cells += is_ghost;
        hers += is_hers;
        other += !is_ghost && !is_hers;
    }
    /* across the tall post in front, ghost cells and her own cells alternate */
    CHECK(ghost_cells > 0 && hers > 0 && other == 0);
    view_out_free(&out);
}

/* low boxes shoulder to shoulder on the 3 m in front of her, on ground that rises towards the
 * camera: solid they would hide her to the waist and more, as ghosts they leave every other cell */
TEST(side_low_things_uphill_in_front_do_not_hide_her) {
    static Sim slope;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        ground_cliff(&slope, CLIFF_FOOT_Y_M, -0.35f);
        Vec3 focus = { 40, CLIFF_FOOT_Y_M + 3.5f, 0 };
        focus.z = terrain_height(&slope.terrain, focus.x, focus.y);
        Shot shot = { VIEW_SIDE, ZOOM_CPM[zoom], FIGURE_HEIGHT_M };
        int32_t whole = draw_one_figure(&slope, shot, focus, &out);
        for (float y = focus.y - 2.75f; y < focus.y; y += 0.25f) {
            Vec3 foot = { focus.x, y, terrain_height(&slope.terrain, focus.x, y) };
            world_add_entity(&slope.world, foot, 0.5f, 0.5f);
        }
        Camera camera = { focus, focus, shot.cpm };
        ViewScene scene = scene_looking_at(&slope, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        int32_t hers = 0;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            hers += out.fine.cells[i].glyph != GLYPH_NONE && out.fine.depth_m[i] == focus.y;
        }
        CHECK(hers * 5 >= whole * 2); /* two fifths at least: half of her, less her shins */
    }
    view_out_free(&out);
}

/* the focus stands on the 3 m wall; someone 5 m behind it on the low ground is below the cut */
TEST(side_ground_at_the_cut_hides_what_is_behind_and_below) {
    static Sim w;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        ground_wall(&w);
        Vec3 focus = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M }, behind = { 40, focus.y + 5, 0 };
        world_add_entity(&w.world, behind, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&w, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: lower ground behind the cut does not show through */
        CHECK_INT(ink_count(&out.fine), 0);
        w.world.ents[0].pos.z = w.world.ents[0].prev.z = WALL_HEIGHT_M + 2;
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: the same figure lifted above the cut is drawn */
        CHECK(ink_count(&out.fine) > 0);
    }
    view_out_free(&out);
}

/* a low thing in front of the focus stands in front of the cross-section too */
TEST(side_ground_at_the_cut_leaves_what_is_in_front) {
    static Sim w;
    ground_level(&w, 0);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Shot shot = { VIEW_SIDE, 16, LOW_HEIGHT_M };
    Vec3 focus = { 40, 40, 0 }, in_front = { 40, focus.y - 1, 0 };
    int32_t whole = bare_figure_cells(shot, &out);
    /* side: the focus's own feet are whole */
    CHECK_INT(draw_one_figure(&w, shot, focus, &out), whole);
    w.world.nents = 0;
    world_add_entity(&w.world, in_front, FIGURE_RADIUS_M, LOW_HEIGHT_M);
    Camera camera = { focus, focus, shot.cpm };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    /* side: the cut hides nothing in front of it */
    CHECK(whole > 0 && ink_count(&out.fine) == whole);
    view_out_free(&out);
}

/* she stands on the low ground south of the hill; someone low just past its crest is gone,
 * someone on the slope facing her is there */
TEST(side_hill_further_back_hides_who_is_behind_it) {
    static Sim hill;
    ground_hill(&hill);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Vec3 focus = { HILL_X_M, HILL_Y_M - 20, 0 };
    const float past_the_crest_y_m = HILL_Y_M + 6, near_slope_y_m = HILL_Y_M - 6;
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&hill, &camera, focus);
        Vec3 feet = { HILL_X_M, past_the_crest_y_m, 0 };
        feet.z = terrain_height(&hill.terrain, feet.x, feet.y);
        hill.world.nents = 0;
        world_add_entity(&hill.world, feet, FIGURE_RADIUS_M, HIDDEN_HEIGHT_M);
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: a low figure past the crest is hidden */
        CHECK_INT(ink_count(&out.fine), 0);
        hill.world.ents[0].pos.y = hill.world.ents[0].prev.y =
            near_slope_y_m; /* the same height there */
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: on the slope facing her it is drawn */
        CHECK(ink_count(&out.fine) > 0);
    }
    view_out_free(&out);
}

TEST(side_land_behind_shows_only_what_rises_above_the_cut) {
    static Sim hill, level;
    ground_hill(&hill);
    ground_level(&level, 0);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Vec3 focus = { HILL_X_M, HILL_Y_M - 20, 0 };
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&level, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        int32_t behind = 0, off_the_land = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            behind += out.world.cells[i].glyph != GLYPH_NONE && out.world.depth_m[i] > focus.y;
        }
        /* side: level land behind the cut adds no cell */
        CHECK_INT(behind, 0);
        scene.sim = &hill;
        view_draw(VIEW_SIDE, &scene, &out);
        ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &out.world);
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            if (out.world.cells[i].glyph == GLYPH_NONE || out.world.depth_m[i] <= focus.y) {
                continue;
            }
            ScreenPos bottom = { (float)(i % out.world.cols) + 0.5f,
                                 (float)(i / out.world.cols) + 1, out.world.depth_m[i] };
            Vec3 p = view_unproject(&f, bottom);
            float here_m = terrain_height(&hill.terrain, p.x, p.y);
            float nearer_m = terrain_height(&hill.terrain, p.x, p.y - 1);
            behind++;
            off_the_land += p.z > here_m + HEIGHT_TOLERANCE_M ||
                            p.z < nearer_m - 1 / f.rpm - HEIGHT_TOLERANCE_M;
        }
        /* side: the hill further back rises above the cut */
        CHECK(behind > 0);
        /* side: its cells carry the depth of the land they show */
        CHECK_INT(off_the_land, 0);
    }
    view_out_free(&out);
}
