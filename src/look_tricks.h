/* look_tricks: the layers and effects of the 3D picture, each of which can be left out on its own,
 * to see what it does: ./game --view world --look-off shell,haze */
#ifndef LOOK_TRICKS_H
#define LOOK_TRICKS_H
#include <stdbool.h>
#include <stdint.h>

#define LOOK_TRICKS(TRICK)                                                            \
    TRICK(FILL, "fill")         /* the dark body under the letters */                 \
    TRICK(LETTERS, "letters")   /* the lit letters on a surface */                    \
    TRICK(DEEP, "deep")         /* a dimmer sheet of letters under them */            \
    TRICK(LIGHTS, "lights")     /* the brightest ones once more, over the surface */  \
    TRICK(GRASS, "grass")       /* blades */                                          \
    TRICK(SHADOW, "shadow")     /* from the shadow maps */                            \
    TRICK(CONTACT, "contact")   /* darker where things touch the ground */            \
    TRICK(RIM, "rim")           /* a light edge against what is behind */             \
    TRICK(HAZE, "haze")                                                               \
    TRICK(GLOW, "glow")         /* round the brightest letters */                     \
    TRICK(OUTLINE, "outline")   /* a dark line round her */                           \
    TRICK(SEEDS, "seeds")       /* what flies in the wind */                          \
    TRICK(FLOWERS, "flowers")   /* the white heads of the tall grass */               \
    TRICK(SURFACE, "surface")   /* letters lie on surfaces; without: a grid on the screen */

/* how much of the 3D picture a card has to do; auto: light on a slow one */
typedef enum { DETAIL_AUTO, DETAIL_FULL, DETAIL_LIGHT } LookDetail;

enum {
#define TRICK(id, name) LOOK_TRICK_BIT_##id,
    LOOK_TRICKS(TRICK)
#undef TRICK
        LOOK_TRICK_COUNT
};
enum {
#define TRICK(id, name) LOOK_##id = 1 << LOOK_TRICK_BIT_##id,
    LOOK_TRICKS(TRICK)
#undef TRICK
};

/* "shell,haze" -> bits; false when a name is none of them */
bool look_tricks_parse(const char *names, uint32_t *out_bits);
const char *look_trick_name(int32_t index);
#endif
