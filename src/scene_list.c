#include "scene_list.h"

#include <string.h>

/* One row per scene: SCENE(wind) stands for `const SceneDef scene_wind` in src/scene_wind.c. A
 * scene goes directly under the slot of the system it shows, the slots of sim.h, so that two
 * branches that show different systems merge without touching each other. The slot comments
 * stay, also when a slot is filled, and every line keeps its backslash; the comment after the
 * last one ends the list. */
/* clang-format off */
#define SCENES(SCENE) \
    SCENE(core) \
    SCENE(flat) \
    /*  0 terrain */ \
    SCENE(island) \
    /*  1 clock and calendar */ \
    /*  2 sky */ \
    SCENE(sky) \
    SCENE(shadows) \
    /*  3 atmosphere, clouds */ \
    SCENE(weather) \
    SCENE(storm) \
    /*  4 wind field */ \
    SCENE(windtunnel) \
    /*  5 agents decide */ \
    SCENE(slope) \
    SCENE(deer) \
    SCENE(villagers) \
    SCENE(horse) \
    SCENE(horsejump) \
    /*  6 bodies */ \
    SCENE(pins) \
    /*  7 hero body */ \
    SCENE(hero) \
    SCENE(slash) \
    SCENE(duel) \
    SCENE(fight) \
    SCENE(exchange) \
    SCENE(bandits) \
    SCENE(bones) \
    /*  8 vegetation */ \
    SCENE(meadow) \
    SCENE(bamboo) \
    SCENE(trees) \
    SCENE(forest) \
    SCENE(bamboocut) \
    SCENE(sakura) \
    SCENE(treefall) \
    SCENE(logs) \
    /*  9 precipitation */ \
    /* 10 water */ \
    SCENE(waterfall) \
    SCENE(knocker) \
    SCENE(lantern) \
    SCENE(koi) \
    SCENE(swim) \
    SCENE(lake) \
    SCENE(boat) \
    /* 11 ground */ \
    /* 12 fire */ \
    SCENE(fire) \
    /* 13 objects */ \
    SCENE(shatter) \
    SCENE(evening) \
    SCENE(templebell) \
    SCENE(skim) \
    SCENE(rope_bridge) \
    /* 14 particles */ \
    SCENE(fireflies) \
    SCENE(leaves) \
    /* 15 light sources */ \
    SCENE(lane) \
    SCENE(cloth) \
    SCENE(lanterns) \
    SCENE(firelane) \
    SCENE(snowlane) \
    SCENE(folkalive) \
    SCENE(snowworld) \
    SCENE(whetstone) \
    SCENE(house) \
    /* 16 camera, views */ \
    /* clang-format on */

#define DECLARE_SCENE(id) extern const SceneDef scene_##id;
SCENES(DECLARE_SCENE)

#define SCENE_ADDRESS(id) &scene_##id,
static const SceneDef *const ALL[] = { SCENES(SCENE_ADDRESS) };

int32_t scene_count(void) {
    return (int32_t)(sizeof ALL / sizeof ALL[0]);
}

const SceneDef *scene_at(int32_t index) {
    return ALL[index];
}

const SceneDef *scene_find(const char *name) {
    for (int32_t i = 0; i < scene_count(); i++) {
        if (!strcmp(ALL[i]->name, name)) {
            return ALL[i];
        }
    }
    return NULL;
}
