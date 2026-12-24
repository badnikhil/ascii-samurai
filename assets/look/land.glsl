// the ground: letters that belong to places of the land
#ifdef VERTEX
uniform vec4 uRing; // the middle from the origin; the size of a square; 1: with a hole
uniform int uPass;
out vec3 vPos;
out float vUnder; // so far under the finer ring
out vec4 vGround; // the parts of Slow
out vec3 vSlow;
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
    // The finer ring inside may lie one square off the middle: this one goes on under its edge. It dips only
    // where it is covered: a dip that shows lies in its own shadow when the sun is low.
    ivec2 off = abs(at - N / 2);
    vUnder = uRing.w > 0.0 && max(off.x, off.y) < N / 4 - 1 ? 0.4 * uRing.z : 0.0;
    z -= vUnder;
    vPos = vec3(xy, z);
    vGround = vec4(0.0); vSlow = vec3(0.0);
    if (uPass == 0 && counts.w == 0) {
        Slow slow = slow_of(xy);
        vGround = slow.ground; vSlow = vec3(slow.crest, slow.clumps, slow.drift);
    }
    gl_Position = (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(vPos, 1.0);
    bool hole = uRing.w > 0.0 && all(greaterThanEqual(from, ivec2(2 - N / 4))) && all(lessThan(from, ivec2(N / 4 - 2)));
    if (hole) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
#else
in vec3 vPos;
in float vUnder;
in vec4 vGround;
in vec3 vSlow;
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
const vec3 BLACK = vec3(0.0009, 0.0010, 0.0018);

// The wild ground: a dark soil without cells, green under grass, and on it signs so close that no void is left.
vec3 meadow_ground(float wet) {
    ivec2 size = textureSize(uTuftMap, 0); // between its cells the map is made smooth here, or one sees them
    vec2 cells = (vPos.xy - map.xy) / map.zw * vec2(size) - 0.5, on = smoothstep(0.0, 1.0, fract(cells));
    vec4 grows; // at the four cells round this place
    for (int i = 0; i < 4; i++) grows[i] = smoothstep(0.02, 0.30, texelFetch(uTuftMap, clamp(ivec2(floor(cells)) + ivec2(i & 1, i >> 1), ivec2(0), size - 1), 0).r);
    float grown = mix(mix(grows.x, grows.y, on.x), mix(grows.z, grows.w, on.x), on.y), grassy;
    vec3 normal = normal_at(vPos.xy, 0.7), light = stage_of(vPos, normal);
    vec3 earth = ground_albedo(vPos.xy, vPos.z, normal, vec2(0.0), grassy);
    vec3 soil = mix(vec3(0.0080, 0.0078, 0.0058), vec3(0.0045, 0.0115, 0.0050) * mix(0.6, 1.3, vGround.w), grown);
    soil *= on_grass(light, 0.35) * mix(1.0, 0.6, grown) + 0.16;
    vec4 low = low_grass(vPos, Slow(vGround, vSlow.x, vSlow.y, vSlow.z), light, mix(earth, vec3(luminance(earth)), 0.45) * 0.8);
    if (wet > 0.0) { // it shows between stubble as on bare ground
        vec4 here = tuft_at(vPos.xy, vec2(0.0));
        if (here.a == 0.0) grown *= 1.0 - smoothstep(0.12, 0.35, here.b); // as in low_grass
    }
    return BLACK + mix(soil, low.rgb, low.a) * mix(1.0, 0.55, wet * (1.0 - grown));
}
void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    if (vUnder > 0.0 && flood.y > 0.0) { // seen through a puddle of the ring above, where the water belongs
        vec3 up_ = eye.xyz - vPos;
        if (puddle_at(vPos.xy + up_.xy * (vUnder / up_.z)) > 0.0) discard;
    }
    vec2 water = rain_on(vPos.xy), along = vPos.xy + mod(origin.xy, 1024.0);
    float puddle = water.y, px_m = length(vPos - eye.xyz) / screen.z;
    float in_m = puddle / max(length(vec2(dFdx(puddle), dFdy(puddle))), 1e-5) * px_m; // so far from the edge
    // the rim catches the light in some places and is lost in others
    float caught = smoothstep(0.40, 0.85, 0.5 + 0.3 * sin(dot(along, vec2(3.1, 1.7)) + 1.3 * sin(along.y * 2.3)) + 0.2 * sin(dot(along, vec2(-2.3, 4.9))));
    if (puddle > 0.0) { // a hole too, for pond.glsl
        float rim = caught * (1.0 - smoothstep(0.0, 0.06, in_m));
        if (rim < 0.02) discard;
        vec3 light = mix(vec3(0.05, 0.08, 0.13), vec3(0.17, 0.21, 0.25), lit_rgb.w) + lamps_mirrored(vPos, 0.6) * 0.5;
        outColour = vec4(puddle_body() + light * rim, 1.0);
        return;
    }
    float band = water.x * 0.75 * smoothstep(-0.30, 0.0, in_m) * (1.0 - 0.4 * caught); // soaked: darkest where the water begins
    if (counts.w == 0 && pond_at(vPos.xy) >= 1.0) { outColour = vec4(meadow_ground(water.x), 1.0); return; }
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
    // calm and dark, a dot here and there
    float glyph = unit(hash_u(seed ^ 3u)) > 0.10 ? 0.0 : (seed & 3u) == 0u ? 7.0 : 14.0; // ' .
    vec2 in_letter = vec2(at.x, (1.0 - at.y - 0.14) / 0.72); // black between the rows
    float ink = ink_at(glyph, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
    ink *= 1.0 - step(0.35, grassy); // the grass stands on black
    if (pond_at(vPos.xy) < 1.0) discard; // pond.glsl
    vec3 gleam = water.x == 0.0 ? vec3(0.0) : water.x * lamps_mirrored(pos, 0.0); // wet earth is dark, and shines towards a lamp
    if (counts.w != 0) { // trodden earth, browner and lighter than the water: crumbs, moss in drifts, fallen needles
        uint kind_ = seed ^ 23u;
        float moss = smoothstep(0.52, 0.80, patch_ + 0.35 * (unit(seed) - 0.5)), open = 0.0;
        for (int i = 0; i < 4; i++) { // the map knows cells only: a frayed edge out of four looks at it
            vec2 look = vec2(float(i & 1), float(i >> 1)) * 0.7 - 0.35 + 0.22 * sin(patch_at.yx * vec2(5.3, 4.1) + float(i));
            open += 0.25 - 0.25 * smoothstep(0.05, 0.6, textureLod(uTuftMap, (vPos.xy + look - map.xy) / map.zw, 0.0).r);
        }
        float bare = step(0.5, open + 0.5 * (unit(hash_u(kind_)) - 0.5));
        uint kind = hash_u(seed ^ 11u);
        bool is_needle = unit(kind) < 0.10 && moss < 0.5;
        float crumb = float(moss > 0.5 ? int[](2, 5, 7, 2)[kind >> 9 & 3u] : is_needle ? int[](15, 60, 13, 15)[kind >> 9 & 3u] : int[](14, 26, 7, 14, 12, 14, 27, 26)[kind >> 9 & 7u]); // " % ' "   / \ - /   . : ' . , . ; :
        vec3 what = moss > 0.5 ? vec3(0.050, 0.098, 0.030) : is_needle ? vec3(0.21, 0.115, 0.045) : vec3(0.120, 0.082, 0.052);
        float mark = ink_at(crumb, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5) * bare;
        // the soil itself has no cells: its drifts and shadows run smoothly under the signs
        vec2 here = vPos.xy + origin.xy;
        float drift = 0.5 + 0.25 * sin(here.x * 1.9 + 1.7 * sin(here.y * 0.9)) + 0.25 * sin(here.y * 2.3 + 1.3 * sin(here.x * 1.1));
        vec3 soil = mix(vec3(0.0105, 0.0070, 0.0046), vec3(0.0055, 0.0090, 0.0044), smoothstep(0.50, 0.80, drift)) * mix(0.40, 1.0, smoothstep(0.1, 0.9, open)); // under the grass it goes on, darker
        float by_day = mix(0.55, 1.0, shade_rgb.w);
        vec3 fall = stage * by_day + 0.16, fall_here = stage_of(vPos, normal) * mix(0.25, 1.0, stand_shade(vPos.xy, 0.0)) * by_day + 0.16;
        float dark = mix(1.0, 0.55, water.x) * (1.0 - band);
        outColour = vec4(BLACK + (soil * fall_here + what * mark * (0.45 + 0.55 * unit(hash_u(kind))) * fall) * dark + gleam * (0.02 + 0.5 * mark), 1.0);
        return;
    }
    colour *= mix(1.0, 0.55, water.x) * (1.0 - band);
    colour += gleam * 1.8 / max(stage * mix(0.75, 1.35, level) + 0.14, 0.05);
    outColour = vec4(BLACK + colour * (stage * mix(0.75, 1.35, level) + 0.14) * ink * mix(PAVING_BY_DAY, 1.0, shade_rgb.w), 1.0);
}
#endif
