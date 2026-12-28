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
// Over what the ground is else: black soil under flakes of ash, and embers among them that breathe with the wind
vec3 burnt_over(vec3 seen, vec2 xy, float px_m, vec3 light) {
    vec2 burnt = burnt_at(xy), place = xy + mod(origin.xy, 1024.0);
    float hides = burnt_hides(burnt.x, xy);
    if (hides <= 0.0) return seen;
    vec2 net = vec2(0.050, 0.062) * coarse_at(px_m);
    vec2 soot = signs_on(place + 0.4, px_m, net * 1.3, vec2(0.91, -0.42), 2.0, 0.95, 43u, FOUR(3, 5, 26, 14)); // # % : .
    vec2 ash = signs_on(place, px_m, net, vec2(1.0, 0.0), 6.28, 0.55, 41u, FOUR(12, 94, 14, 7)); // , ~ . '
    vec3 black = vec3(0.011) * (0.2 + soot.x * (0.5 + soot.y)), grey = vec3(0.17) * mix(0.08, 1.0, pow(ash.y, 5.0));
    vec3 ground = mix(black, grey, ash.x) * mix(vec3(luminance(light)), light, 0.35);
    float breath = 0.65 + 0.35 * sin(screen.w * (1.5 + 2.5 * ash.y) + 40.0 * ash.y);
    ground += GLOWING * ash.x * step(1.0 - 0.45 * burnt.y, fract(ash.y * 7.3)) * breath; // they go out one by one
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

mat2 turned(float by) { return mat2(cos(by), sin(by), -sin(by), cos(by)); }
// The low layer of a meadow: small dark signs wherever grass grows, each whole in a cell of its own. The nets
// of cells lie turned against each other and the signs are turned, shifted and of any size: the eye finds no
// rows. a: ink. Whoever draws the ground lays this over it; it thins out over half a metre into bare earth.
// slow: what changes over metres only, from slow_of() at the corners of the ground's mesh, or it is worked out
// anew in every pixel; stage: the light there (stage_of); earth: the colour of bare ground between, black: none is drawn.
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
vec4 low_grass(vec3 pos, Slow slow, vec3 stage, vec3 earth) {
    const float CELL_M[4] = float[](0.054, 0.046, 0.066, 0.029), TURN[4] = float[](0.38, -0.61, 1.02, 0.17);
    const uint STROKES[2] = uint[](FOUR(15, 92, 12, 60), FOUR(86, 7, 15, 89)); // / | , \ and v ' / y
    const uint EARTH[2] = uint[](FOUR(94, 14, 26, 29), FOUR(94, 12, 13, 27)); // ~ . : = and ~ , - ;
    const uint STUBS = FOUR(7, 7, 92, 12), CLOVER = FOUR(5, 6, 10, 6); // ' ' | , and % & * &
    float off_m = eye.w, flat_ = max(-fwd.z, 0.2);
    float size = exp2(max(ceil(log2(off_m * screen.y / screen.z / 9.0)), 0.0));
    float near = 1.0 - smoothstep(9.0, 16.0, off_m); // close by there is a fourth net, of fine signs
    vec2 world = pos.xy + mod(origin.xy, 1024.0), across = right.xy, ahead = normalize(fwd.xy);
    vec4 here = tuft_at(pos.xy, vec2(0.0));
    vec4 ground = slow.ground;
    float crest = slow.crest, clumps = slow.clumps, drift = slow.drift, lawn = lawn_of(here);
    vec3 light = stage * mix(0.45, 1.0, (IS_LIGHT ? slow.shade : stand_shade(pos.xy, 0.05)));
    vec3 lit = on_grass(light, 0.80) * low_grass_gain(lawn) + 0.12 * horizon.w;
    vec3 tips = 0.55 * (1.0 - 0.7 * lawn) * west_on_tips(); // short grass has hardly any
    float cut = here.a > 0.0 ? 0.0 : smoothstep(0.12, 0.35, here.b); // where nothing lies, b is the share cut off
    float level = mix(0.55, 1.35, ground.w) * mix(0.50, 1.50, clumps) * mix(0.55, 1.20, lawn) * mix(1.0, gust_light(crest), mix(0.5, 1.0, lawn));
    float wind = clamp(dot(gusts.xy, across), -1.0, 1.0) * (0.12 + 0.45 * max(crest, 0.0));
    float px_per_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1);
    vec2 seen = vec2(dot(world, across), dot(world, ahead) * flat_);
    vec4 sum = vec4(0.0);
    // the light picture: two nets, and their signs fill the cells
    for (int i = IS_LIGHT ? 1 : near > 0.0 ? -1 : 0; i < 3; i++) {
        int net = i < 0 ? 3 : i; // the fine one lies under the others
        float cell_m = CELL_M[net] * size;
        vec2 grid = turned(TURN[net]) * seen / cell_m;
        grid.x += unit(hash_at(ivec2(int(floor(grid.y)), net), 71u)); // each row begins elsewhere: from afar the cells were a woven cloth
        vec2 cell = floor(grid);
        uint seed = hash_at(ivec2(cell), 77u + 13u * uint(net)), more = hash_u(seed), most = hash_u(more);
        // when time is short the darker net goes, sign by sign; each fades before it is left out
        float stays = net != 1 ? 1.0 : clamp((quality[QUALITY_SMALL] * 1.15 - chance(seed, 16u)) / 0.15, 0.0, 1.0);
        if (stays <= 0.0) continue;
        vec2 from = (grid - cell - 0.5) * turned(TURN[net]); // off the middle of the cell, upright again
        vec2 centre = pos.xy - (across * from.x + ahead * from.y / flat_) * cell_m;
        vec4 tuft = tuft_at(centre, (vec2(chance(more, 0u), chance(more, 8u)) - 0.5) * 0.9);
        bool is_bare = chance(more, 16u) > smoothstep(0.02, 0.18, tuft.r) * step(0.004, tuft.g);
        if (is_bare && (earth.r <= 0.0 || net == 0)) continue;
        float big = mix(IS_LIGHT ? 0.85 : 0.60, 1.0, chance(seed, 0u));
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
        ink *= net == 3 ? near : stays;
        vec3 colour = is_bare ? earth * mix(0.45, 1.3, chance(most, 16u)) : is_clover ? ground.rgb * vec3(0.72, 0.80, 0.80) * mix(0.6, 1.3, chance(most, 16u)) : ground.rgb * catches(chance(most, 16u), mix(0.45, 1.40, chance(most, 16u)));
        if (is_stub) colour = mix(vec3(0.52, 0.62, 0.31), ground.rgb * 1.5, 0.5 * near) * mix(0.55, 1.15, chance(most, 16u)); // the pale inside of the stems
        else if (!is_bare) colour = mix(colour, luminance(colour) * vec3(0.42, 1.10, 0.95), GOLD) * level * mix(1.0, 0.12, cut) * (net == 3 ? 0.50 : net == 0 ? 0.65 : 1.0) * (0.85 + 0.5 * from.y);
        sum = mix(sum, vec4(is_bare ? colour * (on_grass(light, 0.80) + 0.12 * horizon.w) : colour * lit + luminance(colour) * tips, 1.0), ink);
    }
    return vec4(sum.rgb / max(sum.a, 1e-3), sum.a);
}
