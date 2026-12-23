#include "check.h"

#include "fnv.h"

/* the reference values of the FNV-1a specification (32-bit) */
TEST(fnv1a_matches_the_published_vectors) {
    CHECK_INT(fnv1a_bytes(FNV1A_OFFSET_BASIS, "", 0), 0x811c9dc5u);
    CHECK_INT(fnv1a_bytes(FNV1A_OFFSET_BASIS, "a", 1), 0xe40c292cu);
    CHECK_INT(fnv1a_bytes(FNV1A_OFFSET_BASIS, "foobar", 6), 0xbf9cf968u);
}

TEST(hashing_in_two_calls_equals_hashing_in_one) {
    uint32_t chained = fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, "foo", 3), "bar", 3);
    CHECK_INT(chained, fnv1a_bytes(FNV1A_OFFSET_BASIS, "foobar", 6));
}
