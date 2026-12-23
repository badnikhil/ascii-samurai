#include "check.h"

#include <math.h>

#include "grass_trail.h"

#define PI 3.14159265358979

/* the share of shoots that lie, kept in a byte */

TEST(share_that_lies_is_kept_to_within_one_percent_of_itself) {
    for (double share = 0.02; share <= 1; share += 0.001) {
        const uint8_t level = grass_lying_level((float)share);
        CHECK_REL((double)grass_lying_share(level), share, 0.01);
    }
}

TEST(nothing_lies_at_level_0_and_everything_at_level_255) {
    CHECK_NEAR(grass_lying_share(0), 0, 0);
    CHECK_NEAR(grass_lying_share(255), 1, 1e-6);
    CHECK_INT(grass_lying_level(0), 0);
    CHECK_INT(grass_lying_level(-1), 0);
    CHECK_INT(grass_lying_level(0.01f), 0); /* too few to keep */
    CHECK_INT(grass_lying_level(1), 255);
    CHECK_INT(grass_lying_level(3), 255);
}

/* 6 hours are the time constant and a tick is 1/256 of a day: 64 ticks leave 1 / e */
TEST(share_falls_to_1_over_e_in_64_ticks_and_to_a_half_in_44) {
    const uint8_t level = grass_lying_level(0.74f);
    CHECK_REL((double)grass_lying_share((uint8_t)(level - 64)), 0.74 / exp(1), 0.01);
    CHECK_REL((double)grass_lying_share((uint8_t)(level - 44)), 0.74 / 2, 0.02);
}

/* a tread at step 100 found a tenth of the shoots down and lays 7 in 10: 2 in 100 go each step */
TEST(shoots_that_a_tread_lays_go_down_one_after_the_other) {
    const uint8_t level = grass_lying_level(0.7f);
    const GrassTrodden mark = { .falls_from_step = 100, .down_before = 0.1f };
    CHECK_NEAR(grass_share_down(level, &mark, 100, 0), 0.1, 1e-6);
    CHECK_NEAR(grass_share_down(level, &mark, 100, 0.5f), 0.1, 1e-6);
    CHECK_NEAR(grass_share_down(level, &mark, 110, 0), 0.3, 1e-6);
    CHECK_NEAR(grass_share_down(level, &mark, 110, 0.5f), 0.29, 1e-6);
    CHECK_NEAR(grass_share_down(level, &mark, 131, 0), 0.7, 0.01);
    CHECK_NEAR(grass_share_down(level, &mark, 5000, 0), 0.7, 0.01);
    const GrassTrodden never = { 0 };
    CHECK_NEAR(grass_share_down(level, &never, 1, 0), 0.7, 0.01);
}

/* the way they lie, kept in a byte */

TEST(way_is_kept_to_within_a_degree) {
    for (int32_t i = -720; i < 720; i++) {
        const double angle = i * PI / 360;
        const Vec2 way = { (float)(0.3 * cos(angle)), (float)(0.3 * sin(angle)) };
        const Vec2 kept = grass_way(grass_way_code(way));
        CHECK_NEAR(vec2_len(kept), 1, 1e-5);
        CHECK(((double)way.x * (double)kept.x + (double)way.y * (double)kept.y) / 0.3 >
              cos(PI / 180));
    }
}

/* ticks of the calendar */

TEST(ticks_are_the_marks_passed_between_two_days) {
    CHECK_INT(grass_ticks_between(10.0, 10.5, 256), 128);
    CHECK_INT(grass_ticks_between(10.0, 10.0, 256), 0);
    CHECK_INT(grass_ticks_between(10.0 + 0.9 / 256, 10.0 + 1.1 / 256, 256), 1);
    CHECK_INT(grass_ticks_between(10.0 + 1.1 / 256, 10.0 + 1.9 / 256, 256), 0);
    CHECK_INT(grass_ticks_between(10.0, 12.0, 6), 12);
    CHECK_INT(grass_ticks_between(12.0, 10.0, 6), 0); /* the calendar was set back */
}

/* a step of the game is 1 / 86400 of a day: many small spans make up the long one */
TEST(ticks_of_every_step_add_up_to_those_of_the_whole_time) {
    const double from = 171.25;
    int32_t sum = 0;
    for (int32_t step = 0; step < 86400; step++) {
        sum += grass_ticks_between(from + step / 86400.0, from + (step + 1) / 86400.0, 256);
    }
    CHECK_INT(sum, 256);
}

/* a strip of 2 * half_width that passes a cell of 0.25 m at this distance from its middle */

TEST(cell_is_covered_by_what_of_the_strip_falls_on_it) {
    CHECK_NEAR(grass_strip_share(0, 0.15f), 1, 1e-6);        /* wider than the cell */
    CHECK_NEAR(grass_strip_share(0, 0.05f), 0.4, 1e-6);      /* 10 of 25 cm */
    CHECK_NEAR(grass_strip_share(0.125f, 0.05f), 0.2, 1e-6); /* its middle on the border */
    CHECK_NEAR(grass_strip_share(0.1f, 0.05f), 0.3, 1e-6);
    CHECK_NEAR(grass_strip_share(0.25f, 0.15f), 0.1, 1e-6);
    CHECK_NEAR(grass_strip_share(0.3f, 0.15f), 0, 1e-6);
    CHECK_NEAR(grass_strip_share(2, 0.15f), 0, 0);
}

TEST(neighbouring_cells_share_a_strip_without_loss_wherever_it_runs) {
    for (float at = 0; at <= 0.25f; at += 0.01f) {
        double sum = 0;
        for (int32_t cell = -3; cell <= 3; cell++) {
            sum += (double)grass_strip_share(fabsf((float)cell * 0.25f - at), 0.08f);
        }
        CHECK_NEAR(sum * 0.25, 0.16, 1e-5);
    }
}
