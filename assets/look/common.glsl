// shared by every program of the 3D picture. Places are metres from Frame.origin, z up.
layout(std140) uniform Frame {
    mat4 to_screen;
    mat4 to_shadow[2];  // near her, and far
    vec4 eye, right, up, fwd;
    vec4 origin;        // w: height of the sea from there
    vec4 her;           // her feet; w: 1 when she is there
    vec4 to_light;      // w: how strong the shadows are
    vec4 direct;        // w: 1 day, 0 night
    vec4 sky;           // w: the least share of light that ground and grass get in a readable night
    vec4 horizon, zenith, glow_rgb;
    vec4 to_sun;
    vec4 awake;         // the awake grass: its south-west corner from the origin, its size, metres
    vec4 map;           // the same for the whole land
    vec4 wind;          // node 0 from the origin; the mean wind
    vec4 screen;        // width, height, pixels per metre at 1 m, seconds
    vec4 spheres[LOOK_SPHERES];
    ivec4 counts;       // spheres, bits of the tricks that are off, -, 1 where people keep the ground
    vec4 gusts;         // the way the wind blows; bin 0 along it, from the origin; bins to a metre
    vec4 over_mean[LOOK_GUST_BINS / 4]; // the wind on lines across that way, against its mean
    vec4 wave;          // of the wind in the grass: how far along in the air the origin is, metres; how far from her any sphere darkens the ground; lean, rad
    vec4 pond;          // its middle from the origin, half its size; 0: none
    vec4 lit_rgb;       // ground and grass in the light; w: 1 day, 0 night
    vec4 shade_rgb;     // and out of it; w: 1 when the lamps are lit
    vec4 eyes[2];       // the middle of hers, left and right; w: 0 closed .. 1 open, above that: open, and lit so much brighter
    vec4 air;           // how far the wind has carried what floats in it, modulo 8 LOOK_SEED_BOX_M; z: 1 in the light picture; w: how dark a blow has made the world
    vec4 fresh;         // the level of rivers and ponds of the land beside her, from the origin; y: 1 if there is any; z: the level of the pond
    vec4 flood;         // x: the height of the still water that mirrors; from the origin; y: 1 with puddles; z: 1 when anything is wet
    vec4 fly_light;     // of uFlyLight: its corner from the origin, 1 / its size, 1 when there is a light
    vec4 clouds;        // where the origin is on the map of the clouds, metres; z: the share of the land under them
    vec4 shock;         // of a blow that was stopped: its middle from the origin; how far its ring has run, metres; 0..1 how strong it is
    vec4 hat, hat_up;   // the apex of her hat from the origin, its radius or 0; its axis, how deep it is
    vec4 cracks[3];     // in the ground: their middle from the origin; how far they reach, metres, 0: none; a number of their own
};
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

const int FILL = 0, LETTERS = 1, LIGHTS = 2, GRASS = 3, SHADOW = 4, CONTACT = 5, RIM = 6, GLOW = 7;
const int OUTLINE = 8, SEEDS = 9, BLOW = 10, TOE = 11, CLOUDS = 12, AIR = 13; // as in look_tricks.h
bool has(int trick) { return (counts.y & (1 << trick)) == 0; }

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
// she stands in water of this level: it parts round her, and rings go out from there; 0..1
float ring_round_her(vec2 at, float level) {
    float from_her = length(at - her.xy), going = fract(0.45 * screen.w);
    float close_ = smoothstep(0.13, 0.04, abs(from_her - 0.45)), out_ = smoothstep(0.10, 0.03, abs(from_her - 0.5 - 0.9 * going)) * (1.0 - going);
    return her.z < level - 0.05 ? max(close_, out_) : 0.0;
}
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
// what is left of the light of something in fresh water, by how far it is under the surface
float under_water(vec3 pos) {
    float over_m = water_at(pos.xy).x + height_at(pos.xy) - pos.z;
    return over_m > 0.0 && counts.w == 0 ? 0.45 * exp(-3.0 * over_m) : 1.0;
}
vec3 normal_at(vec2 xy, float step_m) {
    float dx = height_at(xy + vec2(step_m, 0.0)) - height_at(xy - vec2(step_m, 0.0));
    float dy = height_at(xy + vec2(0.0, step_m)) - height_at(xy - vec2(0.0, step_m));
    return normalize(vec3(-dx, -dy, 2.0 * step_m));
}

// what to take from a place's z in the picture so that it counts as `by_m` nearer to the eye
float nearer_z(float by_m, float w) { return 2.0 * ORBIT_NEAR_M * by_m / max(w, ORBIT_NEAR_M); }

float shadow_tap(sampler2DShadow map, vec3 at) {
    vec2 texel = 1.0 / vec2(textureSize(map, 0));
    float sum = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 off = vec2(i & 1, i >> 1) * 1.5 - 0.75;
        sum += textureLod(map, vec3(at.xy + off * texel, at.z), 0.0);
    }
    return sum * 0.25;
}
// what the clouds leave of the light of sun or moon: 1 between their shadows
float cloud_light(vec2 xy) {
    if (!has(CLOUDS) || clouds.z <= 0.0) return 1.0;
    float level = mix(-CLOUD_SOFT, 1.0 + CLOUD_SOFT, clouds.z), here = textureLod(uClouds, (xy + clouds.xy) / CLOUD_ROUND_M, 0.0).r;
    return 1.0 - CLOUD_SHADE * (1.0 - smoothstep(level - CLOUD_SOFT, level + CLOUD_SOFT, here));
}
// 1 in the light, 0 in shadow
float lit_at(vec3 pos, vec3 normal) {
    if (!has(SHADOW)) return 1.0;
    vec3 at = (to_shadow[0] * vec4(pos + normal * 0.022, 1.0)).xyz * 0.5 + 0.5;
    float lit = 1.0;
    if (all(greaterThan(at, vec3(0.02))) && all(lessThan(at, vec3(0.98)))) {
        lit = shadow_tap(uShadowNear, vec3(at.xy, at.z - 0.0006));
    }
    at = (to_shadow[1] * vec4(pos + normal * 0.25, 1.0)).xyz * 0.5 + 0.5;
    if (all(greaterThan(at, vec3(0.01))) && all(lessThan(at, vec3(0.99)))) {
        lit = min(lit, shadow_tap(uShadowFar, vec3(at.xy, at.z - 0.0012)));
    }
    return mix(1.0, lit * cloud_light(pos.xy), to_light.w);
}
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
vec3 light_on(vec3 pos, vec3 normal, float open) {
    float facing = max(dot(normal, to_light.xyz), 0.0);
    float lit = facing > 0.0 ? lit_at(pos, normal) : 0.0;
    float above = 0.5 + 0.5 * normal.z;
    return direct.rgb * facing * lit + sky.rgb * open * mix(0.35, 1.0, above);
}

vec3 lamp_light(vec3 pos, vec3 normal); // lamps.glsl
// 1 on the shore of the pond, less in the water
float pond_at(vec2 xy) {
    if (pond.z <= 0.0) return 9.0;
    vec2 at = (xy - pond.xy) / pond.zw;
    float turn = atan(at.y, at.x);
    return length(at) + 0.07 * sin(3.0 * turn + 1.0) + 0.04 * sin(5.0 * turn);
}
// In still water one sees what an eye below it would see: the same picture is drawn a second time
// from there, and the land has a hole where the pond or a puddle is.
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
vec3 puddle_body() { return mix(vec3(0.0040, 0.0085, 0.0170), vec3(0.0130, 0.0260, 0.0480), direct.w); }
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

// The light on the ground and the grass as a picture on black needs it: its colour is that of sun or moon,
// its strength runs only from shadow to light. The hour is told by the colour (look_light.c), not by the dark.
// How a place faces the light counts only as far as the light throws shadows: at dusk, when neither sun nor
// moon does, it changes from one to the other, and nobody may see that.
float wet_at(vec2 xy) { return rain_on(xy).x; }
float puddle_at(vec2 xy) { return rain_on(xy).y; }
// Without the lamps; open: how much of the sky is over the place; not_shaded: lit_at of it, for whoever asks more than once there
vec3 stage_unlit(float not_shaded, vec3 pos, vec3 normal, out float open) {
    float faces = clamp(0.35 + 1.1 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = not_shaded * max(mix(lit_rgb.w, faces, to_light.w), sky.w);
    open = contact_at(pos, normal);
    return mix(shade_rgb.rgb, lit_rgb.rgb, lit) * open;
}
vec3 stage_unlit(vec3 pos, vec3 normal, out float open) { return stage_unlit(lit_at(pos, normal), pos, normal, open); }
// of the fireflies; never let it choose a sign, it swells and fades
vec3 fly_lit(vec3 pos) {
    return fly_light.w > 0.0 ? vec3(1.05, 0.95, 0.06) * 1.3 * textureLod(uFlyLight, (pos.xy - fly_light.xy) * fly_light.z, 0.0).r : vec3(0.0);
}
vec3 stage_of(vec3 pos, vec3 normal) {
    float open;
    vec3 stage = stage_unlit(pos, normal, open);
    return stage + (lamp_light(pos, normal) + fly_lit(pos)) * mix(0.35, 1.0, open);
}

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
// the ring of a stopped blow on water: one crest, and two smaller ones behind it, wider the farther it has run; 0..1
float shock_on_water(vec2 at) {
    if (shock.w <= 0.0) return 0.0;
    float behind = shock.z - length(at - shock.xy), grown = 1.0 + 0.28 * shock.z, sum = 0.0;
    for (int i = 0; i < 3; i++) sum += exp(-pow((behind - 0.42 * grown * float(i)) / ((0.10 + 0.03 * float(i)) * grown), 2.0)) * (1.0 - 0.33 * float(i));
    return min(sum * smoothstep(0.0, 0.25, shock.w), 1.0);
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

// the glow of a low sun lies round it, along the horizon
vec3 sky_colour(vec3 way) {
    float up = max(way.z, 0.0);
    vec2 to_glow = to_sun.xy / max(length(to_sun.xy), 1e-4);
    // straight away from the sun it would be a hair below 0, and pow() of that is no number: a black line
    float round_ = max(0.5 + 0.5 * dot(way.xy / max(length(way.xy), 1e-4), to_glow), 0.0);
    vec3 glow = glow_rgb.rgb * (pow(round_, 5.0) * exp(-7.0 * up) + 0.22 * round_ * exp(-3.0 * up));
    return mix(horizon.rgb, zenith.rgb, 1.0 - exp(-6.0 * up)) + glow;
}
vec2 wind_at(vec2 xy) {
    vec2 at = (xy - wind.xy) / 1.5;
    vec2 edge = abs(at / 79.0 - 0.5) * 2.0;
    float inside = 1.0 - smoothstep(0.85, 1.0, max(edge.x, edge.y));
    vec2 near = texture(uWind, (at + 0.5) / 80.0).xy;
    return mix(wind.zw, near, inside);
}
// A gust as it runs through a meadow, a line across the wind: about 0, near 1 where it blows hardest.
float gust_at(vec2 xy) {
    float aside = dot(xy, vec2(gusts.y, -gusts.x)) + dot(origin.xy, vec2(gusts.y, -gusts.x));
    float bent = 2.6 * sin(aside * 0.11) + 1.3 * sin(aside * 0.29 + 1.0); // no ruler was used
    float bin = clamp((dot(xy, gusts.xy) + bent - gusts.z) * gusts.w, 0.0, 126.0);
    int i = int(bin);
    float here = over_mean[i >> 2][i & 3], next = over_mean[(i + 1) >> 2][(i + 1) & 3];
    return mix(here, next, fract(bin)) / 0.11;
}
// as grass_wind.h
float lean_of_wind(float mps) {
    float drag = mps * mps / 25.0;
    return drag * (1.0 + 3.5 * drag) / (1.0 + 2.5 * drag + 2.43 * drag * drag);
}

// The fronts of wind that run through the grass: 0 between them, about 1 on the crest. The air carries
// them, so a front is a number on the way through it. Each has its own distance to the next (2 to 8 s in
// the wind of a meadow), its own strength, breadth and edge, and none of them is a whole line. It comes up
// fast, goes slowly and lets the grass swing a little past upright.
float wave_at(vec2 xy) {
    float aside = dot(xy + origin.xy, vec2(gusts.y, -gusts.x)), along = wave.x + dot(xy, gusts.xy), sum = 0.0;
    int here = int(floor(along / LOOK_FRONT_M));
    for (int i = here - 1; i <= here + 1; i++) {
        uint own = hash_u(uint(i & 255) ^ 0xf407u), more = hash_u(own), most = hash_u(more);
        float at = (float(i) + 0.5 + 0.66 * (unit(own) - 0.5)) * LOOK_FRONT_M, turn = 40.0 * unit(hash_u(most));
        float edge = 2.4 * sin(aside * 0.17 + turn) + 1.2 * sin(aside * 0.43 + 2.1 * turn) + 0.5 * sin(aside * 1.1 + 3.3 * turn);
        float whole = smoothstep(0.15, 0.55, 0.5 + 0.3 * sin(aside * 0.21 + 5.0 * turn) + 0.2 * sin(aside * 0.57 + 7.0 * turn));
        float since = (at + edge - along) / mix(4.0, 14.0, unit(more));
        float rise = smoothstep(0.0, 0.20, since) * (1.0 - smoothstep(0.20, 1.0, since));
        rise -= 0.15 * smoothstep(0.85, 1.05, since) * (1.0 - smoothstep(1.05, 1.40, since));
        sum += rise * whole * mix(0.25, 1.30, unit(most));
    }
    return min(sum, 1.4);
}
// a cell of the grass: cover, length in 2.55 m, the way of what lies, how much lies
vec4 tuft_at(vec2 xy, vec2 aside) {
    vec2 near_uv = (xy - awake.xy) / awake.zw;
    bool is_near = all(greaterThan(near_uv, vec2(0.002))) && all(lessThan(near_uv, vec2(0.998)));
    return is_near ? textureLod(uTuftNear, near_uv + aside / awake.zw, 0.0) : textureLod(uTuftMap, (xy + aside - map.xy) / map.zw, 0.0);
}
// 0 where taller grass towards the light stands over a place up_m above the ground
float stand_shade(vec2 xy, float up_m) {
    float level = max(length(to_light.xy), 0.05), under = 0.0;
    for (int i = 1; i < 4; i++) {
        float far = 0.45 * float(i);
        vec4 there = tuft_at(xy + to_light.xy / level * far, vec2(0.0));
        under = max(under, smoothstep(0.0, 0.25, there.g * 2.55 * step(0.2, there.r) - up_m - far * to_light.z / level));
    }
    return 1.0 - under * to_light.w;
}


// What kind of meadow it is. Share of the tufts that arch out of one foot; of their blades with a seed head;
// how much of the blades is gold and the low layer ink. A calm meadow: 0, 0, 0. All susuki: 1, 0.22, 0.
// Ink and gold: 1, 0, 0.6, with 420 blades on a tile (glr_look.c).
const float ARCHING = 0.33, SEED_HEADS = 0.22, GOLD = 0.0;
const vec3 GOLDEN = vec3(1.42, 0.98, 0.38); // times a brightness
// the colour of a meadow at a place of the world: soft areas some metres wide; w: how dense and light it is there
vec4 meadow_at(vec2 at) {
    float broad = 0.5 + 0.28 * sin(at.x * 0.43 + 1.9 * sin(at.y * 0.27 + 0.6)) + 0.22 * sin(at.y * 0.61 + 1.6 * sin(at.x * 0.35));
    float fine = 0.5 + 0.25 * sin(at.x * 1.7 + 1.5 * sin(at.y * 1.1)) + 0.25 * sin(at.y * 1.9 + 1.3 * sin(at.x * 1.3));
    float hue = clamp(0.5 + 0.30 * sin(at.x * 0.31 - at.y * 0.22 + 1.3 * sin(at.y * 0.4)) + 0.4 * (fine - 0.5), 0.0, 1.0);
    vec3 colour = mix(vec3(0.030, 0.150, 0.088), vec3(0.070, 0.190, 0.050), hue);
    colour *= mix(vec3(1.0), vec3(1.28, 1.02, 0.60), lit_rgb.w); // by day fresh, not mint
    return vec4(colour, clamp(0.75 * broad + 0.25 * fine, 0.0, 1.0));
}
// Light on grass: evening warms the tips, the depth of the meadow stays green (gold on green is mustard)
vec3 on_grass(vec3 light, float warm) { return mix(vec3(luminance(light)) * vec3(0.92, 1.03, 0.90), light, warm); }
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
    int quad = gl_VertexID / 6, corner = gl_VertexID % 6;
    ivec2 at = ivec2(quad % N, quad / N) + ivec2(corner == 1 || corner == 2 || corner == 4 ? 1 : 0,
                                                 corner == 2 || corner == 4 || corner == 5 ? 1 : 0);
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

// A gust as light: the grass that bows on its crest shows the sky its pale side, before and behind it is darker.
float gust_light(float crest) { return (1.0 + 1.6 * max(crest, 0.0)) * mix(0.80, 1.0, smoothstep(-0.15, 0.25, crest)); }

mat2 turned(float by) { return mat2(cos(by), sin(by), -sin(by), cos(by)); }
// The low layer of a meadow: small dark signs wherever grass grows, each whole in a cell of its own. The nets
// of cells lie turned against each other and the signs are turned, shifted and of any size: the eye finds no
// rows. a: ink. Whoever draws the ground lays this over it; it thins out over half a metre into bare earth.
// slow: what changes over metres only, from slow_of() at the corners of the ground's mesh, or it is worked out
// anew in every pixel; stage: the light there (stage_of); earth: the colour of bare ground between, black: none is drawn.
struct Slow { vec4 ground; float crest, clumps, drift; };
Slow slow_of(vec2 xy) {
    vec2 at = xy + mod(origin.xy, 1024.0);
    return Slow(meadow_at(xy + origin.xy), wave_at(xy),
                0.5 + 0.27 * sin(at.x * 3.1 + 1.8 * sin(at.y * 2.3)) + 0.23 * sin(at.y * 3.7 + 1.6 * sin(at.x * 1.9 + 1.0)),
                0.5 + 0.28 * sin(at.x * 1.15 + 2.1 * sin(at.y * 0.83)) + 0.22 * sin(at.y * 1.43 + 1.7 * sin(at.x * 0.71)));
}
vec4 low_grass(vec3 pos, Slow slow, vec3 stage, vec3 earth) {
    const float CELL_M[4] = float[](0.054, 0.046, 0.066, 0.029), TURN[4] = float[](0.38, -0.61, 1.02, 0.17);
    const uint STROKES[2] = uint[](FOUR(15, 92, 12, 60), FOUR(86, 7, 15, 89)); // / | , \ and v ' / y
    const uint EARTH[2] = uint[](FOUR(94, 14, 26, 29), FOUR(94, 12, 13, 27)); // ~ . : = and ~ , - ;
    const uint STUBS = FOUR(7, 7, 92, 12), CLOVER = FOUR(5, 6, 10, 6); // ' ' | , and % & * &
    float off_m = length(eye.xyz - her.xyz), flat_ = max(-fwd.z, 0.2);
    float size = exp2(max(ceil(log2(off_m * screen.y / screen.z / 9.0)), 0.0));
    float near = 1.0 - smoothstep(9.0, 16.0, off_m); // close by there is a fourth net, of fine signs
    vec2 world = pos.xy + mod(origin.xy, 1024.0), across = right.xy, ahead = normalize(fwd.xy);
    vec4 here = tuft_at(pos.xy, vec2(0.0));
    vec4 ground = slow.ground;
    float crest = slow.crest, clumps = slow.clumps, drift = slow.drift, lawn = 1.0 - smoothstep(0.10, 0.40, here.g * 2.55); // short: this layer is all there is
    vec3 light = stage * mix(0.45, 1.0, stand_shade(pos.xy, 0.05));
    vec3 lit = on_grass(light, 0.30) * mix(mix(8.0, 3.4, to_light.w), 1.2, lit_rgb.w) + 0.12; // by the moon the signs, not the soil
    float cut = here.a > 0.0 ? 0.0 : smoothstep(0.12, 0.35, here.b); // where nothing lies, b is the share cut off
    float level = mix(0.55, 1.35, ground.w) * mix(0.50, 1.50, clumps) * mix(0.55, 1.20, lawn) * mix(1.0, gust_light(crest), mix(0.5, 1.0, lawn));
    float wind = clamp(dot(gusts.xy, across), -1.0, 1.0) * (0.12 + 0.45 * max(crest, 0.0));
    float px_per_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1);
    vec2 seen = vec2(dot(world, across), dot(world, ahead) * flat_);
    vec4 sum = vec4(0.0);
    bool is_light = air.z > 0.0; // the light picture: two nets, and their signs fill the cells
    for (int i = is_light ? 1 : near > 0.0 ? -1 : 0; i < 3; i++) {
        int net = i < 0 ? 3 : i; // the fine one lies under the others
        float cell_m = CELL_M[net] * size;
        vec2 grid = turned(TURN[net]) * seen / cell_m;
        grid.x += unit(hash_at(ivec2(int(floor(grid.y)), net), 71u)); // each row begins elsewhere: from afar the cells were a woven cloth
        vec2 cell = floor(grid);
        uint seed = hash_at(ivec2(cell), 77u + 13u * uint(net)), more = hash_u(seed), most = hash_u(more);
        vec2 from = (grid - cell - 0.5) * turned(TURN[net]); // off the middle of the cell, upright again
        vec2 centre = pos.xy - (across * from.x + ahead * from.y / flat_) * cell_m;
        vec4 tuft = tuft_at(centre, (vec2(chance(more, 0u), chance(more, 8u)) - 0.5) * 0.9);
        bool is_bare = chance(more, 16u) > smoothstep(0.02, 0.18, tuft.r) * step(0.004, tuft.g);
        if (is_bare && (earth.r <= 0.0 || net == 0)) continue;
        float big = mix(is_light ? 0.85 : 0.60, 1.0, chance(seed, 0u));
        from -= (vec2(chance(seed, 8u), chance(seed, 16u)) - 0.5) * (1.0 - big);
        from = turned(wind + 1.5 * (chance(seed, 24u) - 0.5)) * from;
        bool is_stub = !is_bare && chance(more, 24u) < 0.65 * cut; // the light end of a cut blade, seen from above
        bool is_clover = !is_bare && !is_stub && cut < 0.5 && drift > 0.70 && chance(most, 8u) < (drift - 0.70) * 4.0 && lawn > 0.3;
        bool is_first = (most & 4u) == 0u; // written out: no table, see FOUR
        uint four = is_bare ? (is_first ? EARTH[0] : EARTH[1]) : is_stub ? STUBS : is_clover ? CLOVER : is_first ? STROKES[0] : STROKES[1];
        float glyph = one_of(four, most);
        float units = 40.0 / big; // of the glyph in one cell
        vec2 in_ = vec2(12.0, 27.0) + vec2(from.x, -from.y) * units;
        if (abs(in_.x - 12.0) > 12.0 || abs(in_.y - 24.0) > 24.0) continue;
        float ink = smoothstep(0.08, 0.42, textureLod(uGlyphs, vec3(in_ / vec2(24.0, 48.0), glyph), log2(units / (cell_m * px_per_m)) - 0.5).r);
        if (net == 3) ink *= near;
        vec3 colour = is_bare ? earth * mix(0.45, 1.3, chance(most, 16u)) : is_clover ? ground.rgb * vec3(0.72, 0.80, 0.80) * mix(0.6, 1.3, chance(most, 16u)) : ground.rgb * mix(0.45, 1.40, chance(most, 16u));
        if (is_stub) colour = mix(vec3(0.52, 0.62, 0.31), ground.rgb * 1.5, 0.5 * near) * mix(0.55, 1.15, chance(most, 16u)); // the pale inside of the stems
        else if (!is_bare) colour = mix(colour, luminance(colour) * vec3(0.42, 1.10, 0.95), GOLD) * level * mix(1.0, 0.12, cut) * (net == 3 ? 0.50 : net == 0 ? 0.65 : 1.0) * (0.85 + 0.5 * from.y);
        sum = mix(sum, vec4(colour * (is_bare ? on_grass(light, 0.35) + 0.12 : lit), 1.0), ink);
    }
    return vec4(sum.rgb / max(sum.a, 1e-3), sum.a);
}

// How much water is in the sheet there: threads that wander slowly, and the clots that fall in them. Both belong to the
// moment at which that water came over the edge, so they fall with it.
float water_in(float lane, float born) {
    // the picture of the noise comes round again: gone through aslant, by the golden section, it does not do so within hours
    float threads_ = textureLod(uRough, vec2(lane * 0.031 + born * 0.0266, born * 0.043), 0.0).r;
    float clots = textureLod(uRough, vec2(lane * 0.057 + 0.37 + born * 0.315, born * 0.51), 0.0).r;
    float fine = textureLod(uRough, vec2(lane * 0.19 + 0.11 + born * 0.680, born * 1.10), 0.0).r;
    // it comes in pulses, one or two a second, a little later at the sides
    float beat = textureLod(uRough, vec2(0.21 + (born + 0.004 * abs(lane - 32.0)) * 0.0618, (born + 0.004 * abs(lane - 32.0)) * 0.1), 0.0).r;
    return 0.46 * threads_ + 0.30 * clots + 0.16 * fine + 0.24 * beat - 0.07;
}
uniform vec4 uShares[16]; // how much of the water each lane has, against the mean; more after rain
float share_at(int i) { i = clamp(i, 0, 63); return uShares[i >> 2][i & 3]; } // of an even share: 0 behind a stone that stands out, 3 where the edge is low
float share_of(float lane) { float s = share_at(int(lane)); return 0.11 * (min(s, 2.4) - 1.0) - smoothstep(0.16, 0.03, s); }
float hole_of(float broken) { return mix(0.20, 0.445, broken); } // more water than this: there it is no hole
// the light on white water: whiter than on stone, for it throws back the whole sky with the sun
vec3 on_foam(float lit) {
    vec3 sun = less_orange(lit_rgb.rgb);
    sun = mix(sun, luminance(sun) * vec3(0.90, 0.98, 1.04), 0.65 * lit_rgb.w * smoothstep(0.32, 0.6, to_sun.z));
    vec3 shade = shade_rgb.rgb * 1.7 + 0.06; // in the shade it has the light of the sky, paler than stone shows it
    return mix(mix(shade, vec3(luminance(shade)) * vec3(0.92, 1.05, 1.30) * 1.5, 0.6 * lit_rgb.w), sun, lit);
}
// The pool's mirror lies whole only between the waves and away from the fall, in pieces longer across than deep: how much
// of it is seen at a place. local: from the lip, down the stream and to the left; r: from the line where the water lands
float pool_mirror(vec2 place, vec2 local, float r) {
    float calm = smoothstep(1.6, 4.2, r) * (1.0 - smoothstep(5.0, 6.6, local.x)), t = screen.w;
    if (calm <= 0.0) return 0.0;
    vec2 seen_at = vec2(dot(place, right.xy), dot(place, normalize(fwd.xy)));
    float piece = 0.6 * rough_at(seen_at * vec2(0.45, 2.1) + vec2(0.05, 0.10) * t, 6.0) + 0.4 * rough_at(seen_at * vec2(0.9, 4.7) - vec2(0.07, 0.16) * t, 6.0);
    return smoothstep(0.42, 0.52, piece) * calm;
}
float from_landing(vec2 local) { return length(vec2(local.x - 1.7, max(abs(local.y) - 2.0, 0.0))); }
