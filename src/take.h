/* take: a film of one shot that the game plays by itself, from a small text file of cues
 * (assets/takes/NAME.take, `--take NAME`): where she walks, where she looks, which lamps are lit or
 * put out, where the camera stands. She is moved by her keys alone, so her steps are the game's.
 * The same take gives the same pictures.
 *
 * One order a line, # begins a remark. Places are metres east and north (and up) from the first
 * place of the scene; seconds count from the first picture. WHEN is a second, or by:M, the moment
 * she comes within M metres of the place the line names.
 *   scene NAME      picture WIDTH HEIGHT      seed N       time DAY HOUR     the clock stands there
 *   place NAME X Y   on the island: all places count from there
 *   weather          the sky of that seed, day and hour, with its mist; instead of rain
 *   snow MM DEGREES  it lies, and so much falls; instead of rain
 *   mist DEGREES     calm air so far above its dew point: 0 thick mist, 2.5 clear; with rain too
 *   rain MM         wind EAST NORTH           length S     lead S            so long it runs unseen
 *   lens DEGREES                              from top to bottom; 18 as in the game
 *   bareheaded       she has left her hat at home
 *   dry              no sea, river or drops are heard: water that is not in the picture
 *   sharp                                     no depth of field and no motion blur
 *   clear                                     no leaves and petals float on the water
 *   through                                   she is seen through what hides her, as in the game
 *   start X Y       pace MPS                  for the ways after it; above a walk she holds the
 *                                             run key: a harder stroke in the water
 *   go X Y          she walks through there   stop X Y S   she slows, stands so long and goes on
 *   light WHEN X Y                            out WHEN X Y
 *   burn WHEN X Y                             the grass there catches fire, or
 *                                             the thatch over it
 *   pour WHEN MM     rain begins, and within some seconds so much of it falls
 *   fill WHEN S      within S seconds the snow fills all her prints, for the loop
 *   gone WHEN S      within S seconds the glare of the sun takes her: a dark shape, then nothing
 *   gust WHEN M      a gust sets out M metres upwind of her
 *   petal WHEN S     one petal falls towards the lens and within S seconds fills the picture
 *   key WHEN NAME S X Y                       she aims there, the key is held S
 *   without SECOND NAME,...  from then on the picture is without these layers and effects (the names
 *                            of --look-off); `none`: it has them all
 *   hour SECOND HOUR          the clock leaps there and stands again: noon to night in one picture
 *   strike WHEN X Y                           lightning, to the highest thing near there
 *   glow WHEN X Y                             lightning that stays inside the clouds over there;
 *                                             none of either comes in a take unless it is ordered
 *   shell WHEN FORM HEIGHT ASIDE              a firework goes up from the battery at the lake: FORM
 *                                             0 chrysanthemum 1 peony 2 willow 3 ring 4 change
 *                                             (fireworks.h); it bursts some 3.4 s later
 *   look WHEN X Y Z                           ahead WHEN
 *   eye SECOND X Y Z  X Y Z                   the camera, and the point it looks at; it goes softly
 *                                             from one eye to the next and rests before and after
 *   beside                                  the eyes and what they look at count from her and go
 *                                             along with her, over the ground where she is
 *   focus SECOND METRES                       so far from the camera all is sharp; it goes softly
 *                                             from one to the next. Without it she is sharp
 *   zoom SECOND DEGREES                       instead of lens: it goes softly too */
#ifndef TAKE_H
#define TAKE_H
#include <stdbool.h>
#include <stdint.h>

#include "input.h"
#include "must_check.h"
#include "scene.h"

#define TAKE_WAYS_MAX 32
#define TAKE_CUES_MAX 96
#define TAKE_EYES_MAX 16
#define TAKE_SETTINGS_MAX 16
#define TAKE_NAME_CHARS 24

typedef struct { /* a piece of her way */
    Vec2 to_m;
    float pace_mps;
    float stands_s; /* above 0 she comes to rest there */
} TakeWay;

typedef enum {
    TAKE_LIGHT,
    TAKE_OUT,
    TAKE_LOOK,
    TAKE_BURN,
    TAKE_AHEAD,
    TAKE_STRIKE,
    TAKE_GLOW,
    TAKE_FILL,
    TAKE_GONE,
    TAKE_HOUR,
    TAKE_GUST,
    TAKE_PETAL,
    TAKE_POUR,
    TAKE_SHELL,
    TAKE_WITHOUT,
    TAKE_KEY
} TakeDo;

typedef struct {
    TakeDo what;
    bool by_distance; /* `when` is metres between her and the place, not a second */
    float when;
    Vec3 at_m;
    uint64_t tricks_off; /* TAKE_WITHOUT */
    Action key; /* TAKE_KEY: held so long */
    float held_s;
} TakeCue;

typedef struct {
    float at_s;
    Vec3 eye_m, to_m;
} TakeEye;

typedef struct { /* a number of the camera, and when it has it */
    float at_s, is;
} TakeSetting;

typedef struct {
    char scene[TAKE_NAME_CHARS];
    int32_t picture_w, picture_h, seed, day;
    float hour, rain_mm_h, lead_s, length_s, lens_deg;
    Vec2 wind_mps, start_m, off_place_m;
    bool has_place, has_snow, has_own_weather, is_dry, is_bareheaded, is_sharp, is_clear, shows_through, has_mist, goes_beside;
    PlaceKind place;
    float snow_mm_h, snow_c, over_dew_c;
    TakeWay ways[TAKE_WAYS_MAX];
    TakeCue cues[TAKE_CUES_MAX];
    TakeEye eyes[TAKE_EYES_MAX];
    TakeSetting focus_m[TAKE_SETTINGS_MAX], zoom_deg[TAKE_SETTINGS_MAX];
    int32_t way_count, cue_count, eye_count, focus_count, zoom_count;
} Take;

typedef struct { /* so high, and how fast it changes, 1/s */
    float at, rate;
} HeightGlide;

typedef struct { /* zeroed: before take_begin */
    Vec2 from_m;     /* the scene's first place: all of the take counts from there */
    int32_t way;     /* the one she is on; way_count: she has arrived */
    float stood_s;   /* at its end */
    bool done[TAKE_CUES_MAX];
    float fills_m, fills_s; /* so much snow comes into her prints each second, so long */
    float goes_s;           /* above 0: she vanishes in so many seconds */
    uint64_t tricks_off;    /* left out of the picture now */
    float petal_from_s, petal_s; /* it falls towards the lens so long; 0: none does */
    HeightGlide ground_m; /* under her, for a camera beside her */
    bool looks;      /* at the place of a cue */
    Vec3 looks_at_m; /* metres in the world */
} TakeRun;

/* On failure says why on stderr. */
MUST_CHECK bool take_load(Take *take, const char *name);
/* One line of a take; an empty one or a remark is fine too. */
MUST_CHECK bool take_parse_line(Take *take, const char *line);

/* She stands at the start, turned to her way, under the held sky. Before the first take_step. */
void take_begin(const Take *take, TakeRun *run, Scene *scene);
/* it has a way for her, holds a key or orders lightning; else the scene's own script may lead her */
bool take_leads_her(const Take *take);
/* the damp air that the take holds; after scene_step, which works out the air of the hour */
void take_hold_air(const Take *take, Atmosphere *air);
/* what happens in the step that ends at_s after the first picture (below 0 in the lead), and the
 * keys she is moved by in it, for scene_step */
void take_step(const Take *take, TakeRun *run, Scene *scene, float at_s, Input *out_in);
#endif
