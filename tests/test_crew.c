#include "crew.h"

#include <string.h>

#include "check.h"

#define PARTS 97
#define ROUNDS 2000

typedef struct {
    int32_t times[PARTS]; /* each part writes only its own */
} Tally;

static void count_one(void *about, int32_t part) {
    ((Tally *)about)->times[part]++;
}

/* as many hands as cores, none, and more */
TEST(each_part_is_done_once_with_any_number_of_hands) {
    for (int32_t hands = 0; hands <= CREW_MOST; hands += 2) {
        Crew *crew = crew_start(hands);
        Tally tally = { { 0 } };
        for (int32_t round = 0; round < ROUNDS; round++) {
            crew_share(crew, count_one, &tally, round % (PARTS + 1));
        }
        int32_t sum = 0, expected = 0;
        for (int32_t round = 0; round < ROUNDS; round++) {
            expected += round % (PARTS + 1);
        }
        for (int32_t part = 0; part < PARTS; part++) {
            sum += tally.times[part];
            CHECK(part == 0 || tally.times[part] <= tally.times[part - 1]);
        }
        CHECK(sum == expected);
        crew_end(crew);
    }
}

TEST(a_crew_that_never_worked_goes_home) {
    Crew *crew = crew_start(3);
    CHECK(crew != NULL);
    crew_end(crew);
    crew_end(NULL);
    CHECK(crew_start(0) == NULL);
}
