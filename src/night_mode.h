/* night_mode: how dark nights are shown (settings key `night`). The light itself is the same. */
#ifndef NIGHT_MODE_H
#define NIGHT_MODE_H

typedef enum {
    NIGHT_DARK,     /* as dark as they are, seen by eyes that take time to adapt */
    NIGHT_READABLE, /* never darker than a bright dusk, and no waiting for the eyes */
    NIGHT_MODE_COUNT
} NightMode;
#endif
