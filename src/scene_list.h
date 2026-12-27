/* scene_list: the named starting situations `./game --scene <name>` picks from.
 * A scene is one file, src/scene_<name>.c, that defines `const SceneDef
 * scene_<name>`, and one row for it in scene_list.c. It says how a fresh Sim is
 * shaped, which places F5..F8 go to, what the keys 1..4 do and how a headless run
 * moves the hero. */
#ifndef SCENE_LIST_H
#define SCENE_LIST_H
#include <stdbool.h>
#include <stdint.h>

#include "footing.h"
#include "input.h"
#include "sim.h"
#include "vec.h"

#define SCENE_PLACES 4 /* the actions ACT_DEBUG_PLACE_1.. */
#define SCENE_KEYS 4   /* the actions ACT_DEBUG_SCENE_1.. */

typedef struct {
    const char *name; /* where, for the key legend; NULL: no place, its key does nothing */
    Vec2 at_m;
} ScenePlace;

struct LookSet;

typedef struct {
    const char *name;    /* what --scene takes */
    const char *summary; /* one line for the list of scenes */
    SimGround ground;    /* what sim_init makes: level ground (0) or the island of the seed */
    bool has_weather;    /* the weather of the seed; false: a clear day until a key lets it go */
    /* Shapes the Sim that sim_init just made, through the systems' public functions only (the
     * day and the hour with sim_set_calendar; --start wins over it). The
     * hero is in it already and is put at places[0] afterwards. */
    void (*setup)(Sim *sim);
    void (*placed)(Sim *sim);                 /* once she is there; NULL: nothing */
    void (*script)(Input *in, uint32_t step); /* a headless run's input; NULL: she stands still */
    ScenePlace places[SCENE_PLACES];          /* the first is the start and must be there */
    Vec3 seen_from; /* the world view's camera at first: degrees, as --orbit; 0: the usual one */
    bool starts_at_fall; /* the first is the shore of the waterfall's pool, if the seed has one */
    /* key 0..SCENE_KEYS-1 for the keys 1..4, called just before a step; NULL when key_names has
     * no name */
    void (*on_key)(Sim *sim, int32_t key);
    const char *key_names[SCENE_KEYS];  /* what each key does; NULL: nothing */
    void (*dress)(struct LookSet *set); /* what only the 3D picture shows; NULL: nothing */
    float moon_wide; /* as LookScene.moon_wide; with moon_hangs */
    Vec2 moon_hangs; /* as LookScene.moon_hangs; 0: where it hangs everywhere */
    PavedAt paved_at; /* what of that she walks on, for the sound of her steps; NULL: nothing */
    uint32_t debug_layers; /* DEBUG_LAYER_* bits of view.h: what is drawn besides the world */
} SceneDef;

/* the script of scene core, for any scene with 12 m of free ground east and 24 m north of its
 * start: a square, walked and run in turn, with a jump every 1.5 s */
void scene_core_walk(Input *in, uint32_t step);

/* grass and trees on the island, for any scene that is on it */
void scene_island_setup(Sim *sim);
void scene_island_land(Sim *sim); /* the same without its people */

/* the breeze that scene windtunnel starts with and what its keys 1..4 do, for any scene that shows
 * something in the wind */
extern const Vec2 SCENE_START_WIND_MPS;
void scene_wind_key(Sim *sim, int32_t key);
#define SCENE_WIND_KEY_NAMES { "stronger wind", "weaker", "turn it", "let it change by itself" }

extern const SceneDef scene_lane; /* scene_lanterns.c builds on it */
extern const SceneDef scene_lanterns; /* scene_firelane.c builds on it */

int32_t scene_count(void);
const SceneDef *
scene_at(int32_t index); /* 0..scene_count()-1; 0 is the one a SceneConfig without a def gets */
const SceneDef *scene_find(const char *name); /* NULL when there is none */
#endif
