// The wind over the land and the grass in it, for every program of the 3D picture; after common.glsl.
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

// What fire has left on the ground there. x: how black it is, 0..1; y: how much of it still glows
vec2 burnt_at(vec2 xy) {
    if (burns.x == 0.0) return vec2(0.0);
    vec2 place = xy + mod(origin.xy, 1024.0), frays = 0.13 * sin(place.yx * vec2(5.3, 6.1)) + 0.06 * sin(place * vec2(17.0, 15.0));
    vec2 uv = (xy + frays - awake.xy) / awake.zw;
    return any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) ? vec2(0.0) : textureLod(uRainOnLand, uv, 0.0).ba;
}
const vec3 GLOWING = vec3(2.1, 0.52, 0.05); // embers
// How much of what the ground was before is hidden under black soil and ash; burnt: of burnt_at
float burnt_hides(float burnt, vec2 xy) {
    if (burnt <= 0.0) return 0.0;
    vec2 place = xy + mod(origin.xy, 1024.0);
    float over = burnt + 0.9 * (rough_at(place, 3.1) - 0.5) + 0.7 * (rough_at(place, 0.9) - 0.5); // in rags at its edge
    return max(smoothstep(0.30, 0.40, over), step(0.3, over) * smoothstep(0.5, 0.9, burnt));
}
// Over what the ground is else: black soil under flakes of ash, and embers among them that breathe with the wind.
// xy: of the pixel, not of the cell, or the scar ends in squares
vec3 burnt_over(vec3 seen, vec2 xy, LandCell cell, vec3 light) {
    vec2 burnt = burnt_at(xy), place = xy + mod(origin.xy, 1024.0);
    float hides = burnt_hides(burnt.x, xy);
    if (hides <= 0.0) return seen;
    bool is_ash = chance(cell.own, 16u) < 0.45;
    float own = chance(cell.own, 24u), ink = land_ink(cell, one_of(is_ash ? FOUR(12, 94, 26, 7) : FOUR(3, 5, 26, 27), cell.own)); // , ~ : ' and # % : ;
    vec3 ground = mix(vec3(0.0022), is_ash ? vec3(0.20) * mix(0.08, 1.0, pow(own, 5.0)) : vec3(0.014) * (0.5 + own), ink) * mix(vec3(luminance(light)), light, 0.35);
    float breath = 0.65 + 0.35 * sin(screen.w * (1.5 + 2.5 * own) + 40.0 * own);
    if (is_ash) ground += GLOWING * ink * step(1.0 - 0.45 * burnt.y, fract(own * 7.3)) * breath; // they go out one by one
    return mix(seen, ground, hides);
}

// What kind of meadow it is. Share of the tufts that arch out of one foot; of their blades with a seed head;
// how much of the blades is gold and the low layer ink. A calm meadow: 0, 0, 0. All susuki: 1, 0.22, 0.
// Ink and gold: 1, 0, 0.6, with 420 blades on a tile (glr_grass.c).
const float ARCHING = 0.33, SEED_HEADS = 0.22, GOLD = 0.0;
const vec3 GOLDEN = vec3(1.42, 0.98, 0.38); // times a brightness
const float GRASS_ENDS_M = 66.0; // from the eye: look_grass.c draws blades to 70
// the colour of a meadow at a place of the world: soft areas some metres wide; w: how dense and light it is there
vec4 meadow_at(vec2 at) {
    float broad = 0.5 + 0.28 * sin(at.x * 0.43 + 1.9 * sin(at.y * 0.27 + 0.6)) + 0.22 * sin(at.y * 0.61 + 1.6 * sin(at.x * 0.35));
    float fine = 0.5 + 0.25 * sin(at.x * 1.7 + 1.5 * sin(at.y * 1.1)) + 0.25 * sin(at.y * 1.9 + 1.3 * sin(at.x * 1.3));
    float hue = clamp(0.5 + 0.30 * sin(at.x * 0.31 - at.y * 0.22 + 1.3 * sin(at.y * 0.4)) + 0.4 * (fine - 0.5), 0.0, 1.0);
    vec3 colour = mix(vec3(0.030, 0.150, 0.088), vec3(0.070, 0.190, 0.050), hue);
    colour *= mix(vec3(1.0), vec3(1.12, 1.05, 0.60), lit_rgb.w); // by day fresh, not mint
    colour = mix(luminance(colour) * mix(vec3(0.42, 1.06, 1.18), vec3(0.20, 1.27, 0.36), lit_rgb.w), colour, mix(0.30, 1.0, smoothstep(0.30, 0.85, horizon.w))); // in the dusk its green is deep and cool
    return vec4(colour, clamp(0.75 * broad + 0.25 * fine, 0.0, 1.0));
}
// Light on grass: nearly all of its colour, or the meadow stays green as at noon under a red sky
vec3 on_grass(vec3 light, float warm) { return mix(vec3(luminance(light)) * vec3(0.92, 1.03, 0.90), light, warm); }

// How much brighter or darker than the rest one blade or sign is; own: a number of it, 0..1. In a dim light few of them
// catch it and shine, and the others sink into the dark: with one light for all a meadow by the moon is one grey cloth.
vec3 west_on_tips() { return from_west(vec3(to_sun.xy, 0.0)); } // a dry tip is thin: it glows from whatever side one looks
float in_dusk() { return smoothstep(0.80, 0.44, horizon.w) * mix(0.60, 1.0, to_light.w); } // most by a moon, which has one direction
// Without the sun the light comes from the sky: from above one sees what faces it, from the side flanks that face half of it.
float flank() { return mix(mix(0.42, 1.0, clamp(-fwd.z / 0.70, 0.0, 1.0)), 1.0, smoothstep(0.62, 0.90, horizon.w)); }
float catches(float own, float by_day) { return mix(by_day, 0.05 + 15.0 * pow(own, 6.0), in_dusk()) * flank(); }

// A gust as light: the grass that bows on its crest shows the sky its pale side, before and behind it is darker.
float gust_light(float crest) { return (1.0 + 1.6 * max(crest, 0.0)) * mix(0.80, 1.0, smoothstep(-0.15, 0.25, crest)); }

// The low layer of a meadow: wherever grass grows a cell of the ground has a green sign in place of one of the soil. It thins
// out over half a metre into bare earth. a: how much ink is there; below 0: no such sign.
// slow: what changes over metres only, from slow_of() at the corners of the ground's mesh, or it is worked out
// anew in every pixel; stage: the light there (stage_of).
struct Slow { vec4 ground; float crest, clumps, drift, shade; };
Slow slow_of(vec2 xy) {
    vec2 at = xy + mod(origin.xy, 1024.0);
    return Slow(meadow_at(xy + origin.xy), wave_at(xy),
                0.5 + 0.27 * sin(at.x * 3.1 + 1.8 * sin(at.y * 2.3)) + 0.23 * sin(at.y * 3.7 + 1.6 * sin(at.x * 1.9 + 1.0)),
                0.5 + 0.28 * sin(at.x * 1.15 + 2.1 * sin(at.y * 0.83)) + 0.22 * sin(at.y * 1.43 + 1.7 * sin(at.x * 0.71)), 1.0);
}
// by the moon the signs, not the soil; whoever hands in lamplight too takes this out of it
float low_grass_gain(float lawn) { return mix(mix(8.0, 3.4, to_light.w) * mix(1.0, 0.32, lawn), 1.2, lit_rgb.w); }
float lawn_of(vec4 tuft) { return 1.0 - smoothstep(0.10, 0.40, tuft.g * 2.55); } // short: this layer is all there is
vec4 low_grass(vec2 xy, LandCell cell, Slow slow, vec3 stage) {
    const uint STROKES[2] = uint[](FOUR(15, 92, 12, 60), FOUR(86, 7, 15, 89)); // / | , \ and v ' / y
    const uint STUBS = FOUR(7, 7, 92, 12), CLOVER = FOUR(5, 6, 10, 6); // ' ' | , and % & * &
    const uint LETTERS_OF_GRASS = FOUR(86, 87, 89, 2); // v w y "
    const float INK = 1.4;
    uint more = hash_u(cell.own), most = hash_u(more);
    vec4 tuft = tuft_at(xy, (vec2(chance(more, 0u), chance(more, 8u)) - 0.5) * 0.9);
    if (chance(more, 16u) > smoothstep(0.05, 0.30, tuft.r) * step(0.004, tuft.g)) return vec4(-1.0);
    float lawn = lawn_of(tuft), cut = tuft.a > 0.0 ? 0.0 : smoothstep(0.12, 0.35, tuft.b); // where nothing lies, b is the share cut off
    bool is_stub = chance(more, 24u) < 0.65 * cut; // the light end of a cut blade, seen from above
    bool is_clover = !is_stub && cut < 0.5 && slow.drift > 0.70 && chance(most, 8u) < (slow.drift - 0.70) * 4.0 && lawn > 0.3;
    float own = chance(most, 16u);
    vec3 colour = slow.ground.rgb * min(catches(own, mix(0.60, 1.40, own)), 2.0); // no single one shines out of the ground
    if (is_clover) colour = slow.ground.rgb * vec3(0.72, 0.80, 0.80) * mix(0.6, 1.3, own);
    if (is_stub) colour = vec3(0.52, 0.62, 0.31) * mix(0.55, 1.15, own); // the pale inside of the stems
    else colour = mix(colour, luminance(colour) * vec3(0.42, 1.10, 0.95), GOLD) * mix(1.0, 0.12, cut) * mix(0.55, 1.35, slow.ground.w) * mix(0.50, 1.50, slow.clumps) * mix(0.55, 1.20, lawn) * mix(1.0, gust_light(slow.crest), mix(0.5, 1.0, lawn));
    // the wind slants the signs, as in italics
    float wind = clamp(dot(gusts.xy, right.xy), -1.0, 1.0) * (0.12 + 0.45 * max(slow.crest, 0.0));
    cell.at.x += is_clover ? 0.0 : wind * (cell.at.y - 0.7);
    // here and there a tuft of plain letters, for whoever looks twice: larger than the strokes round them
    bool is_letter = !is_stub && !is_clover && lawn > 0.3 && slow.clumps > 0.60 && chance(hash_u(most), 0u) < 0.40;
    float glyph = one_of(is_letter ? LETTERS_OF_GRASS : is_stub ? STUBS : is_clover ? CLOVER : STROKES[most >> 2 & 1u], most);
    float smaller = is_letter ? 1.1 : mix(1.3, 1.7, own); // than its cell, so it has room to lie anywhere in it
    cell.at = 0.5 + smaller * (cell.at - 0.5) + (smaller - 1.0) * vec2(1.0, 0.72) * (vec2(chance(most, 0u), chance(most, 24u)) - 0.5);
    float ink = land_ink(cell, glyph);
    vec3 light = stage * mix(0.45, 1.0, IS_LIGHT ? slow.shade : stand_shade(xy, 0.05));
    vec3 tips = luminance(colour) * 0.55 * (1.0 - 0.7 * lawn) * west_on_tips(); // short grass has hardly any
    return vec4((colour * (on_grass(light, 0.80) * low_grass_gain(lawn) + 0.12 * horizon.w) + tips) * INK, ink);
}
