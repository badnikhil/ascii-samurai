#include "look_tricks.h"

#include <string.h>

static const char *const NAMES[LOOK_TRICK_COUNT] = {
#define TRICK(id, name) [LOOK_TRICK_BIT_##id] = name,
    LOOK_TRICKS(TRICK)
#undef TRICK
};

const char *look_trick_name(int32_t index) {
    return NAMES[index];
}

bool look_tricks_parse(const char *names, uint64_t *out_bits) {
    *out_bits = 0;
    while (*names) {
        const size_t chars = strcspn(names, ",");
        int32_t i = 0;
        while (i < LOOK_TRICK_COUNT &&
               (strlen(NAMES[i]) != chars || memcmp(NAMES[i], names, chars) != 0)) {
            i++;
        }
        if (i == LOOK_TRICK_COUNT) {
            return false;
        }
        *out_bits |= UINT64_C(1) << i;
        names += chars;
        names += *names == ',';
    }
    return true;
}
