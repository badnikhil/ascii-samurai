// shared by every program of the 3D picture. Places are metres from Frame.origin, z up.
layout(std140) uniform Frame {
    mat4 to_screen;
    mat4 to_shadow[2];  // near her, and far
    vec4 eye, right, up, fwd;
    vec4 origin;        // w: height of the sea from there
    vec4 her;           // her feet; w: 1 when she is there
    vec4 to_light;      // w: how strong the shadows are
    vec4 direct;        // w: 1 day, 0 night
    vec4 sky;
    vec4 horizon;       // w: how much of sun, moon and stars the clouds let through
    vec4 zenith, glow_rgb;
    vec4 to_sun, to_moon;
    vec4 awake;         // the awake grass: its south-west corner from the origin, its size, metres
    vec4 map;           // the same for the whole land
    vec4 wind;          // node 0 from the origin; the mean wind
    vec4 screen;        // width, height, pixels per metre at 1 m, seconds
    vec4 spheres[16];
    ivec4 counts;       // spheres, bits of the tricks that are off
    vec4 gusts;         // the way the wind blows; bin 0 along it, from the origin; bins to a metre
    vec4 over_mean[32]; // the wind on lines across that way, against its mean
};
uniform sampler2DArray uGlyphs;
uniform sampler2D uHeight;
uniform sampler2D uTuftMap, uTuftNear, uLean, uWind;
uniform sampler2DShadow uShadowNear, uShadowFar;

const int FILL = 0, LETTERS = 1, DEEP = 2, LIGHTS = 3, GRASS = 4, SHADOW = 5, CONTACT = 6, RIM = 7;
const int HAZE = 8, GLOW = 9, OUTLINE = 10, SEEDS = 11, FLOWERS = 12, SURFACE = 13;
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
vec3 normal_at(vec2 xy, float step_m) {
    float dx = height_at(xy + vec2(step_m, 0.0)) - height_at(xy - vec2(step_m, 0.0));
    float dy = height_at(xy + vec2(0.0, step_m)) - height_at(xy - vec2(0.0, step_m));
    return normalize(vec3(-dx, -dy, 2.0 * step_m));
}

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
// A stage light, not a true one: in the dark she is brighter than the land round her, by day not at all.
float stage_light(bool is_hers) {
    return is_hers ? mix(5.0, 1.0, smoothstep(0.25, 1.8, luminance(direct.rgb + sky.rgb))) : 1.0;
}
vec3 light_on(vec3 pos, vec3 normal, float open) {
    float facing = max(dot(normal, to_light.xyz), 0.0);
    float lit = facing > 0.0 ? lit_at(pos, normal) : 0.0;
    float above = 0.5 + 0.5 * normal.z;
    return direct.rgb * facing * lit + sky.rgb * open * mix(0.35, 1.0, above);
}

// The light on the ground and the grass as a picture on black needs it: its colour is that of sun or moon,
// its strength runs only from shadow to light. Night is told by the colour, not by the dark.
vec3 stage_of(vec3 pos, vec3 normal) {
    vec3 all_ = direct.rgb + sky.rgb;
    vec3 tint = mix(vec3(0.80, 0.98, 1.06), all_ / max(luminance(all_), 1e-4), direct.w);
    float lit = lit_at(pos, normal) * clamp(0.35 + 1.1 * dot(normal, to_light.xyz), 0.0, 1.0);
    float open = contact_at(pos, normal);
    return tint * mix(0.05, 1.0, lit) * open * mix(0.85, 1.0, direct.w);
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
vec3 haze(vec3 colour, vec3 pos) {
    if (!has(HAZE)) return colour;
    vec3 way = pos - eye.xyz;
    float far = length(way);
    float thick = 1.0 - exp(-pow(far / 260.0, 1.15));
    // the far land stays darker than the sky, so that its edge is seen
    return mix(colour, sky_colour(vec3(way.xy / far, 0.0)) * vec3(0.34, 0.42, 0.52), thick);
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

// how much of a glyph's cell is ink there; at: 0..1 right and down
// Never inside an `if` that differs from pixel to pixel: the card takes the size of the letter from
// the pixels next to this one, which would then have none.
float ink_at(float glyph, vec2 at) {
    float ink = texture(uGlyphs, vec3(at, glyph)).r;
    float sharp = clamp(fwidth(ink) * 0.7, 0.08, 0.5);
    return smoothstep(0.42 - sharp, 0.42 + sharp, ink);
}
