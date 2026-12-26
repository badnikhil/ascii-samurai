/* A small file of our own is read right, and nothing that a stranger's file may hold does harm. */
#include "bvh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "rng.h"

static const char SMALL[] = "HIERARCHY\n"
                            "ROOT Hips\n{\n  OFFSET 0 0 0\n"
                            "  CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation "
                            "Yrotation\n"
                            "  JOINT Arm\n  {\n    OFFSET 0 10 0\n    CHANNELS 3 Zrotation "
                            "Xrotation Yrotation\n"
                            "    End Site\n    {\n      OFFSET 5 0 0\n    }\n  }\n}\n"
                            "MOTION\nFrames: 2\nFrame Time: 0.0083333\n"
                            "1 2 3 0 0 0 0 0 0\n1 2 3 90 0 0 0 90 0\n";

static void check_near(Vec3 is, Vec3 should) {
    CHECK_NEAR(is.x, should.x, 1e-4f);
    CHECK_NEAR(is.y, should.y, 1e-4f);
    CHECK_NEAR(is.z, should.z, 1e-4f);
}

/* text without a 0 behind it, so that the sanitizer sees any step past its end */
static const char *parse(Bvh *bvh, const char *text, size_t length) {
    char *own = malloc(length + (length == 0));
    memcpy(own, text, length);
    const char *wrong = bvh_parse(bvh, own, length);
    free(own);
    return wrong;
}

TEST(a_small_file_is_read_and_its_joints_turn) {
    Bvh bvh;
    REQUIRE(parse(&bvh, SMALL, strlen(SMALL)) == NULL);
    CHECK_INT(bvh.joints, 3);
    CHECK_INT(bvh.frames, 2);
    CHECK_INT(bvh.channels, 9);
    CHECK(strcmp(bvh.joint[1].name, "Arm") == 0);
    BvhPlace place[BVH_JOINTS_MAX];
    bvh_places(&bvh, BVH_REST, place);
    check_near(place[2].at, (Vec3){ 5, 10, 0 });
    bvh_places(&bvh, 0, place);
    check_near(place[2].at, (Vec3){ 6, 12, 3 });
    /* a quarter turn about z: up becomes -x; the end of the arm, x, goes up */
    bvh_places(&bvh, 1, place);
    check_near(place[1].at, (Vec3){ 1 - 10, 2, 3 });
    check_near(place[2].at, (Vec3){ 1 - 10, 2 + 5, 3 });
    bvh_free(&bvh);
}

TEST(turns_about_the_three_axes_are_those_of_the_right_hand) {
    static const char *const CHANNELS[3] = { "Xrotation", "Yrotation", "Zrotation" };
    static const Vec3 GOES_TO[3] = { { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }; /* y does */
    for (int32_t i = 0; i < 3; i++) {
        char text[256];
        snprintf(text, sizeof text,
                 "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 %s End Site { OFFSET 0 1 0 } } "
                 "MOTION Frames: 2 Frame Time: 0.01 0 90",
                 CHANNELS[i]);
        Bvh bvh;
        REQUIRE(parse(&bvh, text, strlen(text)) == NULL);
        BvhPlace place[BVH_JOINTS_MAX];
        bvh_places(&bvh, 1, place);
        check_near(place[1].at, GOES_TO[i]);
        bvh_free(&bvh);
    }
}

TEST(a_file_that_ends_too_early_is_refused_wherever_it_ends) {
    const size_t whole = strlen(SMALL);
    for (size_t length = 0; length + 3 < whole; length++) { /* the last number may be shorter */
        Bvh bvh;
        CHECK(parse(&bvh, SMALL, length) != NULL);
        CHECK(bvh.value == NULL);
    }
}

TEST(what_is_wrong_in_a_file_is_refused) {
    static const char *const WRONG[] = {
        "",
        "not a bvh",
        "HIERARCHY ROOT a { OFFSET 0 0 nan CHANNELS 0 } MOTION Frames: 2 Frame Time: 0.01",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 7 } MOTION",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Wrotation } MOTION",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation CHANNELS 1 Xrotation } MOTION",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation } MOTION Frames: 2000000000 Frame "
        "Time: 0.01 1 2",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation } MOTION Frames: 30000 Frame Time: "
        "0.01 1 2",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation } MOTION Frames: -2 Frame Time: "
        "0.01 1 2",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation } MOTION Frames: 2 Frame Time: 0 1 2",
        "HIERARCHY ROOT a { OFFSET 0 0 0 CHANNELS 1 Xrotation } MOTION Frames: 2 Frame Time: 0.01 "
        "1 inf",
        "HIERARCHY ROOT a { OFFSET 0 0 0 } } } MOTION Frames: 2 Frame Time: 0.01 1 2",
        "HIERARCHY ROOT aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa "
        "{ OFFSET 0 0 0 }",
    };
    for (size_t i = 0; i < sizeof WRONG / sizeof WRONG[0]; i++) {
        Bvh bvh;
        CHECK(parse(&bvh, WRONG[i], strlen(WRONG[i])) != NULL);
        CHECK(bvh.value == NULL && bvh.joints == 0);
    }
}

TEST(joints_without_end_are_refused) {
    char text[8000] = "HIERARCHY ROOT a {";
    for (int32_t i = 0; i < 400; i++) {
        strcat(text, " JOINT b {");
    }
    Bvh bvh;
    CHECK(parse(&bvh, text, strlen(text)) != NULL);
}

/* read or refused, but never past the end, and what is read has only numbers in it */
TEST(damaged_files_do_no_harm) {
    Rng rng;
    rng_seed(&rng, 11);
    int32_t read = 0;
    for (int32_t i = 0; i < 20000; i++) {
        char text[sizeof SMALL];
        memcpy(text, SMALL, sizeof SMALL);
        for (int32_t k = 0; k < 1 + i % 4; k++) {
            const int32_t at = (int32_t)rng_range(&rng, 0, (float)strlen(SMALL) - 0.01f);
            text[at] = (char)(i % 3 ? "0123456789.-+eE{} \n"[(int32_t)rng_range(&rng, 0, 18.9f)]
                                    : (int32_t)rng_range(&rng, 0, 255.9f));
        }
        Bvh bvh;
        if (parse(&bvh, text, sizeof SMALL - 1) != NULL) {
            continue;
        }
        read++;
        BvhPlace place[BVH_JOINTS_MAX];
        bvh_places(&bvh, bvh.frames - 1, place);
        CHECK(isfinite(vec3_len(place[bvh.joints - 1].at)));
        bvh_free(&bvh);
    }
    CHECK(read > 100);
}
