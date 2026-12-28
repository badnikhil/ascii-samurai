/* look_tricks: the layers and effects of the 3D picture, each of which can be left out on its own,
 * to see what it does: ./game --view world --look-off shadow,rim */
#ifndef LOOK_TRICKS_H
#define LOOK_TRICKS_H
#include <stdbool.h>
#include <stdint.h>

#define LOOK_TRICKS(TRICK)                                                         \
    TRICK(FILL, "fill")       /* the dark body under the letters */                               \
    TRICK(LETTERS, "letters") /* the lit letters on a surface */                                  \
    TRICK(LIGHTS, "lights")   /* the brightest ones once more, over the surface */                \
    TRICK(GRASS, "grass")     /* strokes */                                                       \
    TRICK(SHADOW, "shadow")   /* from the shadow maps */                                          \
    TRICK(CONTACT, "contact") /* darker where things touch the ground */                          \
    TRICK(RIM, "rim")         /* a light edge against what is behind */                           \
    TRICK(GLOW, "glow")       /* round the brightest letters */                                   \
    TRICK(OUTLINE, "outline") /* a dark line round her */                                         \
    TRICK(SEEDS, "seeds")     /* what flies in the wind */                                        \
    TRICK(BLOW, "blow")       /* the arc of her blade and where it met things */                  \
    TRICK(TOE, "toe")         /* dim signs sink into black, bright ones stay */                   \
    TRICK(CLOUDS, "clouds")   /* their shadows on the land */                                     \
    TRICK(AIR, "air")         /* damp air shines round a lamp */                                  \
    TRICK(TREES, "trees")     /* and their shadows */                                             \
    TRICK(SKY, "sky")         /* clouds, sun, moon and stars; off: the plain colours */           \
    TRICK(SNOW, "snow")       /* what falls and lies in the cold */                               \
    TRICK(RAYS, "rays")       /* what water and wet ground throw back */                          \
    TRICK(RINGS, "rings")     /* waves on the water from whatever touches it */                   \
    TRICK(CATCH, "catch")     /* the koi in her hand, drops, water over the hand */               \
    TRICK(DEER, "deer")       /* the herd */                                                      \
    TRICK(GRADE, "grade")     /* the colours of the hour over the whole picture */                \
    TRICK(SKYSHADE, "skyshade") /* dark under eaves and between houses */                         \
    TRICK(THROUGH, "through") /* she is seen through what hides her */                            \
    TRICK(REEDS, "reeds")     /* along still water */                                             \
    TRICK(LEAVES, "leaves")   /* that fall and lie */                                             \
    TRICK(SOFT, "soft")       /* shadows softer the farther off the thing is that throws them */  \
    TRICK(SKIM, "skim")       /* the drops that a skipped stone throws up */                      \
    TRICK(CUT, "cut")         /* the house she is in is laid open */                              \
    TRICK(WET, "wet")         /* people and things in the rain and out of the water */            \
    TRICK(BACKLIT, "backlit") /* light through leaves, blades, straw and silk */                  \
    TRICK(CORNERS, "corners") /* dark where things meet, under eaves and brims */                 \
    TRICK(LENS, "lens")       /* what is nearer or farther than she is goes out of focus */       \
    TRICK(MOTION, "motion")   /* what is fast draws a streak */                                   \
    TRICK(MIST, "mist")       /* in damp calm air: over water, in hollows, round lamps */         \
    TRICK(FIRE, "fire")       /* flames, embers, smoke, and the sparks of a blade */              \
    TRICK(BOUNCE, "bounce")   /* what is lit lights what is near it */                            \
    TRICK(SKYLIGHT, "skylight") /* each place gets the colours of the sky that it sees */         \
    TRICK(CLOTH, "cloth")     /* what hangs: door curtains, banners, washing, papers */           \
    TRICK(STORM, "storm")     /* lightning, and what it lights */                                 \
    TRICK(HOUR, "hour")       /* the light of the hour and of lamps; off: an even noon */         \
    TRICK(HORSE, "horse")     /* it, its prints and its dust */                                   \
    TRICK(FOWL, "birds")      /* sparrows, crows, the heron */                                    \
    TRICK(FIREWORKS, "fireworks") /* shells, and the light of their bursts */

/* how much of the 3D picture a card has to do; auto: light on a slow one */
typedef enum { DETAIL_AUTO, DETAIL_FULL, DETAIL_LIGHT } LookDetail;

enum {
#define TRICK(id, name) LOOK_TRICK_BIT_##id,
    LOOK_TRICKS(TRICK)
#undef TRICK
        LOOK_TRICK_COUNT
};
enum {
#define TRICK(id, name) LOOK_##id = INT64_C(1) << LOOK_TRICK_BIT_##id,
    LOOK_TRICKS(TRICK)
#undef TRICK
};

/* "shadow,rim" -> bits; false when a name is none of them */
bool look_tricks_parse(const char *names, uint64_t *out_bits);
const char *look_trick_name(int32_t index);
#endif
