/* sim: the composition root of the simulation. One Sim owns the state of every
 * system, and sim_step calls the systems in one fixed, explicit order: that
 * list is the record of which system reads which. A system never sees the Sim;
 * sim.c hands each one only what it reads, as const. The sim knows no view and
 * no camera, so sim_hash is the same in both views and at every zoom.
 *
 * The step order has numbered slots, and every list carries one comment line per
 * slot: the includes, SimConfig and Sim here; init, shutdown, step and hash
 * in sim.c. A new system puts its line under its slot's comment in each list, so
 * two branches that fill different slots merge without touching each other and
 * in the right order. The comments stay, also when a slot is filled. */
#ifndef SIM_H
#define SIM_H
#include <stdbool.h>
#include <stdint.h>

#include "bandits.h"
#include "input.h"
#include "must_check.h"
/*  0 terrain */
#include "biomes.h"
#include "fall_flow.h"
#include "fall_force.h"
#include "fall_rock.h"
#include "river_pool.h"
#include "terrain.h"
#include "terrain_island.h"
#include "waterfall.h"
/*  1 clock and calendar */
#include "clock.h"
/*  2 sky */
#include "sky_light.h"
#include "stars.h"
/*  3 atmosphere, clouds */
#include "atmosphere.h"
#include "storm.h"
/*  4 wind field */
#include "wind.h"
/*  5 agents decide */
#include "boat_aboard.h"
#include "deer.h"
#include "fowl.h"
#include "hero.h"
#include "horse.h"
#include "horse_tracks.h"
#include "ride.h"
#include "sim_rain_call.h"
#include "villagers.h"
/*  6 bodies */
#include "bodies.h"
#include "colliders.h"
#include "stones.h"
#include "world.h"
/*  7 hero body */
#include "archery.h"
#include "blade_edge.h"
#include "duel.h"
#include "exchange.h"
#include "fight_world.h"
#include "hero_bow.h"
#include "hero_cloth.h"
#include "hero_gait.h"
#include "hero_kneel.h"
#include "hero_seiza.h"
#include "hero_shy.h"
#include "hero_sit.h"
#include "hero_swim.h"
#include "hero_sword.h"
#include "flash_step.h"
#include "hero_sword_learn.h"
#include "whet_pose.h"
#include "whetstone.h"
/*  8 vegetation */
#include "bamboo.h"
#include "grass.h"
#include "ground.h"
#include "trees.h"
/*  9 precipitation */
#include "rain.h"
#include "wetness.h"
/* 10 water */
#include "knocker_hand.h"
#include "koi.h"
#include "koi_catch.h"
#include "puddles.h"
#include "river_lantern.h"
#include "water_knocker.h"
/* 11 ground */
#include "bamboo_snow.h"
#include "snow.h"
#include "snow_roofs.h"
#include "snow_trees.h"
/* 12 fire */
#include "banner_fire.h"
#include "fire.h"
#include "fireworks.h"
#include "grass_fire.h"
#include "fire_brands.h"
#include "roof_fire.h"
#include "thrown_water.h"
/* 13 objects */
#include "arrows.h"
#include "house.h"
#include "rope_bridge.h"
#include "shock.h"
#include "skim.h"
#include "thrown_katana.h"
#include "village.h"
#include "village_ways.h"
#include "temple_bell.h"
#include "jars.h"
#include "screens.h"
#include "wood.h"
/* 14 particles */
#include "clippings.h"
#include "fireflies.h"
/* 15 light sources */
#include "lamp_orders.h"

#define SIM_NO_HERO (-1)
/* the stand-in ground: 127 m square, flat until a scene shapes it */
#define SIM_TERRAIN_POSTS_X 128
#define SIM_TERRAIN_POSTS_Y 128

typedef enum {
    SIM_GROUND_LEVEL, /* the stand-in: ready at once, for tests and small scenes */
    SIM_GROUND_ISLAND /* the island of the seed: most of a second to make */
} SimGround;

/* What the sim is started with. A setting a system needs is one more field here. */
typedef struct { /* she sets one on the river: sim_lantern.h */
    bool is_on;  /* from the key until she has got up again */
    bool has_lit, has_let_go;
    int32_t lantern; /* its number, or -1 */
    float time_s;    /* since she kneels, or since she let go of it */
} LanternHand;

typedef struct {
    uint32_t seed; /* the one seed all randomness in the sim derives from */
    /*  0 terrain */
    SimGround ground;
    /*  1 clock and calendar */
    /*  2 sky */
    /*  3 atmosphere, clouds */
    int32_t rain_pct; /* how often it rains, 100 as in Kyoto; 0 also keeps the sky open */
    /*  4 wind field */
    /*  5 agents decide */
    /*  6 bodies */
    /*  7 hero body */
    /*  8 vegetation */
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
} SimConfig;

/* A Sim owns memory (the terrain's posts): never copy one. No system holds a pointer to another but
 * to the ground grid, by those that keep fields on it; sim_step hands each what it reads. */
typedef struct Sim {
    uint32_t seed;
    /*  0 terrain */
    Terrain terrain;     /* owned: allocated by sim_init, freed by sim_shutdown */
    Biomes biomes;       /* the map of it; empty on level ground, which is all meadow */
    Waterfall waterfall; /* cut into it; is_there is false where there is none */
    FallRock fall_rock;
    FallFlow fall_flow;
    RiverPool river_pool; /* where she can swim in a river; follows from the land */
    RiverPool bridge_pool; /* the same under the rope bridge */
    /*  1 clock and calendar */
    SimClock clock;
    /*  2 sky */
    SkyLight sky; /* of the clock's present moment, under the clouds of the atmosphere */
    Stars stars;  /* fixed by the seed; the clock turns them */
    /*  3 atmosphere, clouds */
    Atmosphere atmosphere;
    Storm storm; /* its lightning */
    RainCall rain_call; /* hers */
    /*  4 wind field */
    WindField wind;
    /*  5 agents decide */
    int32_t hero_entity; /* index in world.ents of the body the input drives, or SIM_NO_HERO */
    Hero hero;           /* what moves that body */
    DeerHerd deer;       /* none until a scene settles them */
    Fowls fowls;         /* the birds one sees; the same */
    Horse horse;         /* none until a scene settles it */
    HorseTracks tracks;  /* of its hooves */
    Ride ride;           /* she on it; zeroed: on her feet */
    Boat boat;           /* none until a scene lays it at the lake: sim_boat.h */
    Aboard aboard;       /* she in it */
    HeroShy shy;         /* of heat and rain */
    Villagers villagers; /* none until a scene adds some: sim_add_villager */
    /*  6 bodies */
    Colliders colliders; /* the solid things that do not move, added by whoever owns them */
    World world;
    Bodies bodies;    /* the one pool: all that moves meets in it */
    BodyId hero_body; /* the hero as the other bodies feel her: carried along */
    Stones stones;
    /*  7 hero body */
    HeroGait gait;          /* her joints; follows the hero entity, zeroed without one */
    HeroSword sword;        /* the same */
    SwordLessons *lessons;  /* owned; NULL: she knows the moves of the tables */
    HeroWalk *walk, *folk_walk; /* owned, hers and the villagers'; NULL: by formulas */
    HeroCloth outfit;       /* her hair and clothes; the same */
    HeroBow bow;            /* the same */
    Archery archery;        /* her longbow; zeroed: she has none */
    FlashStep flash;
    HeroSit sit;            /* zeroed: she is on her feet */
    HeroKneel kneel;        /* zeroed: the same */
    KneelWish kneel_wish;   /* of the keys, in this step */
    HeroSwim swim;          /* the water she is in, and she in it */
    BladeEdge edge;         /* of her sword */
    Whetstone whetstone;    /* while it runs she kneels at it and the keys are its own */
    WhetPose whet_pose;
    HeroSeiza seiza;        /* on her way down to that, and up again */
    bool hero_has_hat;      /* for the 3D view alone */
    float hero_gone;        /* the same, 0..1: so far the glare has taken her */
    Duel duel;              /* while it runs it moves her, her sword and the bandits; keys do not */
    Exchange exchange;      /* the same, against one man */
    FightWorld fight_world; /* what the ground, the grass and the water make of her power */
    Bandits bandits; /* the same: whoever directs them sets them, nothing in the sim reads them */
    /*  8 vegetation */
    GroundGrid ground; /* the 0.25 m grid; ahead of the first system that keeps its fields on it */
    Bamboo bamboo;     /* its colliders are in `colliders`; none where there is no map */
    Grass grass;       /* bare until a scene sows it; a layer of the grid, for its trails */
    Trees trees;       /* none until a scene plants them */
    /*  9 precipitation */
    Rain rain; /* the drops round her; a scene adds what keeps them off (rain_add_cover) */
    Wetness wetness; /* that it leaves on her and on things; for the picture alone */
    /* 10 water */
    Puddles puddles;      /* what of it lies on the ground, by the cells of the ground grid */
    Koi koi;              /* none until a scene has a pond for them (koi_live_in) */
    KoiCatch koi_catch;   /* her hand and they */
    WaterKnocker knocker; /* none until a scene sets one up (water_knocker_set_up) */
    KnockerHand knocker_hand;
    RiverLanterns lanterns;
    LanternHand lantern_hand;
    /* 11 ground */
    Snow snow; /* what falls and lies, and her prints in it */
    BambooSnow bamboo_snow;
    SnowTrees snow_trees; /* these three: sim_snow.h */
    SnowRoofs snow_roofs;
    SnowAir snow_air;
    /* 12 fire */
    Fires fires; /* in the open; none until a scene lights one (fires_add) */
    GrassFire grass_fire; /* that has got away from one: sim_light_grass */
    BannerFires banner_fires; /* and what it has set on fire of the village's banners */
    RoofFires roof_fires;     /* and houses */
    FireBrands fire_brands;   /* that fly from these to others */
    uint8_t walls_open[VILLAGE_BUILDINGS_MAX][WALL_COUNT]; /* as RoofFire.bays_open: not solid */
    ThrownWater thrown_water; /* on them, out of the pails of the villagers */
    Fireworks fireworks;      /* no battery until a scene lays it: sim_fireworks_lay */
    /* 13 objects */
    ThrownKatana thrown;
    Arrows arrows; /* that she has shot */
    RopeBridge bridge; /* none until sim_rope_bridge_lay */
    BridgeWalk bridge_walk;
    Dwelling house; /* one she can go into; none until a scene builds it */
    Shock shock;     /* of a blade that was stopped */
    VillageWays ways; /* of the village: how its people get about in it */
    TempleBell bell;  /* none until a scene peoples its village: sim_bell.h */
    BellRinger bell_hers, bell_his; /* she at its rope; and the villager of the last night */
    float bell_rests_s;             /* until he strikes again */
    Skim skim;       /* the flat stone she skips over the water */
    Village village; /* none until a scene lays one out; its solid things are in `colliders` */
    Wood wood;       /* what her blade has made of its wooden things */
    Jars jars;       /* of clay, and what ran out of them */
    Screens screens; /* its paper doors that something went through */
    /* 14 particles */
    Clippings clippings; /* of the grass */
    Fireflies fireflies;
    /* 15 light sources */
    LampOrders lamp_orders; /* who lit a lamp or put it out; the rest keep their hours */
} Sim;

/* The ground of the config and no bodies at step 0. All memory the sim ever uses is obtained here;
 * after a false return the Sim is zeroed and nothing is held. */
MUST_CHECK bool sim_init(Sim *sim, const SimConfig *config);
/* sim_init on level ground of another size (a small one keeps a test fast); false for a size that
 * terrain_init refuses */
MUST_CHECK bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x,
                                      int32_t posts_y);
void sim_shutdown(Sim *sim); /* safe after a failed sim_init and when called twice */
/* From now on she walks and moves the sword as in the recorded clips, if they are there. Only the
 * game asks for it: tests go by the tables, whatever lies on the disk. */
void sim_learn_moves(Sim *sim);
void sim_set_hero(Sim *sim, int32_t entity); /* an index that is no entity means no hero */
/* She sits there on her heels, at once, and stays: keys move her no more. */
void sim_seat_hero(Sim *sim, Vec3 at, float heading_rad);
/* At a shore she goes to its edge and kneels down to sharpen her sword; false: no water near. */
bool sim_kneel(Sim *sim);
/* at her who sits, from that side of the way she faces (to the left above 0); she will catch it */
void sim_throw_katana(Sim *sim, float from_rad, float speed_mps, float flight_s);
/* three men come at her from `way`; she stands at `place`. It runs by itself. */
void sim_begin_duel(Sim *sim, uint32_t seed, Vec2 place, Vec2 way);
/* their blades meet over `place`, she looks along way_rad; without its clips nothing begins */
void sim_begin_exchange(Sim *sim, Vec2 place, float way_rad);
void sim_set_hero_pace(Sim *sim, HeroPace pace); /* HERO_WALK_MPS and so on until then */
void sim_place_hero(Sim *sim, Vec2 at_m); /* onto the ground there, at rest; no hero: nothing */
/* False when there are enough of them. His path stays borrowed: of sim->biomes, or for ever. */
bool sim_add_villager(Sim *sim, const VillagerSpawn *spawn);
/* somebody for each house, so many at the most; when all that is solid is there */
void sim_people_village(Sim *sim, int32_t most);
void sim_step(Sim *sim, const Input *in); /* one fixed step of SIM_DT_S */
/* clock_set_calendar, and the weather and the light of that moment with it */
void sim_set_calendar(Sim *sim, int32_t day_of_year, double day_s);
void sim_set_rain_pct(Sim *sim, int32_t rain_pct); /* as in SimConfig, from now on */
/* holds the weather, there at once with its light and wind: for the setup of a scene that needs a
 * certain sky. atmosphere_hold goes there slowly */
void sim_hold_weather(Sim *sim, Regime regime);
void sim_hold_rain(Sim *sim, float rate_mm_h); /* the same with so much rain; 0: a clear sky */
/* it snows so much, as water, and snow lies already; 0: it only lies, under a clear sky */
void sim_hold_snow(Sim *sim, float rate_mm_h, float temp_c);

uint32_t sim_hash(const Sim *sim); /* over all sim state; never depends on the view or the camera */
uint32_t sim_seed(const Sim *sim);
uint32_t sim_step_count(const Sim *sim);
double sim_time_s(const Sim *sim);         /* simulated real seconds since sim_init */
const SimClock *sim_clock(const Sim *sim); /* for the calendar: time of day, day, season, year */
const SkyLight *sim_sky(const Sim *sim);
const Atmosphere *sim_atmosphere(const Sim *sim);
HeroMotion sim_hero_motion(const Sim *sim); /* zeroed without a hero */
static inline FallWater sim_fall_water(const Sim *sim) {
    return (FallWater){ &sim->waterfall, &sim->fall_flow, &sim->terrain };
}
static inline MappedLand sim_land(const Sim *sim) {
    return (MappedLand){ &sim->terrain, &sim->biomes };
}
#endif
