// the ground: letters that belong to places of the land
#ifdef VERTEX
uniform vec4 uRing; // the middle from the origin; the size of a square; 1: with a hole
uniform int uPass;
out vec3 vPos;
const int N = 64;
void main() {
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
    vPos = vec3(xy, z);
    gl_Position = (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(vPos, 1.0);
    bool hole = uRing.w > 0.0 && all(greaterThanEqual(from, ivec2(2 - N / 4))) && all(lessThan(from, ivec2(N / 4 - 2)));
    if (hole) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
#else
in vec3 vPos;
uniform int uPass;
out vec4 outColour;

// THE one place that says what colour the land is. Biomes, paths and beds come in here.
// aside: the grass is looked up this far off, so that a field ends in single letters.
vec3 ground_albedo(vec2 xy, float height, vec3 normal, vec2 aside, out float grassy) {
    float above_sea = height - origin.w, slope = length(normal.xy) / normal.z;
    vec2 at = xy + origin.xy;
    float patch_ = 0.5 + 0.25 * sin(at.x * 0.9 + 1.7 * sin(at.y * 0.37)) + 0.25 * sin(at.y * 1.1 + 1.3 * sin(at.x * 0.53));
    vec2 uv = (xy + aside - map.xy) / map.zw;
    vec4 tuft = textureLod(uTuftMap, uv, 0.0);
    grassy = tuft.r;
    vec3 earth = vec3(0.115, 0.078, 0.048) * (0.8 + 0.4 * patch_);
    vec3 sand = vec3(0.50, 0.38, 0.235), wet = vec3(0.17, 0.135, 0.10), rock = vec3(0.19, 0.19, 0.205);
    vec3 colour = earth;
    colour = mix(colour, sand, 1.0 - smoothstep(0.9, 1.4, above_sea));
    colour = mix(colour, wet, 1.0 - smoothstep(0.15, 0.32, above_sea));
    colour = mix(colour, rock, smoothstep(0.5, 0.7, slope));
    vec3 meadow = mix(vec3(0.050, 0.120, 0.030), vec3(0.105, 0.165, 0.035), clamp(tuft.g * 1.1, 0.0, 1.0));
    return mix(colour, meadow, smoothstep(0.1, 0.6, grassy));
}
// the same without the squares of the map: the mean of four places about a square apart
vec3 soil_at(vec3 pos, vec3 normal) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; i++) {
        float grassy;
        vec2 aside = vec2(i & 1, i >> 1) * 1.1 - 0.55;
        aside += 0.45 * sin(pos.yx * 2.3 + 1.7 * sin(pos.xy * 1.1) + float(i));
        sum += ground_albedo(pos.xy, pos.z, normal, aside, grassy);
    }
    return sum * 0.25;
}
const float UNDER_M = 22.0; // so far the ground has its own light in each pixel

void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    float far = length(vPos - eye.xyz);
    vec3 way = (eye.xyz - vPos) / far;
    // a letter of 9 x 18 pixels where the land faces the eye, in steps of two
    // seen flat, a row is squeezed: larger ones there
    float want = 15.0 * far / screen.z / sqrt(max(dot(way, normal_at(vPos.xy, 2.0)), 0.12));
    float size = exp2(ceil(log2(want / 0.06))) * 0.06;
    vec2 abs_xy = vPos.xy + mod(origin.xy, 1024.0);
    vec2 cell_m = has(SURFACE) ? vec2(0.55, 1.0) * size : vec2(1.0);
    vec2 grid = abs_xy / cell_m;
    if (!has(SURFACE)) grid = gl_FragCoord.xy / vec2(8.0, 16.0);
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), uint(size * 1000.0));
    vec2 centre = has(SURFACE) ? vPos.xy + (0.5 - at) * cell_m : vPos.xy;
    vec3 pos = vec3(centre, height_at(centre));
    vec3 normal = normal_at(centre, max(0.7, size));
    float grassy;
    vec2 aside = (vec2(unit(seed), unit(hash_u(seed))) - 0.5) * 2.2;
    vec3 colour = ground_albedo(centre, pos.z, normal, aside, grassy);
    float open = contact_at(pos, normal);
    vec3 light = light_on(pos, normal, open * mix(1.0, 0.55, grassy));
    float level = luminance(light) / max(luminance(direct.rgb + sky.rgb), 1e-4);
    float grain = unit(seed);
    float wave = 1.0;
    if (grassy > 0.3) {
        float lean = lean_of_wind(length(wind_at(centre)) * 0.62);
        wave = 0.75 + 0.75 * lean;
    }
    vec3 glyph = ramp_pick(3, pow(level, 0.7) * 0.86 * wave, (unit(hash_at(ivec2(floor(cell / vec2(5.0, 2.0))), 5u)) + grain) * 2.4 - 2.4);
    if (unit(hash_u(seed ^ 21u)) < 0.10) glyph = vec3(0.0); // gaps, or it looks woven
    vec2 in_letter = has(SURFACE) && fwd.y < 0.0 ? 1.0 - at : at; // upright for who looks south too
    float ink = has(LETTERS) ? ink_of(glyph, vec2(in_letter.x, 1.0 - in_letter.y)) : 0.0;
    vec3 seen = colour * light * wave * mix(1.0, 0.55, grassy);
    // the dark ground under the letters: its light is that of the pixel, so that a shadow has its shape
    // Far off nobody sees that, and it is the light of the letter.
    vec3 under = colour * light;
    if (far < UNDER_M) {
        vec3 own = soil_at(vPos, normal) * light_on(vPos, normal, contact_at(vPos, normal));
        under = mix(own, under, smoothstep(0.7 * UNDER_M, UNDER_M, far));
    }
    vec3 mass = has(FILL) ? under * 0.15 : vec3(0.0);
    // tiny in the distance: what is left of the letters is their mean
    float flat_ = smoothstep(0.35, 0.08, dot(way, normal)) * 0.6;
    vec3 out_ = mix(mass, seen * (0.80 + 0.35 * grain), mix(ink, 0.22, flat_));
    outColour = vec4(haze(out_, vPos), 1.0);
}
#endif
