// shared by every program of the 3D picture. Places are metres from Frame.origin, z up.
layout(std140) uniform Frame {
    mat4 to_screen;
    mat4 to_shadow[2];  // near her, and far
    vec4 eye, right, up, fwd;
    // eye.w: how far off is what the picture is of (LookScene.about): signs have their size by it
    vec4 origin;        // w: height of the sea from there
    vec4 her;           // her feet; w: 1 when she is there
    vec4 to_light;      // w: how strong the shadows are
    vec4 direct;        // w: 1 day, 0 night
    vec4 sky;           // w: the least share of light that ground and grass get in a readable night
    vec4 horizon, zenith, glow_rgb; // horizon.w: how bright the land is at this hour against a clear noon, 0.18 .. 1
    vec4 to_sun;
    vec4 awake;         // the awake grass: its south-west corner from the origin, its size, metres
    vec4 map;           // the same for the whole land
    vec4 wind;          // node 0 from the origin; the mean wind
    vec4 screen;        // width, height, pixels per metre at 1 m, seconds
    vec4 spheres[LOOK_SPHERES];
    ivec4 counts;       // spheres, bits of the tricks that are off, 0 to 31 and 32 to 63, 1 where people keep the ground
    vec4 gusts;         // the way the wind blows; bin 0 along it, from the origin; bins to a metre
    vec4 over_mean[LOOK_GUST_BINS / 4]; // the wind on lines across that way, against its mean
    vec4 wave;          // of the wind in the grass: how far along in the air the origin is, metres; how far from her any sphere darkens the ground; lean, rad
    vec4 pond;          // its middle from the origin, half its size; 0: none
    vec4 lit_rgb;       // ground and grass in the light; w: 1 day, 0 night
    vec4 shade_rgb;     // and out of it; w: 1 when the lamps are lit
    vec4 eyes[2];       // the middle of hers, left and right; w: 0 closed .. 1 open, above that: open, and lit so much brighter
    vec4 air;           // how far the wind has carried what floats in it, modulo 8 LOOK_SEED_BOX_M; z: how misty it is, 0..1; w: how dark a blow has made the world
    vec4 fresh;         // the level of rivers and ponds of the land beside her, from the origin; y: 1 if there is any; z: the level of the pond; w: her blade, 0 dull and grey .. 1 a clear mirror
    vec4 flood;         // x: the height of the still water that mirrors; from the origin; y: 1 with puddles; z: 1 when anything is wet; w: so high up she is wet from the rain, from the origin
    vec4 fly_light;     // of uFlyLight: its corner from the origin, 1 / its size, 1 when there is a light
    vec4 clouds;        // where the origin is on the map of the clouds, metres; z: the share of the land under them; w: so far round her they have parted, 0: they have not
    vec4 hat, hat_up;   // the apex of her hat from the origin, its radius or 0; its axis, how deep it is
    vec4 cracks[3];     // in the ground: their middle from the origin; how far they reach, metres, 0: none; a number of their own
    vec4 quality;       // quality[QUALITY_BLUR] and so on, 0..1: how much work an effect of that group may do (quality.h)
    vec4 snow_lies;     // how deep, metres, by the sun a place has: none, half, that of level ground, half as much again; 0: no snow
    vec4 snow;          // mm/h that fall; how wet the flakes are; how much is blown into drifts; how much lies on her, 0..1
    vec4 shelter;       // of uShelter: its corner from the origin, 1 / its size, 0: nothing stands anywhere
    vec4 sky_box;       // of uSkyShade: its corner from the origin, 1 / its side; the height it counts from
    vec4 on_rings;      // where the origin is on uWaves; z: 1 when there are any; w: half as wide as calm water shows the moon, as a slope
    vec4 swimmer;       // how far she lies in water, 0..1; her clothes are wet up to there, from the origin; how wet; w: so far the glare has taken her, 0..1
    vec4 dims;          // the hour's colour in what is dim; w: how strong all colours are
    vec4 brights;       // and in what is bright; w: how much darker (over 0) the dim is to an eye that comes out of the light, powers of 2
    vec4 moon;          // where in the picture calm water shows it: slopes to the right and up; the middle of the field of uWaves, from the origin
    vec4 yards;         // of uYards (yards.glsl): its corner from the origin, 1 / its side, 0: no village
    vec4 flash_from;    // where her last flash step began, on the ground, from the origin; w: its light, 1 .. 0
    vec4 flash_to;      // and ended; w: seconds since then
    vec4 wetness;       // by the rain, 0..1: her cloth; her hat and steel; in the open: cloth, wood and thatch; steel, stone and tile
    vec4 strike;        // lightning: where it comes out of the clouds, from the origin; w: how much they shine there, 0..1
    mat4 to_last;       // to the screen as it was in the picture before
    vec4 horse;         // the middle of its trunk over the ground, from the origin; w: 0..1, how far the grass before its legs gives way
    vec4 burns;         // x: 1 when fire has blackened some of the ground near her; y: how much of the light comes from fireworks, 0..1; z: how strong the shadows are drawn: to_light.w, but when time is short faint ones are left out
};
vec3 of_fireworks() { return lit_rgb.rgb / max(max(lit_rgb.r, lit_rgb.g), max(lit_rgb.b, 1e-3)); } // their colour just now
float by_bolt() { return smoothstep(0.35, 1.0, strike.w); } // 0..1: a bolt is the light, not only a glow in the clouds
uniform sampler2D uClouds;  // look_clouds.h
layout(std140) uniform Bones { vec4 bones[2 * 4 * (FORMS_MAX + 1)]; }; // FormBones in hero_form.h: for each part x, y, z and where from, twice
vec3 turned(vec3 v, uint part, float share) {
    if (part > uint(FORMS_MAX)) return v; // the bandits
    int i = int(part) * 8;
    return mix(bones[i].xyz * v.x + bones[i + 1].xyz * v.y + bones[i + 2].xyz * v.z,
               bones[i + 4].xyz * v.x + bones[i + 5].xyz * v.y + bones[i + 6].xyz * v.z, share);
}
vec3 carried(vec3 p, uint part, float share) {
    if (part > uint(FORMS_MAX)) return p;
    int i = int(part) * 8;
    return turned(p, part, share) + mix(bones[i + 3].xyz, bones[i + 7].xyz, share);
}
uniform sampler2DArray uGlyphs;
uniform sampler2D uHeight;
uniform usampler2D uGround; // a GroundMaterial for each metre
uniform sampler2D uWater;   // look_land.h
uniform sampler2D uGrain;   // look_grain.h
uniform sampler2D uTuftMap, uTuftNear, uLean, uWind, uRainOnLand;
uniform sampler2D uFlyLight; // of the fireflies, by the ground under them
uniform sampler2D uRough;   // its r
uniform sampler2DShadow uShadowNear, uShadowFar;
uniform sampler2D uNearDeep, uFarDeep; // the same maps, to be read
uniform sampler2D uSkyShade; // sky_shade.glsl

const int FILL = 0, LETTERS = 1, LIGHTS = 2, GRASS = 3, SHADOW = 4, CONTACT = 5, RIM = 6, GLOW = 7;
const int OUTLINE = 8, SEEDS = 9, BLOW = 10, TOE = 11, CLOUDS = 12, AIR = 13, TREES = 14, SKY = 15, RAYS = 17, RINGS = 18, GRADE = 21, SKYSHADE = 22, SOFT = 26, BOUNCE = 36, SKYLIGHT = 37; // as in look_tricks.h
bool has(int trick) { return ((trick < 32 ? counts.y : counts.z) & (1 << (trick & 31))) == 0; }

uint hash_u(uint x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
uint hash_at(ivec2 cell, uint salt) {
    return hash_u(uint(cell.x) * 0x9e3779b1u ^ hash_u(uint(cell.y) * 0x85ebca77u ^ salt));
}
float unit(uint bits) { return float(bits >> 8) * (1.0 / 16777216.0); }
float chance(uint bits, uint from) { return (float(bits >> from & 255u) + 0.5) / 256.0; } // four in one hash; never 0: no grass where none grows
// One of four signs (code - 32) kept in one number. A table asked at a place of its own by every pixel is slow:
// the low layer of the meadow took 0.6 ms longer with tables.
#define FOUR(a, b, c, d) uint((a) | (b) << 8 | (c) << 16 | (d) << 24)
float one_of(uint four, uint pick) { return float(four >> 8u * (pick & 3u) & 255u); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
// the low sun would make earth, stone and foam one orange surface
vec3 less_orange(vec3 light) { return mix(vec3(luminance(light)), light, mix(1.0, 0.55, lit_rgb.w)); }

float height_at(vec2 xy) {
    vec2 at = xy + origin.xy, size = vec2(textureSize(uHeight, 0));
    return texture(uHeight, (clamp(at, vec2(0.0), size - 1.0) + 0.5) / size).r - origin.z;
}
// the fresh water over a place: how deep, metres (below 0: the ground is higher); its way, m/s; 1 in a brook
vec4 water_at(vec2 xy) {
    vec2 size = vec2(textureSize(uWater, 0));
    return texture(uWater, (clamp(xy + origin.xy, vec2(0.0), size - 1.0) + 0.5) / size) * vec4(LOOK_DEEP_M, LOOK_FAST_MPS, LOOK_FAST_MPS, 1.0);
}
const float STILL_MPS = 0.10; // slower than any river: the pond
// below the level of the fresh water of the land: hidden by it
bool is_under_water(vec3 pos) { return pond.z <= 0.0 && fresh.y > 0.0 && pos.z < fresh.x && water_at(pos.xy).x > 0.0; }
// The sun on water, 0..1: a place shows it when the slope of its wave is the one that throws it into the eye.
// The slopes of wind waves are spread like a bell (Cox and Munk). way: from the eye; rough: how wide the bell is
float sun_share(vec3 way, float rough) {
    vec3 half_ = normalize(to_sun.xyz - way);
    vec2 slope = half_.xy / half_.z;
    return exp(-dot(slope, slope) / rough) * smoothstep(-0.01, 0.05, to_sun.z) * direct.w;
}
vec3 sun_on_water() { return mix(vec3(1.25, 0.82, 0.38), vec3(1.05, 1.0, 0.85), smoothstep(0.10, 0.70, to_sun.z)); } // a low one is gold
// which signs of moving water light up in it; own: a number of the sign
float sun_spark(float share, float own, float ripple) {
    float beat = 0.5 + 0.5 * sin(screen.w * (1.3 + 1.2 * own) + 44.0 * own);
    return smoothstep(0.98 - 0.62 * share, 1.12 - 0.62 * share, 0.62 * ripple + 0.38 * beat);
}
vec3 normal_at(vec2 xy, float step_m) {
    float dx = height_at(xy + vec2(step_m, 0.0)) - height_at(xy - vec2(step_m, 0.0));
    float dy = height_at(xy + vec2(0.0, step_m)) - height_at(xy - vec2(0.0, step_m));
    return normalize(vec3(-dx, -dy, 2.0 * step_m));
}

// what to take from a place's z in the picture so that it counts as `by_m` nearer to the eye
float nearer_z(float by_m, float w) { return 2.0 * ORBIT_NEAR_M * by_m / max(w, ORBIT_NEAR_M); }

const float SKY_LEAST = 0.06;
// 0..1: she has swept away the clouds over this place (sim_rain_call.h); the rim is as frayed as they are
float parted(vec2 xy) {
    if (clouds.w <= 0.0) return 0.0;
    float frays = 0.65 + 0.7 * textureLod(uClouds, (xy + clouds.xy) / CLOUD_ROUND_M, 0.0).r;
    return smoothstep(1.0, 0.7, distance(xy, her.xy) * frays / clouds.w);
}
// what the clouds leave of the light of sun or moon: 1 between their shadows
float cloud_light(vec2 xy) {
    if (!has(CLOUDS) || clouds.z <= 0.0 || strike.w > 0.05) return 1.0; // a bolt shines from below them
    float share = clouds.z * (1.0 - parted(xy + to_light.xy * CLOUD_BASE_M / max(to_light.z, CLOUD_LOWEST_THROW)));
    float level = mix(-CLOUD_SOFT, 1.0 + CLOUD_SOFT, share), here = textureLod(uClouds, (xy + clouds.xy) / CLOUD_ROUND_M, 0.0).r;
    return 1.0 - CLOUD_SHADE * (1.0 - smoothstep(level - CLOUD_SOFT, level + CLOUD_SOFT, here));
}
float lit_at(vec3 pos, vec3 normal, bool is_soft); // sun_shadow.glsl
float lit_at(vec3 pos, vec3 normal);
// the sky that feet and stones hide from a place on the ground
float contact_at(vec3 pos, vec3 normal) {
    if (!has(CONTACT) || distance(pos.xy, her.xy) > wave.y) return 1.0;
    float open = 1.0;
    for (int i = 0; i < counts.x; i++) {
        vec3 way = spheres[i].xyz - pos;
        float far2 = dot(way, way), r2 = spheres[i].w * spheres[i].w;
        float rise = clamp(dot(normal, way) / sqrt(far2 + 1e-5) + 0.25, 0.0, 1.0);
        open *= 1.0 - rise * clamp(r2 / far2, 0.0, 1.0);
    }
    return open;
}
// How much of the light of the sky comes down between houses, eaves and trees; 1 in the open. Never for the sun or a lamp.
float sky_open(vec3 pos) {
    vec2 uv = (pos.xy - sky_box.xy) * sky_box.z, edge = min(uv, 1.0 - uv);
    float inside = smoothstep(0.03, 0.15, min(edge.x, edge.y)); // it ends before the picture does, from far away
    if (inside <= 0.0 || !has(SKYSHADE)) return 1.0;
    vec4 there = textureLod(uSkyShade, uv, 0.0);
    float over = pos.z - sky_box.w, open = mix(there.x, there.y, clamp((over - there.w) / 1.5, 0.0, 1.0));
    open = mix(open, 1.0, smoothstep(-0.5, -0.1, over - there.z)); // it lies on top itself
    return mix(1.0, mix(SKY_LEAST, 1.0, open), inside);
}
vec3 before_wall(vec3 normal) { return normal * 0.3 * smoothstep(0.7, 0.3, normal.z); } // a wall is asked for a little before it, a roof where it is
vec3 light_on(vec3 pos, vec3 normal, float open) {
    float facing = max(dot(normal, to_light.xyz), 0.0);
    float lit = facing > 0.0 ? lit_at(pos, normal) : 0.0;
    float above = 0.5 + 0.5 * normal.z;
    return direct.rgb * facing * lit + sky.rgb * open * mix(0.35, 1.0, above);
}

vec3 lamp_light(vec3 pos, vec3 normal); // lamps.glsl
vec3 lamp_through(vec3 pos);
// seen.glsl; one a line, for Mesa takes no list of them
vec3 flat_sky();
vec3 bounced(vec3 pos);
vec3 sky_as_flat(vec3 normal, float from_sky);
// 1 on the shore of the pond, less in the water
float pond_at(vec2 xy) {
    if (pond.z <= 0.0) return 9.0;
    vec2 at = (xy - pond.xy) / pond.zw;
    float turn = atan(at.y, at.x);
    return length(at) + 0.07 * sin(3.0 * turn + 1.0) + 0.04 * sin(5.0 * turn);
}
// In still water one sees what an eye below it would see: the same picture is drawn a second time
// from there, and the land has a hole where the pond or a puddle is.
bool is_canal() { return pond.z > 20.0; } // so long that one looks along it and not down on it
const float WATER_M = 0.05; // so deep under the land the pond lies
const float PUDDLE_MM = 4.0; // less than this is wet ground
uniform float uMirror;      // 1: this is that second picture
float water_z() { return flood.x; }
vec3 mirrored(vec3 pos) {
    if (uMirror > 0.0) {
        float z = water_z();
        pos.z = 2.0 * z - pos.z;
        pos.xy += right.xy * (0.018 * sin(pos.z * 17.0 + screen.w * 1.7) + 0.012 * sin(pos.z * 41.0 - screen.w * 3.1));
    }
    return pos;
}
// Where a mirrored place comes in the picture. In fresh water of the land it lies in the surface, not deep under it: so
// it is in front of the bed, and the water need not write a depth of its own (that took a tenth of the whole picture's
// time: the card then leaves out hidden ground much later). A little of the true depth is left, for bodies hide each other.
// A puddle is a hole in the land with its water far behind: there the true depth is right.
vec4 laid_in_water(vec3 image) { // image: mirrored already
    vec4 at = to_screen * vec4(image, 1.0);
    if (uMirror > 0.0 && pond.z <= 0.0 && fresh.y > 0.0) {
        vec3 way = image - eye.xyz;
        vec4 surface = to_screen * vec4(eye.xyz + way * min((water_z() - eye.z) / way.z, 1.0), 1.0);
        at.z = mix(surface.z / surface.w * at.w, at.z, 0.05);
    }
    return at;
}
vec4 mirrored_on_screen(vec3 pos) { return laid_in_water(mirrored(pos)); }
vec3 seen_from() { return uMirror > 0.0 ? vec3(eye.xy, 2.0 * water_z() - eye.z) : eye.xyz; }
#ifndef VERTEX
// in the second picture: where on the water one looks, from the origin
vec2 at_water() {
    vec3 way = fwd.xyz + (right.xyz * (gl_FragCoord.x - 0.5 * screen.x) + up.xyz * (gl_FragCoord.y - 0.5 * screen.y)) / screen.z;
    return eye.xy + way.xy * ((water_z() - eye.z) / way.z);
}
bool is_puddle_at(vec2 at) { return flood.y > 0.0 && pond_at(at) > 1.05 && water_at(at).x <= 0.0; } // no pond, no lake
float in_water() { return uMirror == 0.0 ? 1.0 : is_puddle_at(at_water()) ? 0.85 : 0.55; }
vec3 puddle_body() { return mix(vec3(0.0030, 0.0050, 0.0085), vec3(0.0130, 0.0165, 0.0200), direct.w); }
// whether a ripple has turned this row of the water away from what it mirrors, so that one sees the water
bool is_torn(float more) { // more: 0 as a wall, less: more whole
    if (uMirror == 0.0) return false;
    vec2 at = at_water();
    if (is_puddle_at(at)) more -= 0.10;
    at += mod(origin.xy, 1024.0);
    float row = dot(at, normalize(fwd.xy)) / 0.075, own = unit(hash_u(uint(int(floor(row)) + 4096)));
    float open = sin(dot(at, right.xy) * (4.0 + 4.0 * own) + 40.0 * own + screen.w * (0.5 + 0.5 * own));
    return open > 0.62 - more + 0.9 * abs(fract(row) - 0.5);
}
#endif

// The rain on the ground. x: how wet it is, 0..1; y: over 0 in a puddle, and so many mm deeper than its rim.
// One sample, and none in dry weather: every pixel of the ground asks.
vec2 rain_on(vec2 xy) {
    vec2 uv = (xy + 0.06 * sin((xy + mod(origin.xy, 1024.0)).yx * 2.9) - awake.xy) / awake.zw;
    if (flood.z == 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec2(0.0, -PUDDLE_MM);
    return textureLod(uRainOnLand, uv, 0.0).rg * vec2(1.0, LOOK_WATER_MM) - vec2(0.0, PUDDLE_MM);
}

// where a look from the eye meets the water of a puddle: it lies as high as the land round it, not as the pond or a river near by
vec3 on_puddle(vec3 way) {
    float to = (water_z() - eye.z) / way.z;
    for (int i = 0; i < 3; i++) to = (height_at(eye.xy + way.xy * to) - eye.z) / way.z;
    return eye.xyz + way * to;
}

// The light on the ground and the grass as a picture on black needs it: its colour is that of sun or moon,
// its strength runs only from shadow to light. The hour is told by the colour (look_light.c), not by the dark.
// How a place faces the light counts only as far as the light throws shadows: at dusk, when neither sun nor
// moon does, it changes from one to the other, and nobody may see that.
float wet_at(vec2 xy) { return rain_on(xy).x; }
float puddle_at(vec2 xy) { return rain_on(xy).y; }
// The red that is left in the west after sunset, on what faces there. While the sun is up it does it itself.
const float AFTERGLOW = 4.0;
vec3 from_west(vec3 normal) { return glow_rgb.rgb * (AFTERGLOW * (1.0 - to_light.w) * max(dot(normal.xy, to_sun.xy) / max(length(to_sun.xy), 1e-4), 0.0)); }
// lit: 0 in shadow .. 1; without a sun or moon that throws shadows all of it is light of the sky
// what an open place gets from the sky: all of the light without a sun or moon, and what is left in the shadow where one throws shadows, be it weak
vec3 flat_sky() { return mix(mix(shade_rgb.rgb, lit_rgb.rgb, max(lit_rgb.w, sky.w)), shade_rgb.rgb, min(4.0 * to_light.w, 1.0)); }
vec3 stage_mixed(float lit, float from_sky) { return mix(shade_rgb.rgb * from_sky, lit_rgb.rgb * mix(from_sky, 1.0, to_light.w), lit); }
// Without the lamps; open: how much of the sky is over the place; not_shaded: lit_at of it, for whoever asks more than once there
vec3 stage_unlit(float not_shaded, vec3 pos, vec3 normal, out float open) {
    float faces = clamp(0.35 + 1.1 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = not_shaded * max(mix(lit_rgb.w, faces, to_light.w), sky.w);
    open = contact_at(pos, normal);
    float from_sky = sky_open(pos + before_wall(normal));
    return (max(stage_mixed(lit, from_sky) + from_west(normal) - sky_as_flat(normal, from_sky), 0.0) + bounced(pos)) * open;
}
vec3 stage_unlit(vec3 pos, vec3 normal, out float open) { return stage_unlit(lit_at(pos, normal), pos, normal, open); }
vec2 off_flash(vec2 xy) { // from the nearest point of the way of her last flash step
    vec2 way = flash_to.xy - flash_from.xy, off = xy - flash_from.xy;
    return off - way * clamp(dot(off, way) / max(dot(way, way), 1e-4), 0.0, 1.0);
}
// What falls is knocked aside by her flash step: a tube of clear air is left along her way, and closes again.
float torn_wide() { return 1.15 * smoothstep(0.0, 0.05, flash_to.w) * smoothstep(0.85, 0.20, flash_to.w); }
vec3 knocked_aside(vec3 pos) {
    vec2 off = off_flash(pos.xy);
    float wide = torn_wide(), far = max(length(off), 1e-3);
    if (far < wide && pos.z < flash_from.z + 2.6) pos.xy += off / far * (wide - far) * (0.75 + 0.25 * far / wide);
    return pos;
}
// 0..1: how much is left of a drop that is seen through that tube. By eye: before a wall of rain a gap of clear air shows nothing.
float behind_torn(vec3 pos) {
    float wide = torn_wide(), long_ = distance(flash_from.xy, flash_to.xy);
    if (wide <= 0.0 || long_ < 0.1) return 1.0;
    vec2 way = (flash_to.xy - flash_from.xy) / long_, across = vec2(-way.y, way.x);
    float there = dot(flash_from.xy - eye.xy, across) / dot(pos.xy - eye.xy, across);
    if (!(there > 0.0 && there < 1.0)) return 1.0;
    vec3 at = mix(eye.xyz, pos, there) - flash_from.xyz;
    float along = dot(at.xy, way);
    return mix(0.06, 1.0, smoothstep(0.75, 1.0, length(vec2(max(max(-along, along - long_), 0.0), at.z - 1.0)) / wide));
}
// of the fireflies and of her flash step; never let it choose a sign, it swells and fades
vec3 flash_lit(vec3 pos) {
    vec2 off = off_flash(pos.xy);
    return flash_from.w > 0.0 ? vec3(0.55, 1.45, 2.30) * mix(1.0, 0.35, lit_rgb.w) * flash_from.w / (1.0 + 1.6 * dot(off, off)) * smoothstep(5.0, 1.0, length(off)) : vec3(0.0);
}
vec3 fly_lit(vec3 pos) {
    return flash_lit(pos) + (fly_light.w > 0.0 ? vec3(1.05, 0.95, 0.06) * 1.3 * textureLod(uFlyLight, (pos.xy - fly_light.xy) * fly_light.z, 0.0).r : vec3(0.0));
}
vec3 stage_of(vec3 pos, vec3 normal) {
    float open;
    vec3 stage = stage_unlit(pos, normal, open);
    return stage + (lamp_light(pos, normal) + fly_lit(pos)) * mix(0.35, 1.0, open);
}

// the same for the crowns of trees, of which there are a hundred thousand signs: one tap of the far map
float lit_there(vec3 pos) {
    vec3 at = (to_shadow[1] * vec4(pos, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(at, vec3(0.01))) || any(greaterThan(at, vec3(0.99)))) return 1.0;
    return mix(1.0, textureLod(uShadowFar, vec3(at.xy, at.z - 0.0012), 0.0), burns.z);
}
vec3 unlit_there(vec3 pos, vec3 normal, float open) { // without the lamps
    float faces = clamp(0.45 + 0.75 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = lit_there(pos + normal * 0.30) * mix(lit_rgb.w, faces, to_light.w);
    return mix(shade_rgb.rgb * mix(0.6, 1.0, open), lit_rgb.rgb, max(lit, 0.6 * sky.w));
}
vec3 stage_there(vec3 pos, vec3 normal, float open) { return unlit_there(pos, normal, open) + lamp_light(pos, normal); }
// 0..1: how nearly one looks past that place into the sun; what stands between is not asked
float sun_behind(vec3 pos) {
    float along = max(dot(normalize(pos - eye.xyz), to_light.xyz), 0.0);
    return along * along * along * to_light.w * lit_rgb.w;
}
// Petals are thin and white: light goes from one through the next, so their shade is pale and hardly blue.
vec3 among_petals(vec3 stage) {
    float bright = luminance(stage), full = luminance(lit_rgb.rgb), is_high = smoothstep(0.1, 0.5, to_sun.z);
    vec3 hue = stage / max(bright, 1e-4);
    float warm = smoothstep(0.0, 0.5, hue.r - hue.b); // of a warm light they keep more than of a blue one, most when the sun is low
    return mix(vec3(1.12, 0.93, 0.97), hue, mix(0.12, mix(0.36, 0.25, is_high), warm)) * mix(bright, full, 0.30);
}
const float LAMPS_IN_BLOOM = 0.38; // by eye: each petal hands the light on
// what a low sun behind a crown sends through its petals to the eye; edge: 0..1, how thin the cloud is there
vec3 glows_through(vec3 pos, float edge) {
    return vec3(1.0, 0.60, 0.42) * 1.1 * sun_behind(pos) * smoothstep(0.45, 0.20, to_light.z) * mix(0.30, 1.0, edge);
}
// the light on a crown in bloom; the lamps shine through it
vec3 bloom_there(vec3 pos, vec3 normal, float open) {
    vec3 stage = among_petals(unlit_there(pos, normal, open)) * mix(vec3(0.18, 0.15, 0.35), vec3(1.0), smoothstep(0.6, 0.95, lit_rgb.w)); // blue by night
    if (shade_rgb.w <= 0.0) return stage;
    vec3 lamps = lamp_through(pos);
    float bright = luminance(lamps); // its square: a glow over each lamp and dark between them
    return stage + LAMPS_IN_BLOOM * (1.0 - 0.8 * lit_rgb.w) * bright * mix(vec3(bright), lamps, 0.80);
}
// The top of each cloud of a crown has the sky, its lower rim hardly any light: `up` goes from -1 to 1 over it.
float crown_light(float faces, float open) { return mix(0.38, 1.35, smoothstep(0.18, 0.88, faces)) * mix(0.80, 1.15, open); }
float sky_on(float up) { return mix(0.20, 1.20, smoothstep(-0.35, 0.90, up)); }

// paper by day: pale and warm, dim under the eaves
vec3 paper_by_day(vec3 stage) { return vec3(0.80, 0.63, 0.40) * (0.42 + 0.34 * stage); }
// What the world keeps of its brightness while a hard blow holds its breath (look_blow.c). For the finished colour,
// not for the light: that chooses the letters too, and they would change. Not for her, nor for what shines itself.
// What her hat leaves of a light that comes from `way`, and with way 0 of the light from all round: 0..1
float hat_leaves(vec3 pos, vec3 way) {
    if (hat.w <= 0.0) return 1.0;
    vec3 off = pos - (hat.xyz - hat_up.xyz * hat_up.w); // from the middle of its rim
    float under = -dot(off, hat_up.xyz), out_ = length(off + hat_up.xyz * under);
    if (out_ > hat.w * 1.02 && under < 0.0 || under < -hat_up.w * 1.1 * (1.0 - out_ / hat.w) + 0.002 && out_ < hat.w) return 1.0; // on it or over it
    if (way == vec3(0.0)) return 1.0 - 0.96 * smoothstep(1.15, 0.45, out_ / hat.w) * exp(-max(under, 0.0) / 0.11);
    float rise = dot(way, hat_up.xyz);
    if (rise <= 0.02) return under < 0.0 ? 0.0 : 1.0;
    vec3 hit = off + way * (max(under, 0.0) / rise);
    return smoothstep(0.90, 1.06, length(hit + hat_up.xyz * (max(under, 0.0) - 0.0) * 0.0) / hat.w);
}
float world_left() { return 1.0 - air.w; }
float world_left(bool is_lamp) { return is_lamp ? mix(world_left(), 1.0, shade_rgb.w) : world_left(); }

// She is lit like someone on a stage: by day and by night the brightest thing in the picture.
vec3 her_light(vec3 pos, vec3 normal, float open, vec3 lamps) {
    // by day her white stays white, with a breath of the hour
    vec3 tint = mix(vec3(0.90, 0.98, 1.10), mix(vec3(1.0), lit_rgb.rgb / luminance(lit_rgb.rgb), 0.30) * 1.55, lit_rgb.w);
    float key = mix(0.25, max(dot(normal, to_light.xyz), 0.0) * lit_at(pos, normal), to_light.w);
    // a lamp of her own over the left shoulder of whoever looks: the camera never turns, nor does it
    float side = max(dot(normal, normalize(cross(right.xyz, fwd.xyz) * 0.55 - right.xyz * 0.75 - fwd.xyz * 0.55)), 0.0);
    return tint * (0.10 + 0.55 * key + 1.65 * side) * open + 0.6 * lamps;
}
// Her eyes: the pale blue of her blade, the one light that is hers. Where they are in the picture, and how far their
// glow reaches, in pixels.
const vec3 EYE_LIGHT = vec3(0.16, 0.58, 1.0);
vec3 eye_on_screen(int side) {
    vec4 at = to_screen * vec4(eyes[side].xyz, 1.0);
    return vec3((at.xy / at.w * 0.5 + 0.5) * screen.xy, max(0.034 * screen.z / length(eye.xyz - eyes[side].xyz), 5.0));
}
// 0 at the usual distance, 1 close by, where her clothes are loose letters on black
float close_by(float px_per_m) { return smoothstep(150.0, 280.0, px_per_m); }
// indigo that has been washed: her hakama and leggings
vec3 quiet(int stuff, vec3 colour) {
    return stuff == 11 || stuff == 3 ? mix(vec3(luminance(colour)), colour, 0.62) * 0.95 : colour;
}

uniform sampler2D uSky; // the whole sky, round and by the root of the height (sky.glsl)
// what shines from there; for all that mirrors it. The glow of a low sun lies round it, along the horizon
vec3 sky_colour(vec3 way) {
    if (has(SKY)) return textureLod(uSky, vec2(atan(way.y, way.x) / 6.2831853 + 0.5, sqrt(asin(clamp(way.z, 0.0, 1.0)) / 1.5707963)), 0.0).rgb;
    float up = max(way.z, 0.0);
    vec2 to_glow = to_sun.xy / max(length(to_sun.xy), 1e-4);
    // straight away from the sun it would be a hair below 0, and pow() of that is no number: a black line
    float round_ = max(0.5 + 0.5 * dot(way.xy / max(length(way.xy), 1e-4), to_glow), 0.0);
    vec3 glow = glow_rgb.rgb * (pow(round_, 5.0) * exp(-7.0 * up) + 0.22 * round_ * exp(-3.0 * up));
    return mix(horizon.rgb, zenith.rgb, 1.0 - exp(-6.0 * up)) + glow;
}
// how much of a glyph's cell is ink there; at: 0..1 right and down
// Never inside an `if` that differs from pixel to pixel: the card takes the size of the letter from
// the pixels next to this one, which would then have none.
float ink_at(float glyph, vec2 at) {
    float ink = texture(uGlyphs, vec3(at, glyph)).r;
    float sharp = clamp(fwidth(ink) * 0.7, 0.08, 0.5);
    return smoothstep(0.42 - sharp, 0.42 + sharp, ink);
}
// of the ground
const float ROW_M = 0.104, COL_M = 0.054; // of the letters, as the eye sees them
const float GROUND_BY_DAY = 0.62; // how bright its signs are by day: she stands on it
const vec3 BLACK = vec3(0.0009, 0.0010, 0.0018);
// look_grain.h, laid out so that it comes round again after so many metres
float seen_from_m = fwd.w; // how far off it is; main() may know better
float grain_lod(float round_m) { return max(log2(0.9 * seen_from_m / screen.z * float(GRAIN_TEXELS) / round_m), 0.0); }
vec4 grain(vec2 place, float round_m) { return textureLod(uGrain, place / round_m, grain_lod(round_m)); }
// Its r alone, from a picture of its own a quarter the size: the card took more than half of its time for the ground
// to fetch noise from its memory.
float rough_at(vec2 place, float round_m) { return textureLod(uRough, place / round_m, grain_lod(round_m)).r; }
// How much larger the signs of ground and water are from far away, or they would be dust. In steps: were it
// smooth, their net would bend into circles.
float coarse_at(float px_m) { return max(ceil(px_m / 0.0098 * 2.0) * 0.5, 1.0); }
// Where a river runs out into the sea: up to this level it is still river. The surface falls 5 cm a metre there,
// so this frays the border over 1 to 2 m; wild_land.glsl and sea.glsl must draw it at the same place.
float sea_ends(vec2 xy, float water_m, float level) {
    if (water_m <= 0.0 || abs(level - origin.w) > 0.3) return origin.w + 0.02; // dry, or far from its level
    vec2 place = xy + mod(origin.xy, 1024.0);
    return origin.w + 0.07 + 0.15 * (rough_at(place, 9.0) - 0.5) + 0.07 * (rough_at(place, 2.3) - 0.5);
}
// torn patches of foam on both sides of that border; over_m: how far the surface lies above sea_ends
float foam_at_mouth(vec2 place, float over_m) {
    if (abs(over_m) > 0.05) return 0.0;
    float flakes = 0.5 * grain(place + vec2(0.05, -0.08) * screen.w, 9.0).g + 0.5 * rough_at(place + 3.0, 3.6);
    return 0.8 * smoothstep(0.05, 0.015, abs(over_m)) * smoothstep(0.50, 0.60, flakes);
}
// The signs that make a surface: closely strewn over it, each at a place, a size and a turn of its own, one
// over the other. They lie still; it is the light on the surface that draws. x: ink, y: a number of the sign.
// dir: the way they lie, turn: how far they stray from it.
vec2 signs_on(vec2 at_m, float px_m, vec2 cell_m, vec2 dir, float turn, float share, uint salt, uint set) {
    vec2 base = floor(at_m / cell_m - 0.5), best = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 cell = base + vec2(i & 1, i >> 1);
        uint own = hash_at(ivec2(cell), salt), more = hash_u(own);
        if (unit(more) > share) continue;
        vec2 aside = vec2(own & 255u, (own >> 8) & 255u) / 255.0 - 0.5;
        vec2 v = at_m - (cell + 0.5 + aside * 0.7) * cell_m;
        float a = turn * (float((own >> 16) & 255u) / 255.0 - 0.5), big = 1.25 + 0.75 * float(own >> 24) / 255.0;
        vec2 d = vec2(dir.x * cos(a) - dir.y * sin(a), dir.x * sin(a) + dir.y * cos(a));
        vec2 letter = cell_m * big, in_ = vec2(dot(v, d), dot(v, vec2(d.y, -d.x))) / letter + 0.5;
        if (any(lessThan(in_, vec2(0.0))) || any(greaterThan(in_, vec2(1.0)))) continue;
        vec2 texels = px_m / letter * vec2(textureSize(uGlyphs, 0).xy);
        float wide = max(texels.x, texels.y), sharp = clamp(wide * 0.12, 0.08, 0.5);
        float ink = smoothstep(0.42 - sharp, 0.42 + sharp, textureLod(uGlyphs, vec3(in_, one_of(set, more >> 3)), log2(max(wide, 1.0))).r);
        if (ink > best.x) best = vec2(ink, unit(hash_u(more)));
    }
    return best;
}
#ifdef VERTEX
uniform vec4 uRing; // of the land: the middle from the origin; the size of a square; 1: with a hole
const int N = 64;
// a corner of the net that the land is drawn with; hole: a finer ring lies there
// under: so far it lies under the finer ring
vec3 land_point(out bool hole, out float under) {
    int quad = gl_VertexID / 4, corner = gl_VertexID % 4;
    ivec2 at = ivec2(quad % N, quad / N) + ivec2(corner == 1 || corner == 2 ? 1 : 0, corner >= 2 ? 1 : 0);
    ivec2 from = ivec2(quad % N, quad / N) - N / 2;
    vec2 xy = uRing.xy + vec2(at - N / 2) * uRing.z;
    float z = height_at(xy);
    // the rim of a ring has every other point on the line of the next ring's edge
    if (at.x == 0 || at.x == N) {
        if (at.y % 2 == 1) z = 0.5 * (height_at(xy - vec2(0, uRing.z)) + height_at(xy + vec2(0, uRing.z)));
    } else if (at.y == 0 || at.y == N) {
        if (at.x % 2 == 1) z = 0.5 * (height_at(xy - vec2(uRing.z, 0)) + height_at(xy + vec2(uRing.z, 0)));
    }
    // The finer ring inside may lie one square off the middle: this one goes on under its edge. It dips only
    // where it is covered: a dip that shows lies in its own shadow when the sun is low.
    ivec2 off = abs(at - N / 2);
    under = uRing.w > 0.0 && max(off.x, off.y) < N / 4 - 1 ? 0.4 * uRing.z : 0.0;
    z -= under;
    hole = uRing.w > 0.0 && all(greaterThanEqual(from, ivec2(2 - N / 4))) && all(lessThan(from, ivec2(N / 4 - 2)));
    return vec3(xy, z);
}
#endif
