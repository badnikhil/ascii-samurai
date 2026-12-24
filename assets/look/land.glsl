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
const float ROW_M = 0.104, COL_M = 0.054; // of the letters, as the eye sees them
const float PAVING_BY_DAY = 0.62; // how bright its marks are by day: a floor, and she stands on it
const float PUDDLE_MM = 1.4; // less than this is wet ground
const vec3 BLACK = vec3(0.0009, 0.0010, 0.0018);

void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    // The rows run across the picture and lie on the land: the camera never turns, so they stand still
    // under her feet and are upright letters all the same.
    vec2 across = right.xy, ahead = normalize(fwd.xy);
    float size = exp2(max(ceil(log2(length(eye.xyz - her.xyz) * screen.y / screen.z / 9.0)), 0.0));
    vec2 cell_m = vec2(COL_M, ROW_M / max(-fwd.z, 0.2)) * size;
    vec2 abs_xy = vPos.xy + mod(origin.xy, 1024.0);
    vec2 grid = vec2(dot(abs_xy, across), dot(abs_xy, ahead)) / cell_m;
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 77u);
    vec2 aside = (0.5 - at) * cell_m;
    vec2 centre = vPos.xy + across * aside.x + ahead * aside.y;
    vec3 pos = vec3(centre, height_at(centre)), normal = normal_at(centre, 0.7);
    float grassy;
    vec3 earth = ground_albedo(centre, pos.z, normal, (vec2(unit(seed), unit(hash_u(seed))) - 0.5) * 0.4, grassy);
    // muted: a lavender grey with a breath of the earth's own colour
    vec3 colour = mix(vec3(0.40, 0.38, 0.52), earth / max(luminance(earth), 0.02) * 0.30, 0.22);
    vec3 stage = stage_of(pos, normal) * mix(0.25, 1.0, stand_shade(centre, 0.0));
    float lit = luminance(stage);
    vec2 patch_at = centre + origin.xy;
    float patch_ = 0.5 + 0.25 * sin(patch_at.x * 1.9 + 1.7 * sin(patch_at.y * 0.9)) + 0.25 * sin(patch_at.y * 2.3 + 1.3 * sin(patch_at.x * 1.1));
    float level = clamp(lit * (0.62 + 0.45 * patch_) + 0.30 * (unit(seed) - 0.5), 0.0, 0.999);
    const int MARKS[10] = int[](94, 27, 29, 94, 11, 29, 28, 30, 11, 29); // ~ ; = ~ + = < > + =
    float glyph = float(MARKS[int(level * 10.0)]); // every cell has its letter; the light dims it
    bool is_wild = counts.w == 0; // calm and dark, a dot here and there
    if (is_wild) glyph = unit(hash_u(seed ^ 3u)) > 0.10 ? 0.0 : (seed & 3u) == 0u ? 7.0 : 14.0; // ' .
    vec2 in_letter = vec2(at.x, (1.0 - at.y - 0.14) / 0.72); // black between the rows
    float ink = ink_at(glyph, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
    ink *= 1.0 - step(0.35, grassy); // the grass stands on black
    vec2 water = water_at(vPos.xy);
    float shore = pond_at(vPos.xy);
    if (shore < 1.0) { // only the marks on the water are land; between them one looks through
        float row = floor(grid.y * 1.0), drift = grid.x * 0.8 + 0.35 * sin(screen.w * 0.6 + row);
        uint mark = hash_at(ivec2(floor(drift), row), 9u);
        float wet = ink_at(94.0, clamp(vec2(fract(drift), in_letter.y), 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
        bool is_edge = shore > 0.955;
        if (wet < 0.5 || unit(mark) > (is_edge ? 0.75 : 0.055)) discard;
        outColour = vec4(vec3(0.10, 0.17, 0.30) * (is_edge ? 0.9 : 0.6) + lamp_light(pos, normal) * 0.25, 1.0);
        return;
    }
    if (water.y > PUDDLE_MM) { // as in the pond: what stands round it is seen between the marks
        float row = floor(grid.y), drift = grid.x * 0.8 + 0.7 * sin(screen.w * 0.9 + row * 1.7) + 0.3 * sin(screen.w * 2.3 + row);
        uint mark = hash_at(ivec2(floor(drift), row), 9u);
        // bands of light that go over it, broken into signs
        vec2 there = centre + mod(origin.xy, 1024.0);
        float swell = 0.5 + 0.3 * sin(dot(there, vec2(2.9, 5.3)) + screen.w * 1.5) + 0.3 * sin(dot(there, vec2(-4.1, 3.7)) - screen.w * 1.1);
        bool is_rim = water.y < PUDDLE_MM + 0.9;
        float shows = is_rim ? 0.9 : mix(0.10, 0.85, smoothstep(0.25, 0.9, swell));
        const float WAVES[4] = float[](94.0, 13.0, 29.0, 94.0); // ~ - = ~
        float line = ink_at(is_rim ? 94.0 : WAVES[mark & 3u], clamp(vec2(fract(drift), in_letter.y), 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
        vec3 way = normalize(vPos - eye.xyz);
        way.z = -way.z;
        vec3 sky_there = sky_colour(way);
        sky_there *= mix(0.34, 0.95, lit_rgb.w) / max(luminance(sky_there), 0.01);
        sky_there = mix(vec3(0.20, 0.34, 0.62), sky_there, lit_rgb.w);
        vec3 seen = sky_there * (is_rim ? 0.55 : 0.45 + 0.55 * swell) + lamps_mirrored(vPos, 1.0) * 3.0;
        if (line < 0.35 || unit(hash_u(mark)) > shows) discard;
        outColour = vec4(seen, 1.0);
        return;
    }
    colour *= mix(1.0, 0.55, water.x);
    colour += water.x * lamps_mirrored(pos, 0.0) * 1.8 / max(stage * mix(0.75, 1.35, level) + 0.14, 0.05);
    outColour = vec4(BLACK + colour * (stage * mix(0.75, 1.35, level) + 0.14) * ink * mix(PAVING_BY_DAY, 1.0, shade_rgb.w), 1.0);
}
#endif
