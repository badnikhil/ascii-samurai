// Water that stands in the wild land, for wild_land.glsl; after common.glsl.
vec2 to_world(vec2 xy) { return xy + mod(origin.xy, 1024.0); }
float swell_over(vec2 at, float t) { // 0..1, slow: as on the pond of the lane, and breaths of wind that wander over it
    float air_ = rough_at(at * vec2(0.7, 1.0) + vec2(-0.20, 0.13) * t, 57.0) - 0.5, airs = rough_at(at + vec2(-0.31, 0.10) * t, 23.0) - 0.5;
    at += 0.9 * vec2(airs, air_);
    return 0.51 + 0.75 * air_ + 0.35 * airs + 0.16 * sin(dot(at, vec2(2.1, 3.7)) - t * 0.9) + 0.12 * sin(dot(at, vec2(-3.3, 5.1)) - t * 1.3) + 0.07 * sin(dot(at, vec2(6.7, 2.3)) - t * 1.7);
}
// a sign in its cell, 0..1 right and up. The size is told: inside a branch the card cannot find it.
float sign_ink(float glyph, vec2 at, float cell_px) {
    if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return 0.0;
    return smoothstep(0.10, 0.44, textureLod(uGlyphs, vec3(at.x, 1.0 - at.y, glyph), max(log2(24.0 / cell_px), 0.0)).r);
}
// Water that stands, drawn as pond.glsl draws that of the lane: an even dark body, on it signs that keep their
// cell and only change their light. top: where the eye meets it; deep: metres of water there
vec3 still_water(vec2 top, float z, float deep, vec3 bed, float px_m) {
    vec2 CELL_M = vec2(0.066, 0.118) * exp2(max(ceil(log2(px_m / 0.0125)), 0.0)); // from far away larger ones
    vec2 across = right.xy, ahead = normalize(fwd.xy), place = to_world(top);
    vec2 grid = vec2(dot(place, across), dot(place, ahead)) / CELL_M;
    // no ruled lines: the rows bend, each begins elsewhere, and a sign lies a little above or below its row
    grid.y += 1.1 * sin(dot(place, vec2(1.15, 0.50))) + 0.8 * sin(dot(place, vec2(-1.95, 1.10)) + 1.7) + 0.4 * sin(dot(place, vec2(3.70, 0.90)));
    grid.x += 31.0 * unit(hash_u(uint(int(floor(grid.y)))));
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 91u), more = hash_u(seed);
    vec2 off = (0.5 - at) * CELL_M, centre = top + across * off.x + ahead * off.y;
    vec3 way = normalize(vec3(centre, z) - eye.xyz), from = vec3(way.xy, -way.z);
    float wave = swell_over(place + across * off.x + ahead * off.y, screen.w), night = 1.0 - direct.w, cell_px = CELL_M.x / px_m;
    vec3 heaven = sky_colour(from);
    heaven = mix(heaven / max(luminance(heaven), 1e-3), vec3(0.62, 1.12, 0.98), 0.70) * mix(0.016, 0.052, direct.w);
    float middle = smoothstep(0.05, 0.9, deep), bottom = smoothstep(0.34, 0.03, deep);
    vec3 dark = vec3(0.0022, 0.0085, 0.0095) * mix(0.6, 1.5, direct.w) * mix(1.5, 0.75, middle);
    vec3 body = mix(dark + heaven * 0.09, bed * 0.22, bottom * 0.7);
    float glyph = one_of((seed & 4u) == 0u ? FOUR(94, 13, 94, 29) : FOUR(94, 14, 13, 94), seed); // ~ - ~ = ~ . - ~
    float light = 0.20 + mix(0.55, 1.5 * wave * wave, direct.w) * (0.6 + 0.8 * unit(hash_u(seed ^ 3u)));
    float crest = smoothstep(0.76, 0.92, wave + 0.10 * unit(more));
    crest = max(crest, ring_round_her(centre, z));
    vec3 sign_ = (dark * 1.6 + heaven) * light + heaven * mix(vec3(2.6), 3.0 * lit_rgb.rgb / max(luminance(lit_rgb.rgb), 1e-3), 0.85 * lit_rgb.w) * crest; // a low sun gilds the crests
    bottom *= 1.0 - 0.5 * crest;
    if (unit(hash_u(more)) < bottom * 0.8) { glyph = one_of(FOUR(79, 14, 79, 26), more); sign_ = mix(sign_, bed * 1.3, bottom); } // o . o :
    at.y += 0.45 * (unit(hash_u(seed ^ 21u)) - 0.5);
    float ink = sign_ink(glyph, at, cell_px);
    float between = sign_ink(94.0, vec2(fract(grid.x + 0.37), fract(grid.y + 0.5)), cell_px) * (1.0 - ink) * (1.0 - bottom);
    // stars stand still in the picture; the swell puts them out and lights them again
    const float SKY_CELLS = 40.0;
    vec2 heaven_at = (top - eye.xy) / (eye.z - z) * SKY_CELLS;
    uint star = hash_at(ivec2(floor(heaven_at)), 7u);
    vec2 in_star = (fract(heaven_at) - 0.3 - 0.4 * vec2(unit(hash_u(star ^ 1u)), unit(hash_u(star ^ 2u)))) * (eye.z - z) / SKY_CELLS;
    in_star = vec2(dot(in_star, across), dot(in_star, ahead)) / CELL_M + 0.5;
    float shine = sign_ink((star >> 9 & 3u) == 0u ? 11.0 : 10.0, in_star, cell_px) * step(unit(star), 0.11) * step(direct.w, 0.5) * night * (1.0 - bottom); // + *
    // the sky by Fresnel's law: little from above, much where the eye skims over the water
    float skims = 0.02 + 0.98 * pow(1.0 - from.z, 5.0);
    vec3 above = sky_colour(from);
    body += above * skims * 0.8;
    sign_ += above * skims * (0.6 + 1.6 * crest);
    float share = sun_share(way, 0.020);
    vec2 from_her_way = place + across * off.x + ahead * off.y; // small waves, their crests across the way to the sun
    float ripple = 0.5 + 0.25 * sin(dot(from_her_way, vec2(3.1, 9.7)) - screen.w * 2.1 + 5.0 * wave) + 0.25 * sin(dot(from_her_way, vec2(-7.9, 6.3)) - screen.w * 1.7);
    float sun_on = sun_spark(share, unit(hash_u(seed ^ 11u)), ripple);
    float disc = sign_ink(one_of(FOUR(94, 29, 94, 10), seed >> 7), at, cell_px); // ~ = ~ *
    vec3 seen = mix(body, sign_, max(ink, 0.30 * between));
    seen += sun_on_water() * (0.045 * share + share * 0.10 * disc + 1.5 * sun_on * disc);
    return seen + vec3(0.50, 0.58, 0.72) * shine * (0.25 + 0.9 * unit(hash_u(star))) * smoothstep(0.15, 0.55, swell_over(place * 1.7, screen.w * 1.3));
}
