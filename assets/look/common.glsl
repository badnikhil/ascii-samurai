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
    ivec4 counts;       // spheres, bits of the tricks that are off, lamps, 1 where people keep the ground
    vec4 gusts;         // the way the wind blows; bin 0 along it, from the origin; bins to a metre
    vec4 over_mean[LOOK_GUST_BINS / 4]; // the wind on lines across that way, against its mean
    vec4 lamps[LOOK_LAMPS];     // from the origin; w: how strong
    vec4 wave;          // of the wind in the grass: how far along in the air the origin is, metres; -; lean, rad
    vec4 pond;          // its middle from the origin, half its size; 0: none
    vec4 lit_rgb;       // ground and grass in the light; w: 1 day, 0 night
    vec4 shade_rgb;     // and out of it; w: 1 when the lamps are lit
    vec4 air;           // how far the wind has carried what floats in it, modulo 8 LOOK_SEED_BOX_M
    vec4 fresh;         // the level of rivers and ponds of the land beside her, from the origin; y: 1 if there is any
};
uniform sampler2DArray uGlyphs;
uniform sampler2D uHeight;
uniform usampler2D uGround; // a GroundMaterial for each metre
uniform sampler2D uWater;   // look_land.h
uniform sampler2D uGrain;   // look_grain.h
uniform sampler2D uTuftMap, uTuftNear, uLean, uWind;
uniform sampler2DShadow uShadowNear, uShadowFar;

const int FILL = 0, LETTERS = 1, LIGHTS = 2, GRASS = 3, SHADOW = 4, CONTACT = 5, RIM = 6, GLOW = 7;
const int OUTLINE = 8, SEEDS = 9, FLOWERS = 10; // as in look_tricks.h
bool has(int trick) { return (counts.y & (1 << trick)) == 0; }

uint hash_u(uint x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
uint hash_at(ivec2 cell, uint salt) {
    return hash_u(uint(cell.x) * 0x9e3779b1u ^ hash_u(uint(cell.y) * 0x85ebca77u ^ salt));
}
float unit(uint bits) { return float(bits >> 8) * (1.0 / 16777216.0); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

float height_at(vec2 xy) {
    vec2 at = xy + origin.xy, size = vec2(textureSize(uHeight, 0));
    return texture(uHeight, (clamp(at, vec2(0.0), size - 1.0) + 0.5) / size).r - origin.z;
}
// the fresh water over a place: how deep, metres (below 0: the ground is higher); its way, m/s; 1 in a brook
vec4 water_at(vec2 xy) {
    vec2 size = vec2(textureSize(uWater, 0));
    return texture(uWater, (clamp(xy + origin.xy, vec2(0.0), size - 1.0) + 0.5) / size) * vec4(LOOK_DEEP_M, LOOK_FAST_MPS, LOOK_FAST_MPS, 1.0);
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
    return mix(1.0, lit, to_light.w);
}
// the sky that feet and stones hide from a place on the ground
float contact_at(vec3 pos, vec3 normal) {
    if (!has(CONTACT)) return 1.0;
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

// warm, and gone a few steps away
vec3 lamp_light(vec3 pos, vec3 normal) {
    float sum = 0.0;
    for (int i = 0; i < counts.z; i++) {
        vec3 way = lamps[i].xyz - pos;
        float far2 = dot(way, way), facing = dot(normal, way) / sqrt(far2 + 1e-4);
        sum += lamps[i].w * max(0.25 + 0.75 * facing, 0.0) / (far2 + 0.25) * exp(-far2 * 0.09);
    }
    return vec3(1.0, 0.43, 0.115) * sum * 2.4;
}
// 1 on the shore of the pond, less in the water
float pond_at(vec2 xy) {
    if (pond.z <= 0.0) return 9.0;
    vec2 at = (xy - pond.xy) / pond.zw;
    float turn = atan(at.y, at.x);
    return length(at) + 0.07 * sin(3.0 * turn + 1.0) + 0.04 * sin(5.0 * turn);
}
// In still water one sees what an eye below it would see: the same picture is drawn a second time
// from there, and the land has a hole where the pond is.
const float WATER_M = 0.05; // so deep under the land
uniform float uMirror;      // 1: this is that second picture
float water_z() { return pond.z > 0.0 ? height_at(pond.xy) - WATER_M : fresh.x; }
vec3 mirrored(vec3 pos) {
    if (uMirror > 0.0) {
        float z = water_z();
        pos.z = 2.0 * z - pos.z;
        pos.xy += right.xy * 0.018 * sin(pos.z * 17.0 + screen.w * 1.7);
    }
    return pos;
}
vec3 seen_from() { return uMirror > 0.0 ? vec3(eye.xy, 2.0 * water_z() - eye.z) : eye.xyz; }
float in_water() { return uMirror > 0.0 ? 0.55 : 1.0; }
#ifndef VERTEX
// whether a ripple has turned this row of the water away from what it mirrors, so that one sees the water
bool is_torn(float more) { // more: 0 as a wall, less: more whole
    if (uMirror == 0.0) return false;
    vec3 way = fwd.xyz + (right.xyz * (gl_FragCoord.x - 0.5 * screen.x) + up.xyz * (gl_FragCoord.y - 0.5 * screen.y)) / screen.z;
    vec2 at = eye.xy + way.xy * ((water_z() - eye.z) / way.z) + mod(origin.xy, 1024.0);
    float row = dot(at, normalize(fwd.xy)) / 0.075, own = unit(hash_u(uint(int(floor(row)) + 4096)));
    float open = sin(dot(at, right.xy) * (4.0 + 4.0 * own) + 40.0 * own + screen.w * (0.5 + 0.5 * own));
    return open > 0.62 - more + 0.9 * abs(fract(row) - 0.5);
}
#endif

// The light on the ground and the grass as a picture on black needs it: its colour is that of sun or moon,
// its strength runs only from shadow to light. The hour is told by the colour (look_light.c), not by the dark.
// How a place faces the light counts only as far as the light throws shadows: at dusk, when neither sun nor
// moon does, it changes from one to the other, and nobody may see that.
vec3 stage_of(vec3 pos, vec3 normal) {
    float faces = clamp(0.35 + 1.1 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = lit_at(pos, normal) * max(mix(lit_rgb.w, faces, to_light.w), sky.w);
    float open = contact_at(pos, normal);
    return mix(shade_rgb.rgb, lit_rgb.rgb, lit) * open + lamp_light(pos, normal) * mix(0.35, 1.0, open);
}

// paper by day: pale and warm, dim under the eaves
vec3 paper_by_day(vec3 stage) { return vec3(0.80, 0.63, 0.40) * (0.42 + 0.34 * stage); }
float lamps_left() { return mix(0.05, 1.0, shade_rgb.w); }

// She is lit like someone on a stage: by day and by night the brightest thing in the picture.
vec3 her_light(vec3 pos, vec3 normal, float open) {
    // by day her white stays white, with a breath of the hour
    vec3 tint = mix(vec3(0.90, 0.98, 1.10), mix(vec3(1.0), lit_rgb.rgb / luminance(lit_rgb.rgb), 0.30) * 1.55, lit_rgb.w);
    float key = mix(0.25, max(dot(normal, to_light.xyz), 0.0) * lit_at(pos, normal), to_light.w);
    // a lamp of her own over the left shoulder of whoever looks: the camera never turns, nor does it
    float side = max(dot(normal, normalize(cross(right.xyz, fwd.xyz) * 0.55 - right.xyz * 0.75 - fwd.xyz * 0.55)), 0.0);
    return tint * (0.10 + 0.55 * key + 1.65 * side) * open + 0.6 * lamp_light(pos, normal);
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
vec4 grain(vec2 place, float round_m) {
    float texel_px = length(eye.xy - her.xy) * 1.35 / screen.z * float(GRAIN_TEXELS) / round_m;
    return textureLod(uGrain, place / round_m, max(log2(texel_px), 0.0));
}
// The signs that make a surface: closely strewn over it, each at a place, a size and a turn of its own, one
// over the other. They lie still; it is the light on the surface that draws. x: ink, y: a number of the sign.
// dir: the way they lie, turn: how far they stray from it.
vec2 signs_on(vec2 at_m, float px_m, vec2 cell_m, vec2 dir, float turn, float share, uint salt, ivec4 set) {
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
        float ink = smoothstep(0.42 - sharp, 0.42 + sharp, textureLod(uGlyphs, vec3(in_, float(set[(more >> 3) & 3u])), log2(max(wide, 1.0))).r);
        if (ink > best.x) best = vec2(ink, unit(hash_u(more)));
    }
    return best;
}
#ifdef VERTEX
uniform vec4 uRing; // of the land: the middle from the origin; the size of a square; 1: with a hole
const int N = 64;
// a corner of the net that the land is drawn with; hole: a finer ring lies there
vec3 land_point(out bool hole) {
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
    // The finer ring inside may lie one square off the middle: this one goes on under its edge.
    ivec2 off = abs(at - N / 2);
    if (uRing.w > 0.0 && max(off.x, off.y) < N / 4) z -= 0.4 * uRing.z;
    hole = uRing.w > 0.0 && all(greaterThanEqual(from, ivec2(2 - N / 4))) && all(lessThan(from, ivec2(N / 4 - 2)));
    return vec3(xy, z);
}
#endif
