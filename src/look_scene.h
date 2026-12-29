/* look_scene: everything the 3D picture of one display frame needs, collected from the sim: the
 * camera, the light, her mesh, the solid things, the grass and the wind round her. It is plain
 * data; glr_look draws it. The sim never knows. */
#ifndef LOOK_SCENE_H
#define LOOK_SCENE_H
#include <stdbool.h>
#include <stdint.h>

#include "bamboo_snow.h"
#include "eye.h"
#include "fight_world.h"
#include "fireworks.h"
#include "grass.h"
#include "hero_drape.h"
#include "hero_hat.h"
#include "hero_shown.h"
#include "hero_swim.h"
#include "look_bamboo.h"
#include "look_blow.h"
#include "look_clippings.h"
#include "look_clouds.h"
#include "look_deer.h"
#include "look_fowl.h"
#include "look_horse.h"
#include "look_fall.h"
#include "look_fires.h"
#include "look_fireworks.h"
#include "look_flash.h"
#include "look_folk.h"
#include "look_grass.h"
#include "look_grass_fire.h"
#include "look_hanging.h"
#include "look_house.h"
#include "look_lamps.h"
#include "look_land.h"
#include "look_life.h"
#include "look_rings.h"
#include "look_set.h"
#include "look_skim.h"
#include "look_sky.h"
#include "look_storm.h"
#include "look_reeds.h"
#include "look_trees.h"
#include "look_tricks.h"
#include "look_wet.h"
#include "wetness.h"
#include "look_wind.h"
#include "look_yards.h"
#include "mat4.h"
#include "orbit.h"
#include "puddles.h"
#include "quality.h"
#include "rain.h"
#include "rgbf.h"
#include "skeleton.h"
#include "snow.h"
#include "snow_roofs.h"
#include "solid_mesh.h"
#include "village_look.h"
#include "villagers.h"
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
    Rgbf dims, brights;   /* the grade: the hour's colour in what is dim and what is bright */
    float of_noon;        /* how bright the land is at this hour against a clear noon, 0.18 .. 1 */
    float colourful;      /* 1: colours as they are */
    float day;    /* 0 night .. 1 day: how much of the colours the eye sees */
    float lamps;  /* 0 out .. 1 lit */
    float shaded; /* 0..1: how much of the direct light casts a shadow worth drawing */
    float least;  /* 0..1: the light that ground and grass always get, for a readable night */
} LookLight;
LookLight look_light(const SkyLight *sky, const Eye *eye, NightMode night);
LookLight look_light_at_noon(void); /* clear, the lamps out: whatever the hour is */

#define LOOK_SPHERES 16

#define LOOK_SHADOW_NEAR_M 5.5f /* half the breadth of the sharp shadow map */
#define LOOK_SEED_BOX_M 26.0f   /* the seeds in the air fill a square of this size round her */

typedef struct {
    Vec3 mouth, ahead, mps; /* from the origin; unit */
} LookBreath;

typedef struct LookScene {
    struct Crew *crew; /* NULL, or whose threads may help */
    OrbitView camera;
    Mat4 to_screen;
    float aspect; /* of the picture, breadth to height */
    Vec3 origin;  /* all places are counted from here: whole metres near her */
    Vec3 her;     /* her feet */
    Vec3 about;   /* what the picture is of: she, or what a camera that stands looks at. How dense
                     rain and grass are drawn goes by it, or they would change as she walks */
    Vec3 eyes[SIDE_COUNT];
    float eyes_open; /* 0..1: she blinks now and then */
    float steel; /* of her sword: 0 dull and grey .. 1 a clear mirror (blade_edge.h) */
    bool has_her;
    LookLight light;
    SolidMesh hero, folk, things; /* hero: her forms as they were cut; `bones` carries them. folk:
                                     the bandits and the villagers, drawn as she is */
    MeshMotion *hero_motion, *folk_motion; /* owned: the same places, for the card */
    FolkPlaces folk_places;
    uint32_t folk_who; /* which villagers follow the bandits in the mesh */
    FormBones bones;
    LookBamboo bamboo;
    LookTrees trees;
    LookReeds reeds;
    HeroShown shown;
    SleeveMemory sleeves;
    HatSway hat_sway;
    LookSet set; /* mesh: owned. Built once, when `dressed_by` changes */
    void (*dressed_by)(LookSet *set);
    int32_t lamps_of_set; /* so many it was built with; behind them are those on the river */
    VillageLook village;  /* owned */
    LookYards yards;      /* owned: the ground between its houses */
    LookLamps lamps;      /* of the set, at this moment */
    LookHangings hangings;
    bool is_filmed;       /* by a camera that stands: she may be hidden, the eye stays as it is */
    LampEye lamp_eye;     /* and an eye that gets used to them, from picture to picture */
    LookCut cut;          /* of the house she is in */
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
    bool is_burnt; /* some of the ground near her */
    LookClippings clippings;
    LookTile *tiles; /* owned */
    int32_t tile_count, near_tiles; /* those after the second all lie beyond GRASS_FAR_M */
    Vec4 spheres[LOOK_SPHERES]; /* what darkens the ground it stands on; w: radius */
    int32_t sphere_count;
    Vec2 wind_first_m;                  /* node 0 */
    Vec2 wind[WIND_NODES * WIND_NODES]; /* m/s at 10 m */
    Vec2 wind_mean_mps;
    LookGusts gusts;
    LookWave wave;
    LookLife life;
    LookSkim skim;
    float moon_wide; /* half of it, as a slope: the true one has 0.0046 */
    Vec2 moon_hangs; /* where in the picture calm water shows the moon: slopes, right and up */
    LookRings rings; /* what touches the water: look_rings_drop */
    LookDeer deer;
    LookFowl fowl;
    LookHorse horse;
    LookClouds clouds;
    LookSky heaven;
    Vec2 air_m;       /* how far the wind has blown, modulo 8 LOOK_SEED_BOX_M */
    float time_s;     /* of the sim, for waves and seeds */
    const Rain *rain; /* the sim's; its places count from the world's corner */
    const Puddles *puddles;
    const Snow *snow;
    const BambooSnow *bamboo_snow;
    const SnowAir *snow_air;
    const SnowRoofs *snow_roofs;
    LookBreath breaths[VILLAGERS_MAX]; /* of the villagers in the picture */
    int32_t breath_count;
    Vec3 her_mps;
    float air_c;
    float mist; /* 0 clear .. 1 as thick as it gets */
    float back_s;  /* so long before the end of the step is the moment of the picture */
    LookFires fires;
    LookGrassFire grass_fire;
    const Fireworks *fireworks; /* the sim's */
    float fireworks_light;      /* 0..1: how much of the light is theirs */
    LookFlash flash;
    LookStorm storm;
    bool has_soft_lightning; /* the setting */
    LookBlow blow; /* look_blow_collect fills it, after look_scene_collect */
    Vec4 hat;      /* its apex from the origin; w: its radius, 0 without one */
    Vec3 hat_up;
    Wetness wetness;         /* the sim's */
    Vec4 swimmer; /* how far she lies in water, 0..1; wet up to that height; how wet; gone, 0..1 */
    Vec4 cracks[CRACKS_MAX]; /* x, y; so far they reach, metres, 0: none; a number of its own */
    uint64_t tricks_off;     /* LOOK_ bits */
    bool has_lens;           /* depth of field (glr_lens.h) */
    bool has_motion_blur;    /* glr_motion.h */
    Quality quality; /* how much work each group of effects may do: read it, never the clock */
    const struct Leaves *leaves; /* the scene's, after leaves_show; NULL: none */
} LookScene;

MUST_CHECK bool look_scene_init(LookScene *look);
void look_scene_shutdown(LookScene *look);

typedef struct LookFrom {
    const struct Sim *sim;
    const Orbit *orbit;
    const Eye *eye;
    NightMode night;
    float alpha, aspect;
    void (*dress)(LookSet *set); /* the SceneDef's; NULL: no set */
} LookFrom;
void look_scene_collect(LookScene *look, const LookFrom *from);
#endif
