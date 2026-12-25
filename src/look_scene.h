/* look_scene: everything the 3D picture of one display frame needs, collected from the sim: the
 * camera, the light, her mesh, the solid things, the grass and the wind round her. It is plain
 * data; glr_look draws it. The sim never knows. */
#ifndef LOOK_SCENE_H
#define LOOK_SCENE_H
#include <stdbool.h>
#include <stdint.h>

#include "eye.h"
#include "fight_world.h"
#include "grass.h"
#include "hero_drape.h"
#include "hero_shown.h"
#include "look_bamboo.h"
#include "look_blow.h"
#include "look_clippings.h"
#include "look_clouds.h"
#include "look_fall.h"
#include "look_lamps.h"
#include "look_land.h"
#include "look_life.h"
#include "look_set.h"
#include "look_tricks.h"
#include "mat4.h"
#include "orbit.h"
#include "puddles.h"
#include "rain.h"
#include "rgbf.h"
#include "skeleton.h"
#include "solid_mesh.h"
#include "village_look.h"
#include "wind.h"

struct Sim;

/* The light as the picture shows it: a surface of albedo 1 that faces `to_light` gets direct +
 * its share of sky, and 1 is a bright day. */
typedef struct {
    Vec3 to_light; /* the sun, or the moon when it is the stronger */
    Rgbf direct, sky;
    Rgbf lit, shade;      /* ground and grass, a picture on black: in the light and out of it */
    Rgbf horizon, zenith; /* colours of the air */
    Rgbf glow;            /* and of a low sun in it, round where it stands */
    Vec3 to_sun;
    float day;    /* 0 night .. 1 day: how much of the colours the eye sees */
    float lamps;  /* 0 out .. 1 lit */
    float shaded; /* 0..1: how much of the direct light casts a shadow worth drawing */
    float least;  /* 0..1: the light that ground and grass always get, for a readable night */
} LookLight;
LookLight look_light(const SkyLight *sky, const Eye *eye, NightMode night);

#define LOOK_TILE_M 2
#define LOOK_TILES_MAX 4000 /* all within GRASS_REACH_M: some 3 850 */
#define LOOK_SPHERES 16

typedef struct { /* one cell of the grass, as the shader reads it */
    /* way: grass_way_code of the lying ones; where none lie, how much is cut off, 255: all */
    uint8_t cover, length_cm, way, lying;
} LookTuft;

#define LOOK_LEAN_MAX_RAD 2.0f /* of the numbers below */
typedef struct {               /* how far a tuft leans, 32767 = LOOK_LEAN_MAX_RAD */
    int16_t x, y;
} LookLean;

typedef struct {
    int32_t cols, rows; /* one tuft for each metre of the land, for the far grass */
    LookTuft *map;      /* owned */
    uint32_t map_hash;  /* Grass.fields_hash that it was made from */
    GroundRect awake;
    LookTuft *near;           /* owned: the awake cells, GROUND_ACTIVE_COLS to a row */
    LookLean *lean;           /* owned, the same cells */
    uint8_t lying_share[256]; /* of LookTuft.lying, by Grass.lying */
} LookGrass;

#define LOOK_WATER_MM 20    /* deeper puddles look the same */
typedef struct {            /* the water on one awake cell, as the shader reads it */
    uint8_t wetness, depth; /* 255: as wet as ground gets; LOOK_WATER_MM */
} LookWet;

typedef struct { /* a square of ground with blades on it, in sight */
    float x, y;  /* its south-west corner, whole metres in the world */
} LookTile;

/* The gusts as one sees them run through a meadow: lines across the wind. The wind is averaged
 * along such lines, which leaves its fronts and largest gusts and takes the small eddies away. */
#define LOOK_GUST_BINS 128
#define LOOK_GUST_BIN_M 1.5f
typedef struct {
    Vec2 heading;                    /* unit: the way the wind blows, 0 in a calm */
    float first_m;                   /* bin 0 along the heading, from the world's corner */
    float over_mean[LOOK_GUST_BINS]; /* the wind there against its mean: 0.1 is a tenth more */
} LookGusts;

/* A wave that runs through the grass with the drifting air of the simulation. The gusts there are
 * 20 to 60 m long and the picture shows 14, so of them alone one never sees where one begins. */
#define LOOK_FRONT_M 21.0f /* a front in every so many metres of air (wave_at in common.glsl) */
#define LOOK_AIR_M (256 * LOOK_FRONT_M) /* after so many the first one comes again */
typedef struct {
    float at_her_m; /* how far along in the air she stands, 0 .. LOOK_AIR_M */
    float lean_rad;
    double drift_x_m, drift_y_m; /* and the air, when that was worked out */
    Vec2 her_m;
} LookWave;

#define LOOK_SHADOW_NEAR_M 5.5f /* half the breadth of the sharp shadow map */
#define LOOK_SEED_BOX_M 26.0f   /* the seeds in the air fill a square of this size round her */

typedef struct LookScene {
    OrbitView camera;
    Mat4 to_screen;
    float aspect; /* of the picture, breadth to height */
    Vec3 origin;  /* all places are counted from here: whole metres near her */
    Vec3 her;     /* her feet */
    Vec3 eyes[SIDE_COUNT];
    float eyes_open; /* 0..1: she blinks now and then */
    bool has_her;
    LookLight light;
    SolidMesh hero, folk, things; /* hero: her forms as they were cut; `bones` carries them. folk:
                                     the bandits, drawn as she is */
    FormBones bones;
    LookBamboo bamboo;
    HeroShown shown;
    SleeveMemory sleeves;
    LookSet set; /* mesh: owned. Built once, when `dressed_by` changes */
    void (*dressed_by)(LookSet *set);
    VillageLook village; /* owned */
    LookLamps lamps;     /* of the set, at this moment */
    const Terrain *terrain;
    LookLand land;  /* owned */
    bool has_fresh; /* fresh water near her: its level, metres in the world */
    float fresh_m;
    LookFall fall;              /* owned */
    const Waterfall *waterfall; /* these two: the sim's */
    const FallFlow *fall_flow;
    float fall_much;   /* how much water it has, 1 in dry weather */
    float fall_on_her; /* 0..1: how much of it breaks on her */
    LookGrass grass;
    LookWet *wet;   /* owned: the cells of grass.awake */
    float mirror_m; /* the height of the still water that shows what stands round it */
    bool has_mirror, is_wet, has_puddles; /* a pond, a lake or puddles; anything; puddles */
    LookClippings clippings;
    LookTile *tiles; /* owned */
    int32_t tile_count;
    Vec4 spheres[LOOK_SPHERES]; /* what darkens the ground it stands on; w: radius */
    int32_t sphere_count;
    Vec2 wind_first_m;                  /* node 0 */
    Vec2 wind[WIND_NODES * WIND_NODES]; /* m/s at 10 m */
    Vec2 wind_mean_mps;
    LookGusts gusts;
    LookWave wave;
    LookLife life;
    LookClouds clouds;
    Vec2 air_m;       /* how far the wind has blown, modulo 8 LOOK_SEED_BOX_M */
    float time_s;     /* of the sim, for waves and seeds */
    const Rain *rain; /* the sim's; its places count from the world's corner */
    const Puddles *puddles;
    float back_s;  /* so long before the end of the step is the moment of the picture */
    LookBlow blow; /* look_blow_collect fills it, after look_scene_collect */
    Vec4 hat;      /* its apex from the origin; w: its radius, 0 without one */
    Vec3 hat_up;
    Vec4 shock;              /* x, y; how far its ring has come, metres; how strong it is, 0..1 */
    Vec4 cracks[CRACKS_MAX]; /* x, y; so far they reach, metres, 0: none; a number of its own */
    uint32_t tricks_off;     /* LOOK_ bits */
} LookScene;

MUST_CHECK bool look_scene_init(LookScene *look);
void look_scene_shutdown(LookScene *look);

typedef struct {
    const struct Sim *sim;
    const Orbit *orbit;
    const Eye *eye;
    NightMode night;
    float alpha, aspect;
    void (*dress)(LookSet *set); /* the SceneDef's; NULL: no set */
} LookFrom;
void look_scene_collect(LookScene *look, const LookFrom *from);
#endif
