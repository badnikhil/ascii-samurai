// The ground and the fresh water of the wild land. Where people keep it, it is land.glsl.
#ifdef VERTEX
out vec3 vPos;
out vec4 vGround; // the parts of Slow: what changes over metres is worked out at the corners
out vec3 vSlow;
out vec4 vForm; // the slope east and north, over a metre and over three; the ground is made of posts a metre apart
out float vUnder;  // so far under the finer ring
out float vHollow; // how much lower it lies than what is round it
out float vShade;  // what tall grass leaves of the light there, for the light picture
void main() {
    bool hole;
    vPos = land_point(hole, vUnder);
    Slow slow = slow_of(vPos.xy);
    vGround = slow.ground;
    vSlow = vec3(slow.crest, slow.clumps, slow.drift);
    vec4 near, far; // east, west, north, south
    for (int i = 0; i < 4; i++) {
        vec2 way = vec2(i == 0 ? 1.0 : i == 1 ? -1.0 : 0.0, i == 2 ? 1.0 : i == 3 ? -1.0 : 0.0);
        near[i] = height_at(vPos.xy + way * 0.7);
        far[i] = height_at(vPos.xy + way * 1.5);
    }
    vForm = vec4(near.x - near.y, near.z - near.w, 0.0, 0.0) / 1.4 + vec4(0.0, 0.0, far.x - far.y, far.z - far.w) / 3.0;
    vHollow = 0.25 * dot(far, vec4(1.0)) - height_at(vPos.xy);
    vShade = air.z > 0.0 ? stand_shade(vPos.xy, 0.0) : 1.0;
    gl_Position = hole ? vec4(2.0, 2.0, 2.0, 1.0) : to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec4 vGround;
in vec3 vSlow;
in vec4 vForm;
in float vUnder, vHollow, vShade;
out vec4 outColour;
uniform sampler2D uFallen; // where leaves of bamboo lie, a point for each metre of the land
const float DAY_GAIN = 0.62; // she leads
const float MOON_GAIN = 2.0; // the moon must still draw the shape of the land
// as in ground_material.h
const int EARTH = 0, SAND = 1, WET_SAND = 2, ROCK = 3, PEBBLES = 4, LITTER = 5, SHEATHS = 6, MUD = 7, TRODDEN = 8;
const vec3 TINT[9] = vec3[](
    vec3(0.150, 0.100, 0.062), vec3(0.440, 0.350, 0.235), vec3(0.290, 0.235, 0.170), vec3(0.270, 0.270, 0.290),
    vec3(0.230, 0.225, 0.215), vec3(0.200, 0.092, 0.040), vec3(0.300, 0.240, 0.120), vec3(0.085, 0.078, 0.050),
    vec3(0.335, 0.238, 0.150));

vec2 to_world(vec2 xy) { return xy + mod(origin.xy, 1024.0); }
int ground_at(vec2 place) {
    return int(texelFetch(uGround, ivec2(clamp(place + 0.5, vec2(0.0), vec2(textureSize(uGround, 0)) - 1.0)), 0).r);
}
// round stones or blocks, lying apart from each other. x: how high, 0..1, y: a number of the stone, z: to its border
vec3 stones(vec2 place, float stone_m, float share, float round_) {
    vec4 g = grain(place, stone_m * 32.0);
    float own = texelFetch(uGrain, ivec2(floor(fract(place / (stone_m * 32.0)) * float(GRAIN_TEXELS))), 0).a;
    float here = step(1.0 - share, own);
    return vec3(smoothstep(0.03, round_, g.b) * here, fract(own * 57.0), g.b);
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
// one of them, closed, lit from above, with its outline of signs; x < 0: none here
vec3 boulder_over(vec3 under, vec2 place, vec4 stone, float net_m, vec3 light, float px_m, float damp) {
    vec2 way = to_light.xy / max(length(to_light.xy), 0.05), out_ = vec2(stone.w, -stone.z);
    if (stone.x < -0.45) return under;
    float shade_ = smoothstep(-0.45, 0.0, stone.x) * (0.5 - 0.5 * dot(out_, way)); // it stands: dark at its foot, away from the light
    under *= 1.0 - 0.80 * shade_;
    if (stone.x < 0.0) return under;
    float round_ = 1.0 - smoothstep(0.0, 0.55, stone.x), facing = 1.0 + 0.65 * round_ * dot(out_, way);
    vec3 paint = mix(vec3(0.25, 0.255, 0.275), vec3(0.29, 0.25, 0.20), step(0.6, stone.y)) * (0.65 + 0.7 * fract(stone.y * 13.0)) * damp;
    float moss = smoothstep(0.52, 0.66, rough_at(place, 4.0) + 0.12 * stone.x) * step(0.45, fract(stone.y * 31.0));
    paint = mix(paint, vec3(0.13, 0.19, 0.055), 0.7 * moss);
    vec2 worn = signs_on(place, px_m, vec2(0.058, 0.074), vec2(0.86, -0.50), 2.2, 0.78, 14u, FOUR(32, 40, 6, 24)); // @ H & 8
    float edge_m = stone.x * net_m * 0.33;
    vec2 rim = signs_on(place, px_m, vec2(0.050, 0.030), stone.zw, 0.0, 1.0, 15u, FOUR(13, 29, 13, 13));
    float line = smoothstep(0.075, 0.055, edge_m);
    float seen = mix(mix(0.22, 0.50 + 0.50 * worn.y, worn.x), mix(0.16, 1.9, rim.x), line);
    return paint * light * facing * seen;
}
// Which way the ripples of the sand run, and where in a ripple a place is
float ripple_at(vec2 place) {
    vec2 bent = vec2(rough_at(place, 21.0), rough_at(place + 7.0, 34.0)) - 0.5;
    return dot(place, vec2(0.42, 0.91)) * 19.0 + bent.x * 15.0 + bent.y * 34.0;
}
const float ROCK_M = 1.9;
vec2 rock_beds(vec2 place) { // the blocks lie longer than they are deep
    return vec2(dot(place, vec2(0.80, 0.60)), dot(place, vec2(-0.60, 0.80)) * 1.8) + (grain(place, 13.0).rg - 0.5) * 0.4;
}
// The small shape of the ground. x: how high, metres; y: how bright by itself, about 1
vec2 shape_of(int kind, vec2 place, float trodden) {
    float broad = rough_at(place, 63.0), rough = rough_at(place, 9.0), fine = rough_at(place, 2.6);
    float tone = 0.45 + 1.1 * broad, high = 0.05 * rough + 0.02 * fine;
    if (kind == SAND || kind == WET_SAND) {
        float phase = ripple_at(place), whole = smoothstep(0.30, 0.62, rough_at(place + 31.0, 27.0));
        high = 0.09 * rough + (0.034 * sin(phase) + 0.009 * sin(2.0 * phase + 1.0)) * whole;
        tone = 0.72 + 0.4 * broad + 0.24 * whole * sin(phase + 0.8) + 0.25 * (fine - 0.5);
        if (kind == WET_SAND) { high *= 0.35; tone = 0.7 + 0.5 * rough; }
    } else if (kind == ROCK) {
        vec2 warped = rock_beds(place);
        vec3 block = stones(warped, ROCK_M, 1.0, 0.16), part = stones(warped + 5.0, 0.70, 1.0, 0.13);
        vec3 mass = stones(warped + 9.0, 5.2, 1.0, 0.10);
        float open_ = smoothstep(0.36, 0.60, rough_at(place + 17.0, 23.0)); // elsewhere the blocks have grown together
        float crack = mix(1.0, smoothstep(0.015, 0.08, block.z), open_) * mix(1.0, smoothstep(0.01, 0.06, part.z), 0.6 * (1.0 - open_));
        crack *= smoothstep(0.010, 0.045, mass.z);
        // ledges: it breaks off in steps, each with a bright lip over a dark foot
        float step_ = fract((height_at(place - mod(origin.xy, 1024.0)) + 0.55 * (rough - 0.5) + 0.35 * block.y) / 0.85);
        float ledge = 1.0 - 0.80 * smoothstep(0.20, 0.10, step_) + 0.55 * smoothstep(0.80, 0.97, step_);
        vec2 leans = vec2(cos(block.y * 6.28), sin(block.y * 6.28)) * 0.55 + vec2(cos(part.y * 6.28), sin(part.y * 6.28)) * 0.22;
        high = 0.14 * block.x + 0.03 * part.x + 0.03 * fine + dot(place, leans); // each face looks another way
        tone = ledge * (0.45 + 0.55 * mix(mass.y, fract(block.y * 7.0), 0.35 + 0.4 * open_) * 1.7) * (0.8 + 0.4 * part.y) * (0.04 + 0.96 * crack) * (0.75 + 0.5 * rough);
    } else if (kind == PEBBLES) {
        vec3 small = stones(place + 3.0, 0.15, 0.9, 0.6); // gravel between the stones
        high = 0.03 * small.x;
        tone = (0.25 + 0.55 * small.y) * smoothstep(0.10, 0.6, small.x) * (0.7 + 0.6 * broad);
    } else if (kind == TRODDEN) {
        float middle = smoothstep(0.55, 0.95, trodden);
        float rut = exp(-pow((trodden - 0.76 - 0.06 * (rough_at(place, 5.0) - 0.5)) / 0.05, 2.0)) * smoothstep(0.25, 0.5, rough_at(place, 24.0));
        // where all walk, as on a village square, carts have left their wheels' two tracks
        float across = dot(place, vec2(0.34, 0.94)) + 1.6 * sin(0.11 * dot(place, vec2(0.94, -0.34))) + 0.25 * (rough - 0.5), wheel = abs(abs(mod(across, 6.5) - 3.25) - 0.62);
        rut = max(rut, smoothstep(0.17, 0.07, wheel) * smoothstep(0.60, 0.80, trodden));
        high = 0.05 * rough * (1.0 - 0.6 * middle) + 0.018 * fine - 0.05 * middle - 0.09 * rut;
        tone = (0.50 + 0.35 * broad + 0.62 * middle) * (0.75 + 0.5 * fine) * (1.0 - 0.65 * rut);
    } else if (kind == LITTER || kind == SHEATHS) {
        vec3 leaf = stones(place, 0.11, 1.0, 0.25);
        high = 0.03 * leaf.x + 0.04 * rough;
        tone = (0.45 + 0.9 * leaf.y) * (0.5 + 0.9 * broad) * (0.5 + 0.5 * leaf.x);
    } else if (kind == MUD) {
        high *= 0.4;
        tone = 0.5 + 0.9 * rough;
    } else {
        vec3 clod = stones(place, 0.24, 0.55, 0.35);
        high += 0.025 * clod.x;
        tone = (0.45 + 1.0 * broad) * (0.7 + 0.45 * fine) * (0.85 + 0.35 * clod.x * clod.y);
    }
    return vec2(high, tone);
}
// The colour of the land where it is seen, without its signs
vec3 lit_ground(vec2 xy, vec2 place, int kind, float trodden, float wet, float not_shaded) {
    vec2 way = to_light.xy / max(length(to_light.xy), 0.05);
    const float STEP_M = 0.035;
    vec2 here = shape_of(kind, place, trodden), there = air.z > 0.0 && kind != ROCK && kind != SAND ? here : shape_of(kind, place + way * STEP_M, trodden); // the light picture: flat
    float rise = clamp((there.x - here.x) / STEP_M, -1.0, 1.0); // towards the light: this side turns from it
    vec3 normal = normalize(vec3(-vForm.zw * 1.8, 1.0)); // told a little more strongly than it is
    float hollow = clamp(1.0 - 3.0 * vHollow, 0.55, 1.25);
    vec4 tuft = textureLod(uTuftMap, (xy + (grain(place, 7.0).rg - 0.5) * 2.2 + (grain(place, 1.3).rg - 0.5) * 0.8 - map.xy) / map.zw, 0.0);
    vec3 tint = TINT[kind];
    float moss = kind == ROCK ? smoothstep(0.60, 0.74, rough_at(place, 14.0)) * smoothstep(0.65, 0.9, normal.z) : 0.0;
    tint = mix(tint, vec3(0.105, 0.150, 0.045), 0.8 * moss);
    if (kind != ROCK) tint = mix(tint, vec3(0.085, 0.105, 0.040), 0.75 * smoothstep(0.10, 0.6, tuft.r)); // under the grass
    vec3 stage = less_orange(stage_with(not_shaded, vPos, normal)) * mix(0.45, 1.0, air.z > 0.0 ? vShade : stand_shade(xy, 0.0));
    float slant = clamp(1.0 - 0.95 * rise, 0.18, 1.9);
    vec3 seen = tint * max(here.y, 0.05) * slant * hollow * mix(1.0, 0.42, wet) * (stage + 0.05);
    seen *= mix(MOON_GAIN, DAY_GAIN, lit_rgb.w);
    return mix(mix(luminance(seen) * vec3(0.62, 0.98, 1.70), seen, 0.38), seen, lit_rgb.w); // little colour by the moon
}
// how bright the ground is by its signs, against its own light
const float BODY = 0.19;
uniform sampler2DArray uStrewn; // strewn.glsl
// x: ink, y: a number of the sign; at: metres, x along the way they lie; cell_m: how wide the cell of one is
vec2 strewn(vec2 at, float px_m, float cell_m, int layer) {
    float texel = px_m / cell_m * float(STREWN_TEXELS / STREWN_CELLS);
    vec2 found = textureLod(uStrewn, vec3(at / (cell_m * vec2(1.0, STREWN_TALL) * float(STREWN_CELLS)), float(layer)), max(log2(texel), 0.0)).rg;
    float sharp = clamp(texel * 0.22, 0.08, 0.5);
    return vec2(smoothstep(0.42 - sharp, 0.42 + sharp, found.x), found.y);
}
float kind_signs(vec2 place, float px_m, int kind) {
    vec2 way = vec2(0.91, -0.42);
    if (kind == ROCK) { // hatched, each face its own way
        float a = 6.28 * stones(rock_beds(place), ROCK_M, 1.0, 0.16).y;
        way = vec2(cos(a), sin(a));
    }
    vec2 at = vec2(dot(place, way), dot(place, vec2(-way.y, way.x)));
    bool is_quiet = kind == SAND || kind == WET_SAND || kind == ROCK; // of one piece: the form leads
    float quiet_ = is_quiet ? 0.45 : 0.0;
    float cell_m = (is_quiet && kind != ROCK ? 0.036 : 0.048) * coarse_at(px_m);
    // Under them the ground is closed, an even dark body; each lot of signs is brighter than the one below.
    vec2 mid = strewn(at, px_m, cell_m * 1.45, kind * 2);
    if (air.z > 0.0) return mix(BODY, mix(0.62 + 0.70 * mid.y, 0.80, quiet_), mid.x); // the light picture: one lot of signs
    vec2 top = strewn(at + 0.37, px_m, cell_m * 1.9, kind * 2 + 1);
    float seen = mix(BODY, mix(0.50 + 0.55 * mid.y, 0.72, quiet_), mid.x);
    return mix(seen, mix(0.95 + 0.80 * top.y, 1.05, quiet_), top.x);
}
int kind_at(vec2 xy, vec2 place, vec4 water, float z) {
    vec2 broad = grain(place, 11.0).rg - 0.5, fine = grain(place, 2.1).rg - 0.5, aside = broad * 2.8 + fine * 1.5;
    float ragged = 0.5 + 0.32 * broad.r + 0.25 * fine.r;
    if (-water.w > ragged) return TRODDEN;
    int kind = ground_at(xy + origin.xy + aside);
    if (kind == TRODDEN) kind = EARTH;
    if (water.x > -0.22 - 0.25 * broad.r) return PEBBLES; // the bank
    float above = z - origin.w; // the sea washes the sand in a bent line
    if (kind == SAND || kind == WET_SAND) kind = above < 0.30 + 0.10 * (rough_at(place, 17.0) - 0.5) + 0.07 * (grain(place, 0.8).g - 0.5) ? WET_SAND : SAND;
    return kind;
}
// what the sea has left on the sand: shells everywhere, more in a line as high as the last flood
vec3 washed_up(vec2 xy, vec2 place, float px_m, int kind, vec3 seen, vec3 light) {
    float above = height_at(xy) - origin.w;
    float line = exp(-pow((above - 0.42 - 0.12 * (rough_at(place, 19.0) - 0.5)) / 0.018, 2.0)) * smoothstep(0.42, 0.62, rough_at(place, 8.0));
    vec2 shell = signs_on(place + 0.9, px_m, vec2(0.050, 0.060), vec2(1.0, 0.0), 6.28, 0.005 + 0.05 * line, 22u, FOUR(8, 67, 32, 10));
    return mix(seen, vec3(0.62, 0.55, 0.47) * light, shell.x);
}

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
float swell(vec2 at, float t) { // 0..1, slow: as on the pond of the lane, and breaths of wind that wander over it
    float air_ = rough_at(at * vec2(0.7, 1.0) + vec2(-0.20, 0.13) * t, 57.0) - 0.5, airs = rough_at(at + vec2(-0.31, 0.10) * t, 23.0) - 0.5;
    at += 0.9 * vec2(airs, air_);
    return 0.51 + 0.75 * air_ + 0.35 * airs + 0.16 * sin(dot(at, vec2(2.1, 3.7)) - t * 0.9) + 0.12 * sin(dot(at, vec2(-3.3, 5.1)) - t * 1.3) + 0.07 * sin(dot(at, vec2(6.7, 2.3)) - t * 1.7);
}
// a sign in its cell, 0..1 right and up. The size is told: inside a branch the card cannot find it.
float ink_of(float glyph, vec2 at, float cell_px) {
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
    float wave = swell(place + across * off.x + ahead * off.y, screen.w), night = 1.0 - direct.w, cell_px = CELL_M.x / px_m;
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
    float ink = ink_of(glyph, at, cell_px);
    float between = ink_of(94.0, vec2(fract(grid.x + 0.37), fract(grid.y + 0.5)), cell_px) * (1.0 - ink) * (1.0 - bottom);
    // stars stand still in the picture; the swell puts them out and lights them again
    const float SKY_CELLS = 40.0;
    vec2 heaven_at = (top - eye.xy) / (eye.z - z) * SKY_CELLS;
    uint star = hash_at(ivec2(floor(heaven_at)), 7u);
    vec2 in_star = (fract(heaven_at) - 0.3 - 0.4 * vec2(unit(hash_u(star ^ 1u)), unit(hash_u(star ^ 2u)))) * (eye.z - z) / SKY_CELLS;
    in_star = vec2(dot(in_star, across), dot(in_star, ahead)) / CELL_M + 0.5;
    float shine = ink_of((star >> 9 & 3u) == 0u ? 11.0 : 10.0, in_star, cell_px) * step(unit(star), 0.11) * step(direct.w, 0.5) * night * (1.0 - bottom); // + *
    // the sky by Fresnel's law: little from above, much where the eye skims over the water
    float skims = 0.02 + 0.98 * pow(1.0 - from.z, 5.0);
    vec3 above = sky_colour(from);
    body += above * skims * 0.8;
    sign_ += above * skims * (0.6 + 1.6 * crest);
    float share = sun_share(way, 0.020);
    vec2 from_her_way = place + across * off.x + ahead * off.y; // small waves, their crests across the way to the sun
    float ripple = 0.5 + 0.25 * sin(dot(from_her_way, vec2(3.1, 9.7)) - screen.w * 2.1 + 5.0 * wave) + 0.25 * sin(dot(from_her_way, vec2(-7.9, 6.3)) - screen.w * 1.7);
    float sun_on = sun_spark(share, unit(hash_u(seed ^ 11u)), ripple);
    float disc = ink_of(one_of(FOUR(94, 29, 94, 10), seed >> 7), at, cell_px); // ~ = ~ *
    vec3 seen = mix(body, sign_, max(ink, 0.30 * between));
    seen += sun_on_water() * (0.045 * share + share * 0.10 * disc + 1.5 * sun_on * disc);
    return seen + vec3(0.50, 0.58, 0.72) * shine * (0.25 + 0.9 * unit(hash_u(star))) * smoothstep(0.15, 0.55, swell(place * 1.7, screen.w * 1.3));
}
// the middle of the cell of boulder(): what is asked there is the same for the whole of a stone, and none is cut
vec2 middle_of(vec2 place, float net_m) {
    float row = floor(place.y / net_m), aside = 0.5 * mod(row, 2.0);
    return vec2(floor(place.x / net_m + aside) + 0.5 - aside, row + 0.5) * net_m;
}
// a stone of the bank or of a field of pebbles
vec4 bank_stone(vec2 place, vec2 aside, float net_m, float share, uint salt) {
    vec4 stone = boulder(place + aside, net_m, share, salt);
    if (stone.x < -0.45) return stone;
    vec2 xy = middle_of(place + aside, net_m) - aside - mod(origin.xy, 1024.0);
    return water_at(xy).x > -0.22 || ground_at(xy + origin.xy) == PEBBLES ? stone : vec4(-1.0, 0.0, 1.0, 0.0);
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
// how much of a stone of the river lies there, roughly: for the wake, which is asked at many places
float near_river_stone(vec2 place) {
    vec2 at = place / RIVER_STONE_M;
    at.x += 0.5 * mod(floor(at.y), 2.0);
    vec2 cell = floor(at);
    uint own = hash_at(ivec2(cell), 61u), more = hash_u(own);
    if (unit(own) > 0.24) return -1.0;
    float size = 0.24 + 0.20 * unit(more);
    vec2 aside = (vec2(more & 255u, (more >> 8) & 255u) / 255.0 - 0.5) * (1.0 - 2.0 * size) * 0.9;
    return 1.0 - length(at - cell - 0.5 - aside) * 1.15 / size;
}
// top: where the eye meets the surface, before it meets the bed; stone: river_stone() there
vec3 water_over(vec4 water, vec2 top, vec4 stone, float not_shaded, vec3 bed, float px_m, vec3 way_in) {
    vec2 place = to_world(top);
    float speed = length(water.yz), deep = water.x;
    if (speed < STILL_MPS) return still_water(top, vPos.z + deep, deep, bed, px_m); // she and the bank are drawn into it later, upside down
    vec2 way = speed > 0.02 ? water.yz / speed : vec2(0.91, -0.42);
    vec3 light = less_orange(stage_with(not_shaded, vec3(top, vPos.z + deep), vec3(0.0, 0.0, 1.0))) * mix(MOON_GAIN, 1.0, lit_rgb.w);
    // stones that stand out of it, and what the water does below them
    vec2 side = vec2(-way.y, way.x), from_her = top - her.xy;
    float collar = smoothstep(-0.30, -0.06, stone.x), tail = 0.0;
    collar = max(collar, smoothstep(0.52, 0.40, length(from_her)) * step(0.05, deep)); // and round her knees
    float drawn = threads(place, way, speed, px_m), line = drawn + 0.05 * (rough_at(place, 33.0) - 0.5);
    if (line > 0.490 && line < 0.590) { // elsewhere a wake changes nothing
        for (int i = 1; i < 8; i += 2) { // behind it the water runs apart
            float far = 0.17 * float(i);
            float edges = max(near_river_stone(place - way * far + side * far * 0.32), near_river_stone(place - way * far - side * far * 0.32));
            tail = max(tail, smoothstep(-0.20, 0.15, edges) * (1.0 - 0.13 * float(i)));
        }
        tail *= smoothstep(0.05, 0.3, speed);
    }
    float bright = smoothstep(0.525, 0.590, line + 0.035 * tail), foam = smoothstep(0.50, 0.56, drawn + 0.05 * (collar - 0.6));
    float edge = deep > 0.045 ? 0.0 : 0.7 * smoothstep(0.045, 0.01, deep) * smoothstep(0.52, 0.66, rough_at(place - way * screen.w * 0.2, 3.0) + 0.12);
    foam = max(foam * collar, 0.6 * edge);
    float shocked = shock_on_water(top);
    bright = max(bright, 0.8 * shocked);
    foam = max(foam, shocked * smoothstep(0.42, 0.58, drawn + 0.12 * shocked));
    // where it runs into the sea: the colour of that comes in, and a thin line of waves breaks against it
    float over_sea = vPos.z + deep - sea_ends(top, deep, vPos.z + deep), met = smoothstep(0.22, 0.02, over_sea);
    foam = max(foam, foam_at_mouth(place, over_sea));
    // as the pond of the lane: an even dark body, the sky in it, the green of the water over both
    vec3 heaven = sky_colour(normalize(vec3(way_in.xy, -way_in.z)));
    heaven = mix(heaven / max(luminance(heaven), 1e-3), mix(vec3(0.55, 1.02, 1.12), vec3(0.62, 1.12, 0.98), direct.w), 0.70) * mix(0.030, 0.060, direct.w);
    vec3 dark = vec3(0.0022, 0.0085, 0.0095) * mix(0.6, 1.5, direct.w) + 0.12 * heaven;
    vec3 colour = (dark * 2.2 + heaven) * (0.45 + 0.9 * smoothstep(0.42, 0.55, drawn));
    vec3 of_sea = vec3(0.022, 0.110, 0.130) * light;
    dark = mix(dark, of_sea * 0.16, met);
    colour = mix(colour, of_sea * (0.40 + 0.9 * smoothstep(0.42, 0.55, drawn)), met);
    colour += (heaven * 3.2 + vec3(0.10, 0.13, 0.14) * light) * bright;
    colour = mix(colour, bed * vec3(0.40, 0.62, 0.66), exp(-5.5 * deep) * (1.0 - bright));
    colour = mix(colour, vec3(0.62, 0.70, 0.74) * light, foam);
    float coarse = coarse_at(px_m);
    vec2 mark = signs_on(place, px_m, vec2(0.082, 0.062) * coarse, way, 0.30, 0.92, 32u, FOUR(94, 29, 13, 94));
    vec3 body = mix(dark, bed * 0.30, exp(-5.5 * deep)) + colour * 0.16 * max(bright, foam);
    float share = sun_share(normalize(way_in), 0.035), spark = sun_spark(share, mark.y, smoothstep(0.40, 0.60, drawn)) * mark.x;
    return mix(body, colour * (0.70 + 0.6 * mark.y), mark.x) + sun_on_water() * share * (0.04 + 0.08 * mark.x + 1.3 * spark);
}
// the water round a stone does not darken in a shadow, so it does not wholly either
vec3 on_river_stone(vec3 stage) {
    return max(less_orange(stage) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w), 0.40 * less_orange(lit_rgb.rgb) * mix(MOON_GAIN, 1.0, lit_rgb.w));
}
#ifdef CRACKS
// what a blow that she stopped left in the ground: a few jagged ways outward from her feet. x: how open, 0..1, y: the earth that it threw up beside them
vec2 cracked(vec2 xy, float px_m) {
    float open = 0.0, rim = 0.0;
    for (int c = 0; c < 3; c++) {
        vec2 off = xy - cracks[c].xy;
        if (cracks[c].z <= 0.0 || dot(off, off) > cracks[c].z * cracks[c].z) continue;
        for (int i = 0; i < 7; i++) {
            uint own = hash_u(uint(i) * 77u + uint(cracks[c].w) * 1013u);
            float turn = 6.2832 * (float(i) + 0.75 * chance(own, 0u)) / 7.0, reach = cracks[c].z * mix(0.45, 1.0, chance(own, 8u));
            vec2 way = vec2(cos(turn), sin(turn));
            float along = dot(off, way), beside = dot(off, vec2(-way.y, way.x));
            float own_way = 6.2832 * chance(own, 16u), kinks = along * 6.3 + own_way;
            beside += 0.10 * (sin(along * 2.9 + own_way) - sin(own_way)) + 0.05 * (abs(fract(kinks + 0.3 * sin(along * 4.1)) * 2.0 - 1.0) - 0.5); // no way through earth is straight
            float wide = max(0.070 * (1.0 - 0.8 * along / reach), 0.6 * px_m);
            if (along < 0.02 || along > reach) continue;
            open = max(open, smoothstep(wide, 0.7 * wide, abs(beside)));
            float crumbles = 0.6 + 0.8 * chance(hash_at(ivec2(floor(off * 26.0)), own), 0u); // clods, no even wall
            rim = max(rim, smoothstep(2.0 * wide * crumbles, 1.0 * wide, abs(beside)));
        }
    }
    return vec2(open, rim * (1.0 - open));
}
#endif
void main() {
    vec2 xy = vPos.xy, place = to_world(xy);
    vec3 way_in = vPos - eye.xyz;
    float far = length(way_in), px_m = far / screen.z;
    if (vUnder > 0.0 && flood.y > 0.0 && puddle_at(xy - way_in.xy * (vUnder / -way_in.z)) > 0.0) discard; // seen through a puddle of the ring above
    seen_from_m = max(far, fwd.w);
    vec4 water = water_at(xy);
    float z = height_at(xy);
    // The pond is level, whatever its bed is like; and the rings of the land dip a little where they meet.
    bool is_pond = length(water.yz) < STILL_MPS && abs(fresh.z - z - water.x) < 0.3;
    float ends = sea_ends(xy, water.x, z + water.x);
    if (z < origin.w && z + water.x < ends) { // a bed under the sea, but at a mouth the eye may meet the river over it first
        vec2 top = xy + way_in.xy / way_in.z * (origin.w - z);
        vec4 there = water_at(top);
        float level = height_at(top) + max(there.x, 0.0);
        float ends_there = sea_ends(top, there.x, level);
        if (there.x > 0.0 && level > ends_there) {
            water = vec4(level - z, there.yzw);
            ends = ends_there;
        }
    }
    float over_sea = z + water.x - ends;
    if (water.x > -0.6) water.x += 0.16 * (rough_at(place, 4.6) - 0.5) + 0.05 * (rough_at(place, 1.1) - 0.5); // no bank is straight
    if (over_sea > 0.0) water.x = max(water.x, ends + 0.005 - z); // there sea.glsl leaves the bed to the river
    bool is_wet = water.x > 0.0 && z + water.x > ends;
    if (is_wet && is_pond) water.x = max(fresh.z - vPos.z, 0.01);
    vec2 top = xy + way_in.xy / way_in.z * max(water.x, 0.0); // the eye meets the surface before the bed
    vec4 stone = water.x > -2.0 ? river_stone(to_world(top)) : vec4(-1.0);
    if (stone.x > 0.0) { // nothing is seen of what is under it
        vec3 stage = stage_of(vec3(top, vPos.z + max(water.x, 0.0) + 0.1), vec3(0.0, 0.0, 1.0));
        outColour = vec4((BLACK + boulder_over(vec3(0.0), to_world(top), stone, RIVER_STONE_M, on_river_stone(stage), px_m, 0.85)) * world_left(), 1.0);
        return;
    }
    int kind = kind_at(xy, place, water, z);
    vec3 up = vec3(0.0, 0.0, 1.0), form = normalize(vec3(-vForm.xy, 1.0));
    vec2 rained = is_wet || kind == SAND || kind == WET_SAND ? vec2(0.0, -1.0) : rain_on(xy);
    if (rained.y > 0.0) discard; // a hole for pond.glsl
    bool is_still = is_wet && length(water.yz) < STILL_MPS;
    bool is_deep = is_wet && water.x > (is_still ? 0.40 : 0.75); // the bed is not seen
    float not_shaded = is_still && is_deep ? 1.0 : is_wet ? lit_at(vec3(top, vPos.z + water.x), up) : lit_at(vPos, form); // the shadow maps are asked once
    float wet = max(smoothstep(-0.14, -0.02, water.x), kind == WET_SAND ? mix(0.35, 0.85, smoothstep(0.34, 0.06, z - origin.w)) : 0.0);
    wet = max(wet, rained.x);
    vec4 low = vec4(0.0); // the low layer of the meadow, up to its edge
    if (!is_wet && kind != ROCK && kind != SAND && kind != WET_SAND) low = low_grass(vPos, Slow(vGround, vSlow.x, vSlow.y, vSlow.z), stage_with(not_shaded, vPos, form), vec3(0.0));
    vec4 large = vec4(-1.0), small = vec4(-1.0); // stones of the bank
    if (!is_wet && (kind == PEBBLES || (water.x > -0.8 && kind != ROCK && water.w > -0.3))) { // they lie over the rim of the bank
        large = bank_stone(place, vec2(0.0), 0.95, 0.42, 63u);
        if (large.x < 0.0) small = bank_stone(place, vec2(4.0), 0.36, 0.75, 62u);
    }
    // the dear part, the ground itself, only where it is seen: not under closed grass, a stone or deep water
    bool is_hidden = low.a > 0.97 || is_deep || max(large.x, small.x) >= 0.0;
    vec3 seen = is_hidden ? vec3(0.0) : lit_ground(xy, place, kind, -water.w, wet, not_shaded);
    if (kind == WET_SAND) seen += 0.10 * sky_colour(normalize(vec3(way_in.xy, -way_in.z))) * smoothstep(0.30, 0.02, z - origin.w);
    if (is_wet) {
        seen = water_over(water, top, stone, not_shaded, seen, px_m, way_in);
        seen *= mix(1.0, mix(cloud_light(xy), 1.0, smoothstep(0.25, 0.50, luminance(seen))), to_light.w); // foam stays white
    } else if (low.a <= 0.97) {
        if (!is_hidden) {
            float signs = kind_signs(place, px_m, kind);
            if (kind == EARTH || kind == MUD || kind == TRODDEN) signs = mix(0.70, signs, mix(0.60, 0.85, lit_rgb.w)) * mix(0.67, 0.85, lit_rgb.w); // soil is dull
            vec2 at = xy + origin.xy; // a carpet of straw: it ends in tongues and islands, not along a line
            float frayed = 0.5 * sin(at.x * 2.3 + 1.7 * sin(at.y * 1.9)) + 0.3 * sin(at.y * 4.1 + 1.5 * sin(at.x * 3.7)) + 0.2 * sin(at.x * 8.3 + 2.0 * sin(at.y * 6.1));
            float fallen = texture(uFallen, (at + 0.5) / vec2(textureSize(uFallen, 0))).r;
            fallen = step(0.01, fallen) * smoothstep(0.28, 0.62, fallen + 0.20 * frayed + 0.25 * (vSlow.y - 0.5));
            seen = mix(seen, luminance(seen) * vec3(1.65, 1.28, 0.66), fallen);
            seen *= signs;
        }
        vec3 light = less_orange(stage_with(not_shaded, vPos, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w);
        if (max(large.x, small.x) > -0.45) {
            seen = boulder_over(seen, place, small, 0.36, light, px_m, 1.0 - 0.45 * wet);
            seen = boulder_over(seen, place, large, 0.95, light, px_m, 1.0 - 0.45 * wet);
        } else if (kind == TRODDEN) {
            seen = boulder_over(seen, place, boulder(place, 0.60, 0.10 - 0.06 * smoothstep(0.6, 0.95, -water.w), 64u), 0.60, light, px_m, 0.9);
        }
        if (kind == SAND || kind == WET_SAND) seen = washed_up(xy, place, px_m, kind, seen, stage_with(not_shaded, vPos, up) * mix(MOON_GAIN, 1.0, lit_rgb.w));
        if (water.w > 0.05) { // a brook: threads of water between the stones
            vec3 light_here = stage_with(not_shaded, vPos, up) * mix(MOON_GAIN, 1.0, lit_rgb.w);
            float drawn = threads(place, water.yz / max(length(water.yz), 0.05), length(water.yz), px_m);
            float in_it = smoothstep(0.16, 0.42, water.w + 0.25 * (rough_at(place, 5.0) - 0.5));
            vec2 mark = signs_on(place, px_m, vec2(0.085, 0.068), water.yz / max(length(water.yz), 0.05), 0.3, 0.95, 33u, FOUR(94, 29, 13, 94));
            seen = mix(seen, (vec3(0.02, 0.05, 0.065) + vec3(0.22, 0.32, 0.38) * smoothstep(0.50, 0.58, drawn)) * light_here * mark.x, in_it);
        }
    }
    seen = mix(seen, low.rgb, low.a);
    if (stone.x > -0.45) seen = boulder_over(seen, to_world(top), stone, RIVER_STONE_M, vec3(0.0), px_m, 0.85); // its shade
#ifdef CRACKS
    if (!is_wet) {
        vec2 crack = cracked(xy, px_m);
        if (crack.x + crack.y > 0.0) {
            vec3 fresh_earth = vec3(0.30, 0.21, 0.125) * less_orange(stage_with(not_shaded, vPos, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w);
            seen = mix(seen, fresh_earth, 0.9 * crack.y) * (1.0 - 0.92 * crack.x);
        }
    }
#endif
    outColour = vec4((BLACK + seen) * world_left(), 1.0);
}
#endif
