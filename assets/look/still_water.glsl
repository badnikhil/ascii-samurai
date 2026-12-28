// Water that stands or runs in the wild land and in the garden: its waves and its stones, for wild_land.glsl, pond.glsl and
// rays.glsl; after common.glsl.
vec2 to_world(vec2 xy) { return xy + mod(origin.xy, 1024.0); }
vec2 swell_slope(vec2 at, float t) { // how fast swell() rises there
    vec2 a = vec2(2.1, 3.7), b = vec2(-3.3, 5.1), c = vec2(6.7, 2.3);
    return 0.20 * a * cos(dot(at, a) - t * 0.9) + 0.17 * b * cos(dot(at, b) - t * 1.3) + 0.13 * c * cos(dot(at, c) - t * 1.7);
}
float frayed(vec2 place, float deep) { // no bank is straight
    return deep > -0.6 ? deep + 0.16 * (rough_at(place, 4.6) - 0.5) + 0.05 * (rough_at(place, 1.1) - 0.5) : deep;
}
// The sky in water. The camera looks down so steeply that calm water shows it only what stands high in the north-north-east,
// the dullest of a sky. So this is by eye. By day water shows a sky that is somewhat lower. In the evening and at dawn the
// picture turns round to the sun, and holds the whole sky: at its far end what lies on the horizon, before whoever looks
// what stands overhead. There the mirror is weakest, as true water is, and one sees into it.
struct Heaven { vec3 light; float low, near, road; }; // low: 1 in the evening; near: 0 far end .. 1 before the eye; road: of the sun
// Seen level the cells of water are longer away from the eye, by doubling, so that a sign on it can still be read.
float cell_stretch(vec3 pos) { return exp2(clamp(floor(log2(0.75 * length(pos - eye.xyz) / max(eye.z - pos.z, 0.01))), 0.0, 5.0)); }
Heaven sky_shown(vec3 from, vec2 slope) {
    float steep = smoothstep(0.15, 0.60, from.z), low = steep * smoothstep(0.34, 0.10, to_sun.z) * smoothstep(-0.24, -0.08, to_sun.z);
    float near = clamp(0.5 + (from.z + fwd.z) / 0.24, 0.0, 1.0), wide = length(from.xy);
    vec2 ahead = normalize(fwd.xy), sun = to_sun.xy / max(length(to_sun.xy), 1e-3), to = from.xy / wide;
    float turn = atan(ahead.x * sun.y - ahead.y * sun.x, dot(ahead, sun)) * 0.95 * low; // so far round to it
    to = vec2(to.x * cos(turn) - to.y * sin(turn), to.x * sin(turn) + to.y * cos(turn));
    float up = mix(from.z * mix(1.0, 0.42, steep), mix(0.02, 0.80, near * near), low);
    vec3 above = sky_colour(normalize(vec3(to * sqrt(1.0 - up * up) - 2.0 * slope, up)));
    float off = to.x * sun.y - to.y * sun.x;
    return Heaven(max(mix(vec3(luminance(above)), above, 1.0 + 0.9 * low), 0.0), low, near,
                  low * exp(-off * off / 0.0030) * (1.0 - 0.7 * near) * smoothstep(-0.07, 0.02, to_sun.z));
}
// own: the water's own colour; x of `green`: how much of it is in the sky, y: how bright a dull sky is made, z: how much of
// the true light of the sky comes on top
vec3 sky_in_water(Heaven sky_, vec3 own, vec3 green) {
    vec3 above = sky_.light;
    float faint = mix(1.0, mix(1.0, 0.35, sky_.near), sky_.low);
    return faint * (mix(above / max(luminance(above), 1e-3), own, green.x * (1.0 - sky_.low * min(4.0 * green.z, 1.0))) * green.y + above * mix(0.16, 0.55, sky_.low) * green.z);
}
// how much of the light of an evening sky lies on the water itself, under its signs
float mirror_of(Heaven sky_) { return mix(0.07, mix(0.22, 0.02, sqrt(sky_.near)), sky_.low); }
// The far bank and its reeds stand dark before that low sky: how much of it they hide at a place of the water.
float bank_before(vec2 xy, float level, Heaven sky_, float ragged) {
    if (sky_.low <= 0.0) return 0.0;
    vec2 to = normalize(fwd.xy);
    float hides = 0.0;
    for (int i = 0; i < 6; i++) {
        float far = 0.25 * exp2(0.72 * float(i));
        vec2 there = xy + to * far + 0.5 * (ragged - 0.5) * right.xy;
        float deep = water_at(there).x;
        if (deep >= 0.1 - 0.35 * far) continue; // PERF: open water hides nothing
        vec4 tuft = tuft_at(there, vec2(0.0));
        float top = height_at(there) + max(0.25, tuft.g * 2.55 * step(0.2, tuft.r) * (0.6 + 0.8 * ragged)) * step(deep, 0.0) - level;
        hides = max(hides, smoothstep(-0.10, 0.10, top - far * 0.35));
    }
    return hides * sky_.low;
}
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
// the rows of signs on water bend, and each begins elsewhere
vec2 no_ruled_lines(vec2 grid, vec2 place) {
    grid.y += 1.1 * sin(dot(place, vec2(1.15, 0.50))) + 0.8 * sin(dot(place, vec2(-1.95, 1.10)) + 1.7) + 0.4 * sin(dot(place, vec2(3.70, 0.90)));
    return grid + vec2(31.0 * unit(hash_u(uint(int(floor(grid.y))))), 0.0);
}
// Water that stands, drawn as pond.glsl draws that of the lane: an even dark body, on it signs that keep their
// cell and only change their light. top: where the eye meets it; deep: metres of water there
vec3 still_water(vec2 top, float z, float deep, vec3 bed, float px_m) {
    vec2 CELL_M = vec2(0.066, 0.118) * exp2(max(ceil(log2(px_m / 0.0125)), 0.0)); // from far away larger ones
    vec2 across = right.xy, ahead = normalize(fwd.xy), place = to_world(top);
    vec2 grid = no_ruled_lines(vec2(dot(place, across), dot(place, ahead)) / CELL_M, place);
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 91u), more = hash_u(seed);
    vec2 off = (0.5 - at) * CELL_M, centre = top + across * off.x + ahead * off.y;
    vec3 way = normalize(vec3(centre, z) - eye.xyz), from = vec3(way.xy, -way.z);
    float wave = swell_over(place + across * off.x + ahead * off.y, screen.w), night = 1.0 - direct.w, cell_px = CELL_M.x / px_m;
    vec2 slope = swell_slope(place + across * off.x + ahead * off.y, screen.w); // one for each sign
    Heaven sky_ = sky_shown(from, 0.007 * slope);
    float bank = bank_before(centre + 0.05 * slope, z, sky_, rough_at(vec2(3.2 * dot(place, across), 0.35 * dot(place, ahead)), 5.0));
    vec3 heaven = sky_in_water(sky_, vec3(0.30, 1.16, 1.12), vec3(0.35, mix(0.012, 0.030, direct.w), 1.0)) * (1.0 - 0.88 * bank);
    float middle = smoothstep(0.05, 0.9, deep), bottom = smoothstep(0.34, 0.03, deep);
    vec3 dark = vec3(0.0010, 0.0105, 0.0125) * mix(0.6, 1.5, direct.w) * mix(1.5, 0.75, middle);
    float net = nets(centre, deep); // one for each sign: the net of light is in them, hardly in the water between
    vec3 body = mix(dark * mix(1.0, net, 0.2) + heaven * mirror_of(sky_), bed * 0.22, bottom * 0.7);
    float glyph = one_of((seed & 4u) == 0u ? FOUR(94, 13, 94, 29) : FOUR(94, 14, 13, 94), seed); // ~ - ~ = ~ . - ~
    float light = 0.20 + mix(0.55, 1.5 * wave * wave, direct.w) * (0.6 + 0.8 * unit(hash_u(seed ^ 3u)));
    float crest = smoothstep(0.76, 0.92, wave + 0.10 * unit(more));
    vec3 sign_ = (dark * 3.0 * net * net + heaven) * light + heaven * mix(vec3(2.6), 3.0 * lit_rgb.rgb / max(luminance(lit_rgb.rgb), 1e-3), 0.85 * lit_rgb.w) * crest; // a low sun gilds the crests
    bottom *= 1.0 - 0.5 * crest;
    if (unit(hash_u(more)) < bottom * 0.8) { glyph = one_of(FOUR(79, 14, 79, 26), more); sign_ = mix(sign_, bed * 1.3, bottom); } // o . o :
    at.y += 0.45 * (unit(hash_u(seed ^ 21u)) - 0.5);
    float ink = sign_ink(glyph, at, cell_px);
    float between = sign_ink(94.0, vec2(fract(grid.x + 0.37), fract(grid.y + 0.5)), cell_px) * (1.0 - ink) * (1.0 - bottom);
    float shine = 0.0;
    if (night > 0.0 && direct.w < 0.5) { // stars stand still in the picture; the swell puts them out and lights them again
        const float SKY_CELLS = 40.0;
        vec2 heaven_at = (top - eye.xy) / (eye.z - z) * SKY_CELLS;
        uint star = hash_at(ivec2(floor(heaven_at)), 7u);
        vec2 in_star = (fract(heaven_at) - 0.3 - 0.4 * vec2(unit(hash_u(star ^ 1u)), unit(hash_u(star ^ 2u)))) * (eye.z - z) / SKY_CELLS;
        in_star = vec2(dot(in_star, across), dot(in_star, ahead)) / CELL_M + 0.5;
        shine = sign_ink((star >> 9 & 3u) == 0u ? 11.0 : 10.0, in_star, cell_px) * step(unit(star), 0.11) * night * (1.0 - bottom); // + *
        if (shine > 0.0) shine *= (0.25 + 0.9 * unit(hash_u(star))) * smoothstep(0.15, 0.55, swell_over(place * 1.7, screen.w * 1.3));
    }
    // the sky by Fresnel's law: little from above, much where the eye skims over the water
    float skims = 0.02 + 0.98 * pow(1.0 - from.z, 5.0);
    vec3 above = sky_.low < 1.0 ? sky_colour(from) * (1.0 - sky_.low) : vec3(0.0);
    body += above * skims * 0.8;
    sign_ += above * skims * (0.6 + 1.6 * crest);
    float share = max(sun_share(way, 0.020), 0.55 * sky_.road * (1.0 - bank));
    vec2 from_her_way = place + across * off.x + ahead * off.y; // small waves, their crests across the way to the sun
    float ripple = 0.5 + 0.25 * sin(dot(from_her_way, vec2(3.1, 9.7)) - screen.w * 2.1 + 5.0 * wave) + 0.25 * sin(dot(from_her_way, vec2(-7.9, 6.3)) - screen.w * 1.7);
    float sun_on = sun_spark(share, unit(hash_u(seed ^ 11u)), ripple);
    float disc = sign_ink(one_of(FOUR(94, 29, 94, 10), seed >> 7), at, cell_px); // ~ = ~ *
    sign_ = max(sign_, 2.2 * body + 0.22 * heaven); // it can be read on any water, also on the dark side of a slow wave
    vec3 seen = mix(body, sign_, max(ink, 0.30 * between));
    seen += sun_on_water() * (0.045 * share + share * 0.10 * disc + 1.5 * sun_on * disc);
    return seen + vec3(0.50, 0.58, 0.72) * shine;
}
float swell(vec2 at, float t) { // 0..1, slow: a breath on a garden pond
    return 0.5 + 0.20 * sin(dot(at, vec2(2.1, 3.7)) - t * 0.9) + 0.17 * sin(dot(at, vec2(-3.3, 5.1)) - t * 1.3) + 0.13 * sin(dot(at, vec2(6.7, 2.3)) - t * 1.7);
}
uniform sampler2DArray uStrewn; // strewn.glsl
// The current as an ink brush draws it: combed noise (strewn.glsl), which goes with the water. It is combed one
// way only, so it is laid down turned in WAYS ways, and the two next to that of the water are mixed.
float combed(vec2 at, vec2 way, float lod) {
    const float WAYS = 16.0;
    float turn = fract(atan(way.y, way.x) / 3.14159265) * WAYS, part = fract(turn), sum = 0.0;
    for (int k = 0; k < 2; k++) {
        float a = mod(floor(turn) + float(k), WAYS) * 3.14159265 / WAYS;
        vec2 along = vec2(cos(a), sin(a)), uv = vec2(dot(at, along), dot(at, vec2(-along.y, along.x))) / COMBED_M;
        sum += (textureLod(uStrewn, vec3(uv, float(COMBED_LAYER)), lod).r - 0.5) * (k == 0 ? 1.0 - part : part);
    }
    return 0.5 + sum / length(vec2(1.0 - part, part)); // a mixture is flatter than each of the two
}
float threads(vec2 place, vec2 way, float speed, float px_m) {
    float sum = 0.0, lod = max(log2(px_m / COMBED_M * float(STREWN_TEXELS)), 0.0);
    for (int k = 0; k < 2; k++) { // two pictures in turn, each carried along for a while and then set back
        float phase = fract(screen.w / 2.4 + 0.5 * float(k));
        sum += combed(place - way * speed * 2.4 * (phase - 0.5) + float(k) * 5.3, way, lod) * (1.0 - abs(2.0 * phase - 1.0));
    }
    return sum;
}
// Stones as in the garden of the lane: rounded, each in a square of its own. x: 1 in the middle, 0 at the
// edge, below 0 outside; y: a number of the stone; zw: the way its outline runs there
vec4 boulder(vec2 place, float net_m, float share, uint salt) {
    vec2 at = place / net_m;
    at.x += 0.5 * mod(floor(at.y), 2.0);
    vec2 cell = floor(at);
    uint own = hash_at(ivec2(cell), salt), more = hash_u(own);
    if (unit(own) > share) return vec4(-1.0, 0.0, 1.0, 0.0);
    float size = 0.24 + 0.20 * unit(more), a = 6.28 * unit(hash_u(more));
    vec2 aside = (vec2(more & 255u, (more >> 8) & 255u) / 255.0 - 0.5) * (1.0 - 2.0 * size) * 0.9;
    vec2 v = at - cell - 0.5 - aside, d = vec2(cos(a), sin(a)), q = vec2(dot(v, d), dot(v, vec2(-d.y, d.x)) * 1.3) / size;
    float turn = atan(q.y, q.x), far = length(q) * (1.0 + 0.07 * sin(3.0 * turn + a) + 0.04 * sin(5.0 * turn));
    vec2 out_ = normalize(d * q.x + vec2(-d.y, d.x) * q.y * 1.3 + 1e-5);
    return vec4(1.0 - far, unit(hash_u(more ^ 5u)), -out_.y, out_.x);
}
// the middle of the cell of boulder(): what is asked there is the same for the whole of a stone, and none is cut
vec2 middle_of(vec2 place, float net_m) {
    float row = floor(place.y / net_m), aside = 0.5 * mod(row, 2.0);
    return vec2(floor(place.x / net_m + aside) + 0.5 - aside, row + 0.5) * net_m;
}
// The stones of the river, some half on its bank. Each stands whole or not at all: the water at the middle of its cell says it.
const float RIVER_STONE_M = 1.5;
vec4 river_stone(vec2 place) {
    vec4 stone = boulder(place, RIVER_STONE_M, 0.24, 61u);
    if (stone.x < -0.45) return stone;
    vec2 xy = middle_of(place, RIVER_STONE_M) - mod(origin.xy, 1024.0);
    vec4 water = water_at(xy);
    if (height_at(xy) + water.x < origin.w + 0.18) return vec4(-1.0, 0.0, 1.0, 0.0); // the sea would cover a part of it: see sea_ends
    return water.x > -0.9 && water.w > -0.3 && length(water.yz) > STILL_MPS ? stone : vec4(-1.0, 0.0, 1.0, 0.0);
}
