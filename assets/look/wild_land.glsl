// The ground and the fresh water of the wild land. Where people keep it, it is land.glsl.
// It is several programs, for what is only compiled in costs time in every pixel. LAND says which (glr_land.c): each
// draws the squares of the net that are its own (look_squares.h). RAIN: the ground may be wet and have puddles, which are
// holes; without holes the card leaves out the ground that something hides before it is worked out.
const bool IS_PLAIN = LAND == LAND_PLAIN, HAS_WATER = LAND >= LAND_WILD, HAS_CRACKS = LAND == LAND_CRACKED;
#ifdef RAIN
const bool HAS_RAIN = true;
#else
const bool HAS_RAIN = false;
#endif
// IN_SNOW: snow lies; the ground is drawn as high as it does, so grass and stones sink into it, and she.
#ifndef IN_SNOW
#define IN_SNOW false
#endif
const bool HAS_SNOW = IN_SNOW;
#ifdef VERTEX
out float vSnow; // how deep, metres
out vec3 vPos;
out vec4 vGround; // the parts of Slow: what changes over metres is worked out at the corners
out vec3 vSlow;
out vec4 vForm; // the slope east and north, over a metre and over three; the ground is made of posts a metre apart
out float vUnder;  // so far under the finer ring
out float vHollow; // how much lower it lies than what is round it
out float vShade;  // what tall grass leaves of the light there, for the light picture
out vec2 vRise;    // the slope over a few squares of the net, for the cells of the signs: they must not change with every bump
invariant gl_Position; // the programs' squares meet without a gap
uniform usampler2D uSquares; // whose a square of LOOK_SQUARE_M is; each lod has four of the one before in one
// whose the square of the net is that this corner belongs to: the corners of one all say the same
int land_of_square() {
    int quad = gl_VertexID / 4;
    vec2 low = uRing.xy + vec2(ivec2(quad % N, quad / N) - N / 2) * uRing.z + origin.xy;
    for (int i = 0; i < 3; i++) {
        vec2 off = abs(low + 0.5 * uRing.z - origin.xy - cracks[i].xy) - 0.5 * uRing.z;
        if (cracks[i].z > 0.0 && max(off.x, off.y) < cracks[i].z) return LAND_CRACKED;
    }
    int lod = max(int(floor(log2(uRing.z / LOOK_SQUARE_M) + 0.5)), 0);
    ivec2 at = ivec2(floor((low + 0.25) / (LOOK_SQUARE_M * exp2(float(lod)))));
    if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(uSquares, lod)))) return LAND_WILD;
    return int(texelFetch(uSquares, at, lod).r);
}
// PERF: whether no part of that square can be in the picture; the same for all its corners
bool is_out_of_sight() {
    int quad = gl_VertexID / 4;
    vec2 middle = uRing.xy + (vec2(quad % N, quad / N) - float(N / 2) + 0.5) * uRing.z;
    vec4 there = to_screen * vec4(middle, height_at(middle), 1.0);
    return any(greaterThan(abs(there.xy), vec2(there.w) + 2.0 * uRing.z * (1.0 + 2.0 * screen.z / screen.xy)));
}
void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vPos = vec3(0.0); vGround = vForm = vec4(0.0); vSlow = vec3(0.0); vRise = vec2(0.0); vUnder = vHollow = vShade = vSnow = 0.0;
    int land = land_of_square();
    if (land != LAND_OPEN && HAS_SNOW) land = LAND;
    if (LAND != land || is_out_of_sight()) return; // another program's
    bool hole;
    vPos = land_point(hole, vUnder);
    if (LAND == LAND_OPEN) {
        gl_Position = hole ? vec4(2.0, 2.0, 2.0, 1.0) : to_screen * vec4(vPos, 1.0);
        return;
    }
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
    float wide_m = 3.0 * uRing.z;
    vRise = vec2(height_at(vPos.xy + vec2(wide_m, 0.0)) - height_at(vPos.xy - vec2(wide_m, 0.0)), height_at(vPos.xy + vec2(0.0, wide_m)) - height_at(vPos.xy - vec2(0.0, wide_m))) / (2.0 * wide_m);
    vHollow = 0.25 * dot(far, vec4(1.0)) - height_at(vPos.xy);
    vShade = IS_LIGHT ? stand_shade(vPos.xy, 0.0) : 1.0;
    if (HAS_SNOW) {
        vSnow = snow_depth(vPos.xy, normalize(vec3(-vForm.zw, 1.0))) * smoothstep(-0.10, -0.45, water_at(vPos.xy).x);
        vPos.z += vSnow;
    }
    gl_Position = hole ? vec4(2.0, 2.0, 2.0, 1.0) : to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec4 vGround;
in vec3 vSlow;
in vec4 vForm;
in float vUnder, vHollow, vShade, vSnow;
in vec2 vRise;
out vec4 outColour;
const float DAY_GAIN = 0.62; // she leads
const float MOON_GAIN = 1.55; // the moon must still draw the shape of the land
// as in ground_material.h
const int EARTH = 0, SAND = 1, WET_SAND = 2, ROCK = 3, PEBBLES = 4, LITTER = 5, SHEATHS = 6, MUD = 7, TRODDEN = 8;
const vec3 TINT[9] = vec3[](
    vec3(0.170, 0.094, 0.048), vec3(0.440, 0.350, 0.235), vec3(0.290, 0.235, 0.170), vec3(0.270, 0.270, 0.290),
    vec3(0.200, 0.226, 0.250), vec3(0.230, 0.088, 0.030), vec3(0.300, 0.240, 0.120), vec3(0.085, 0.078, 0.050),
    vec3(0.375, 0.236, 0.118));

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
// one of them, closed, lit from above, with its outline of signs; x < 0: none here
vec3 boulder_over(vec3 under, vec2 place, vec4 stone, float net_m, vec3 light, LandCell cell, float damp) {
    vec2 way = to_light.xy / max(length(to_light.xy), 0.05), out_ = vec2(stone.w, -stone.z);
    if (stone.x < -0.45) return under;
    float shade_ = smoothstep(-0.45, 0.0, stone.x) * (0.5 - 0.5 * dot(out_, way)); // it stands: dark at its foot, away from the light
    under *= 1.0 - 0.80 * shade_;
    if (stone.x < 0.0) return under;
    float round_ = 1.0 - smoothstep(0.0, 0.55, stone.x), facing = 1.0 + 0.65 * round_ * dot(out_, way);
    vec3 paint = mix(vec3(0.25, 0.255, 0.275), vec3(0.29, 0.25, 0.20), step(0.6, stone.y)) * (0.65 + 0.7 * fract(stone.y * 13.0)) * damp;
    float moss = smoothstep(0.52, 0.66, rough_at(place, 4.0) + 0.12 * stone.x) * step(0.45, fract(stone.y * 31.0));
    paint = mix(paint, vec3(0.105, 0.205, 0.035), 0.7 * moss);
    float rim = smoothstep(0.24, 0.12, stone.x * net_m), ink = land_ink(cell, one_of(FOUR(32, 40, 6, 24), cell.own)); // @ H & 8
    vec3 stone_ = paint * mix(vec3(luminance(light)), light, 0.35) * facing; // grey beside a lamp too: orange it was a patch of the ground
    return mix(land_paper(stone_) * mix(1.0, 1.5, rim), stone_ * mix(0.70 + 0.60 * chance(cell.own, 8u), 1.8, rim), ink);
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
    if (HAS_WATER && (kind == SAND || kind == WET_SAND)) {
        float phase = ripple_at(place), whole = smoothstep(0.30, 0.62, rough_at(place + 31.0, 27.0));
        high = 0.09 * rough + (0.034 * sin(phase) + 0.009 * sin(2.0 * phase + 1.0)) * whole;
        tone = 0.72 + 0.4 * broad + 0.24 * whole * sin(phase + 0.8) + 0.25 * (fine - 0.5);
        if (kind == WET_SAND) { high *= 0.35; tone = 0.7 + 0.5 * rough; }
    } else if (HAS_WATER && kind == ROCK) {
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
    } else if (!IS_PLAIN && kind == PEBBLES) {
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
bool is_soil(int kind) { return kind == EARTH || kind == TRODDEN || kind == MUD || kind == LITTER; }
// The paper of dry ground at a place, asked in every pixel and not by the cell. Ways are lighter, under grass it is green.
vec3 dry_paper(vec2 xy, int kind) {
    vec3 tint = is_soil(kind) ? TINT[EARTH] : TINT[kind];
    if (is_soil(kind)) tint = mix(tint, vec3(0.045, 0.100, 0.036), 0.55 * smoothstep(0.0, 0.9, textureLod(uTuftMap, (xy - map.xy) / map.zw, 0.0).r));
    if (is_soil(kind)) tint *= mix(1.0, 1.8, lit_rgb.w); // by day it is open to the sky
    if (kind == EARTH || kind == TRODDEN) tint *= 1.0 + 1.1 * smoothstep(0.15, 0.60, yard_at(xy).walked);
    vec3 stage = less_orange(stage_mixed(0.40 * max(to_light.w, lit_rgb.w), 1.0)) * mix(MOON_GAIN, DAY_GAIN, lit_rgb.w);
    return land_paper(tint * (stage + lamp_seen(lamp_on_land(vec3(xy, height_at(xy))).x)));
}
// The colour of the land where it is seen, without its signs
vec3 lit_ground(vec2 xy, vec2 place, int kind, float trodden, float wet, bool is_bed, Lit lit, vec2 frays) {
    vec2 way = to_light.xy / max(length(to_light.xy), 0.05);
    const float STEP_M = 0.035;
    bool is_flat = is_bed || IS_LIGHT && (!HAS_WATER || kind != ROCK && kind != SAND); // in the light picture; PERF: and under water
    vec2 here = shape_of(kind, place, trodden), there = is_flat ? here : shape_of(kind, place + way * STEP_M, trodden);
    float rise = clamp((there.x - here.x) / STEP_M, -1.0, 1.0); // towards the light: this side turns from it
    vec3 normal = normalize(vec3(-vForm.zw * 1.8, 1.0)); // told a little more strongly than it is
    float hollow = clamp(1.0 - 3.0 * vHollow, 0.55, 1.25);
    vec4 tuft = textureLod(uTuftMap, (xy + frays * 0.75 - map.xy) / map.zw, 0.0);
    vec3 tint = TINT[kind];
    float moss = HAS_WATER && kind == ROCK ? smoothstep(0.60, 0.74, rough_at(place, 14.0)) * smoothstep(0.65, 0.9, normal.z) : 0.0;
    tint = mix(tint, vec3(0.085, 0.165, 0.030), 0.8 * moss);
    if (kind != ROCK) tint = mix(tint, vec3(0.060, 0.116, 0.036), 0.75 * smoothstep(0.10, 0.6, tuft.r)); // under the grass
    float shade_ = mix(0.45, 1.0, IS_LIGHT ? vShade : stand_shade(xy, 0.0));
    vec3 stage = less_orange(stage_facing(Lit(lit.not_shaded, lit.open, lit.from_sky, vec3(0.0)), normal)) * shade_;
    float slant = clamp(1.0 - 0.95 * rise, 0.18, 1.9);
    if (is_soil(kind)) { // even: each sign has nearly the light of the next
        here.y = mix(0.90, here.y, 0.40);
        slant = mix(1.0, slant, 0.35);
    }
    vec3 soil = tint * max(here.y, 0.05) * slant * hollow * mix(1.0, 0.42, wet), seen = soil * (stage + 0.05 * horizon.w);
    seen *= mix(MOON_GAIN, DAY_GAIN, lit_rgb.w);
    return mix(mix(luminance(seen) * vec3(0.62, 0.98, 1.70), seen, 0.38), seen, lit_rgb.w) + soil * lit.lamps * shade_; // little colour by the moon, its own by a lamp
}
// how bright the ground is by its signs, against its own light
const float BODY = 0.19;
float kind_signs(vec2 place, float px_m, int kind) {
    vec2 way = vec2(0.91, -0.42);
    if (HAS_WATER && kind == ROCK) { // hatched, each face its own way
        float a = 6.28 * stones(rock_beds(place), ROCK_M, 1.0, 0.16).y;
        way = vec2(cos(a), sin(a));
    }
    vec2 at = vec2(dot(place, way), dot(place, vec2(-way.y, way.x)));
    bool is_quiet = HAS_WATER && (kind == SAND || kind == WET_SAND || kind == ROCK); // of one piece: the form leads
    float quiet_ = is_quiet ? 0.45 : 0.0;
    float cell_m = (is_quiet && kind != ROCK ? 0.036 : 0.048) * coarse_at(px_m);
    // Under them the ground is closed, an even dark body; each lot of signs is brighter than the one below.
    vec2 mid = strewn(at, px_m, cell_m * 1.45, kind * 2);
    if (IS_LIGHT) return mix(BODY, mix(0.62 + 0.70 * mid.y, 0.80, quiet_), mid.x); // the light picture: one lot of signs
    vec2 top = strewn(at + 0.37, px_m, cell_m * 1.9, kind * 2 + 1);
    float seen = mix(BODY, mix(0.50 + 0.55 * mid.y, 0.72, quiet_), mid.x);
    return mix(seen, mix(0.95 + 0.80 * top.y, 1.05, quiet_), top.x);
}
// The sign of the dry ground: small quiet ones, and in drifts some heavier ones between them. Few kinds side by side, or it is confetti
const uint THIN[9] = uint[](
    FOUR(14, 12, 26, 14), // earth . , : .
    FOUR(14, 26, 14, 7),  // sand . : . '
    FOUR(94, 13, 14, 13), // wet sand ~ - . -
    FOUR(15, 29, 3, 13),  // rock / = # -
    FOUR(79, 67, 26, 79), // pebbles o c : o
    FOUR(12, 94, 86, 12), // litter , ~ v ,
    FOUR(15, 60, 13, 92), // sheaths / backslash - |
    FOUR(13, 94, 14, 13), // mud - ~ . -
    FOUR(14, 12, 26, 14)); // trodden . , : .
const uint THICK[9] = uint[](
    FOUR(26, 12, 79, 14), // earth : , o .
    FOUR(26, 14, 26, 94), // sand : . : ~
    FOUR(94, 29, 13, 94), // wet sand ~ = - ~
    FOUR(3, 5, 29, 6),    // rock # % = &
    FOUR(16, 79, 47, 67), // pebbles 0 o O c
    FOUR(88, 86, 12, 94), // litter x v , ~
    FOUR(60, 29, 15, 13), // sheaths backslash = / -
    FOUR(29, 94, 13, 14), // mud = ~ - .
    FOUR(26, 12, 14, 79)); // trodden : , . o
float soil_sign(int kind, vec2 place, LandCell cell) {
    bool is_thick = chance(cell.own, 24u) < smoothstep(0.40, 0.62, rough_at(place, 5.0));
    return one_of(is_thick ? THICK[kind] : THIN[kind], cell.own);
}
int kind_at(vec2 xy, vec2 place, vec4 water, float z, out vec2 aside) {
    vec2 broad = grain(place, 11.0).rg - 0.5, fine = grain(place, 2.1).rg - 0.5;
    aside = broad * 2.8 + fine * 1.5;
    float ragged = 0.5 + 0.32 * broad.r + 0.25 * fine.r;
    if (-water.w > ragged) return TRODDEN;
    int kind = ground_at(xy + origin.xy + aside);
    if (kind == TRODDEN) kind = EARTH;
    if (IS_PLAIN) return kind;
    if (water.x > -0.22 - 0.25 * broad.r) return PEBBLES; // the bank
    float above = z - origin.w; // the sea washes the sand in a bent line
    if (HAS_WATER && (kind == SAND || kind == WET_SAND)) kind = above < 0.30 + 0.10 * (rough_at(place, 17.0) - 0.5) + 0.07 * (grain(place, 0.8).g - 0.5) ? WET_SAND : SAND;
    return kind;
}
// flat stones in the wet round the well and under the drip of a roof, else hardly any; asked at the middle of the stone's cell, or a border cuts it
float stones_share(vec2 xy, vec2 place) {
    Yard there = yard_at(xy + middle_of(place, 0.60) - place);
    return 0.015 + 0.60 * smoothstep(0.50, 0.75, there.damp) * (1.0 - there.walked);
}
// what the sea has left on the sand: shells everywhere, more in a line as high as the last flood
vec3 washed_up(vec2 xy, vec2 place, LandCell cell, vec3 seen, vec3 light) {
    float above = height_at(xy) - origin.w;
    float line = exp(-pow((above - 0.42 - 0.12 * (rough_at(place, 19.0) - 0.5)) / 0.018, 2.0)) * smoothstep(0.42, 0.62, rough_at(place, 8.0));
    if (chance(cell.own, 16u) > 0.006 + 0.08 * line) return seen;
    return mix(vec3(0.05, 0.04, 0.03) * light, vec3(0.62, 0.55, 0.47) * light, land_ink(cell, one_of(FOUR(8, 67, 32, 10), cell.own))); // ( c @ *
}

// a stone of the bank or of a field of pebbles
vec4 bank_stone(vec2 place, vec2 aside, float net_m, float share, uint salt) {
    vec4 stone = boulder(place + aside, net_m, share, salt);
    if (stone.x < -0.45) return stone;
    vec2 xy = middle_of(place + aside, net_m) - aside - mod(origin.xy, 1024.0);
    return water_at(xy).x > -0.22 || ground_at(xy + origin.xy) == PEBBLES ? stone : vec4(-1.0, 0.0, 1.0, 0.0);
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
vec3 water_over(vec4 water, vec2 top, vec4 stone, Lit lit, vec3 bed, float px_m, vec3 way_in) {
    vec2 place = to_world(top);
    float speed = length(water.yz), deep = water.x;
    if (speed < STILL_MPS) return still_water(top, vPos.z + deep, deep, bed, px_m); // she and the bank are drawn into it later, upside down
    vec2 way = speed > 0.02 ? water.yz / speed : vec2(0.91, -0.42);
    vec3 light = less_orange(stage_facing(lit, vec3(0.0, 0.0, 1.0))) * mix(MOON_GAIN, 1.0, lit_rgb.w);
    // stones that stand out of it, and what the water does below them
    vec2 side = vec2(-way.y, way.x), from_her = top - her.xy;
    float collar = smoothstep(-0.30, -0.06, stone.x), tail = 0.0;
    if (swimmer.x == 0.0) collar = max(collar, smoothstep(0.52, 0.40, length(from_her)) * step(0.05, deep)); // and round her knees
    float drawn = threads(place, way, speed, px_m), line = drawn + 0.05 * (rough_at(place, 33.0) - 0.5);
    if (line > 0.490 && line < 0.590) { // elsewhere a wake changes nothing
        for (int i = 1; i < 8; i += 2) { // behind it the water runs apart
            float far = 0.17 * float(i);
            float edges = max(near_river_stone(place - way * far + side * far * 0.32), near_river_stone(place - way * far - side * far * 0.32));
            tail = max(tail, smoothstep(-0.20, 0.15, edges) * (1.0 - 0.13 * float(i)));
        }
        tail *= smoothstep(0.05, 0.3, speed) * step(-0.3, water.w);
    }
    float bright = smoothstep(0.525, 0.590, line + 0.035 * tail), foam = smoothstep(0.50, 0.56, drawn + 0.05 * (collar - 0.6));
    float edge = deep > 0.045 ? 0.0 : 0.7 * smoothstep(0.045, 0.01, deep) * smoothstep(0.52, 0.66, rough_at(place - way * screen.w * 0.2, 3.0) + 0.12);
    foam = max(foam * collar, 0.6 * edge);
    // where it runs into the sea: the colour of that comes in, and a thin line of waves breaks against it
    float over_sea = vPos.z + deep - sea_ends(top, deep, vPos.z + deep), met = smoothstep(0.22, 0.02, over_sea);
    foam = max(foam, foam_at_mouth(place, over_sea));
    // as the pond of the lane: an even dark body, the sky in it, the green of the water over both
    Heaven sky_ = sky_shown(normalize(vec3(way_in.xy, -way_in.z)), vec2(0.0));
    vec3 heaven = sky_in_water(sky_, mix(vec3(0.28, 1.06, 1.30), vec3(0.30, 1.16, 1.12), direct.w), vec3(0.85, mix(0.024, 0.045, direct.w), 0.07));
    // broken water shows a little of every part of the sky, not its red edge alone
    heaven = mix(heaven, vec3(0.62, 0.86, 1.25) * luminance(heaven) * 0.8, 0.7 * sky_.low);
    vec3 dark = vec3(0.0010, 0.0105, 0.0125) * mix(0.6, 1.5, direct.w) + 0.12 * heaven;
    vec3 colour = (dark * 2.2 + heaven) * (0.45 + 0.9 * smoothstep(0.42, 0.55, drawn));
    dark *= nets(top, deep);
    float clear = exp(-mix(5.5, 1.8, to_light.w * direct.w) * deep); // the sun lights the bed
    vec3 of_sea = vec3(0.022, 0.110, 0.130) * light;
    dark = mix(dark, of_sea * 0.16, met);
    colour = mix(colour, of_sea * (0.40 + 0.9 * smoothstep(0.42, 0.55, drawn)), met);
    colour += (heaven * 3.2 + vec3(0.10, 0.13, 0.14) * light) * bright;
    colour = mix(colour, bed * vec3(0.40, 0.62, 0.66), clear * (1.0 - bright));
    colour = mix(colour, vec3(0.62, 0.70, 0.74) * light, foam);
    float coarse = coarse_at(px_m);
    vec2 mark = signs_on(place, px_m, vec2(0.082, 0.062) * coarse, way, 0.30, 0.92, 32u, FOUR(94, 29, 13, 94));
    vec3 body = mix(dark, bed * mix(0.30, 1.90, to_light.w * direct.w), clear) + colour * 0.16 * max(bright, foam);
    float share = sun_share(normalize(way_in), 0.035), spark = sun_spark(share, mark.y, smoothstep(0.40, 0.60, drawn)) * mark.x;
    return mix(body, colour * (0.70 + 0.6 * mark.y), mark.x) + sun_on_water() * share * (0.04 + 0.08 * mark.x + 1.3 * spark);
}
// the water round a stone does not darken in a shadow, so it does not wholly either
vec3 on_river_stone(vec3 stage) {
    return max(less_orange(stage) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w), 0.40 * less_orange(lit_rgb.rgb) * mix(MOON_GAIN, 1.0, lit_rgb.w));
}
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
// The snow itself: one soft closed white, told by the light on its drifts and by small signs that lie on it.
float snow_high(vec2 place) { return 0.34 * rough_at(place, 31.0) + 0.110 * rough_at(place + 5.0, 9.1) + 0.016 * rough_at(place, 2.3); }
vec3 snow_ground(vec2 place, LandCell cell, float px_m, Lit lit, vec3 form) {
    float STEP_M = 0.10, here = snow_high(place);
    vec3 normal = normalize(form - vec3(snow_high(place + vec2(STEP_M, 0.0)) - here, snow_high(place + vec2(0.0, STEP_M)) - here, 0.0) * 1.5 / STEP_M);
    vec2 roofs = shelter_at(vPos.xy); // what hides the sun of the day hides a part of the sky
    vec3 light = snow_light(stage_facing(lit, normal) * mix(1.0, mix(0.62, 1.0, roofs.x * roofs.y), 1.0 - 0.7 * to_light.w), lit.open * mix(0.55, 1.0, roofs.x * roofs.y), normal);
    // a crystal here and there throws the light to the eye
    vec2 mark = vec2(land_ink(cell, snow_sign(cell.own)), chance(cell.own, 8u));
    float glint = step(0.975, fract(mark.y * 91.7 + dot(eye.xy + origin.xy, vec2(0.37, 0.23)))) * mark.x * (1.0 - smoothstep(0.02, 0.05, px_m));
    // PERF: the ways are a tint of the snow: the earth itself drawn under them took a whole millisecond
    vec3 trodden = mix(vec3(1.0), vec3(0.50, 0.40, 0.33), 0.85 * snow_trodden(place - mod(origin.xy, 1024.0), place, vSnow));
    return (snow_seen(light, mark) + light * 1.1 * glint * lit.not_shaded) * trodden;
}
vec3 under_clouds(vec3 water, vec2 xy) { // foam stays white
    return water * mix(1.0, mix(cloud_light(xy), 1.0, smoothstep(0.25, 0.50, luminance(water))), to_light.w);
}
void main() {
    vec2 xy = vPos.xy, place = to_world(xy);
    vec3 way_in = vPos - eye.xyz;
    float far = length(way_in), px_m = far / screen.z;
    if (HAS_RAIN && vUnder > 0.0 && flood.y > 0.0 && puddle_at(xy - way_in.xy * (vUnder / -way_in.z)) > 0.0) discard; // seen through a puddle of the ring above
    seen_from_m = max(far, fwd.w);
    vec4 water = water_at(xy);
    float z = height_at(xy);
    if (LAND == LAND_OPEN) { // the long way below comes to the same
        float deep = abs(fresh.z - z - water.x) < 0.3 ? max(fresh.z - vPos.z, 0.01) : frayed(place, water.x);
        vec2 top = xy + way_in.xy / way_in.z * deep;
        outColour = vec4((BLACK + under_clouds(still_water(top, vPos.z + deep, deep, vec3(0.0), px_m), xy)) * world_left(), 1.0);
        return;
    }
    if (IS_PLAIN) water.xyz = vec3(-LOOK_DEEP_M, 0.0, 0.0);
    // The pond is level, whatever its bed is like; and the rings of the land dip a little where they meet.
    bool is_pond = HAS_WATER && length(water.yz) < STILL_MPS && abs(fresh.z - z - water.x) < 0.3;
    float ends = !HAS_WATER ? origin.w : sea_ends(xy, water.x, z + water.x);
    if (HAS_WATER && z < origin.w && z + water.x < ends) { // a bed under the sea, but at a mouth the eye may meet the river over it first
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
    water.x = frayed(place, water.x);
    if (HAS_WATER && over_sea > 0.0) water.x = max(water.x, ends + 0.005 - z); // there sea.glsl leaves the bed to the river
    bool is_wet = HAS_WATER && water.x > 0.0 && z + water.x > ends;
    if (is_wet && is_pond) water.x = max(fresh.z - vPos.z, 0.01);
    vec2 top = xy + way_in.xy / way_in.z * max(water.x, 0.0); // the eye meets the surface before the bed
    LandCell cell = is_wet ? land_cell(vec3(top, vPos.z + water.x), vec2(0.0), 0.0) : land_cell(vPos, vRise, 0.0);
    vec4 stone = !IS_PLAIN && water.x > -2.0 ? river_stone(to_world(top)) : vec4(-1.0);
    if (!IS_PLAIN && stone.x > 0.0) { // nothing is seen of what is under it
        vec3 stage = stage_of(vec3(top, vPos.z + max(water.x, 0.0) + 0.1), vec3(0.0, 0.0, 1.0));
        outColour = vec4((BLACK + boulder_over(vec3(0.0), to_world(top), stone, RIVER_STONE_M, on_river_stone(stage), cell, 0.85)) * world_left(), 1.0);
        return;
    }
    vec3 up = vec3(0.0, 0.0, 1.0);
    bool is_still = is_wet && length(water.yz) < STILL_MPS;
    if (is_wet && water.x > (is_still ? 0.40 : 0.75)) { // PERF: the bed is not seen, so nothing of it is asked for
        vec3 there = vec3(top, vPos.z + water.x);
        Lit light = is_still ? Lit(1.0, 1.0, 1.0, vec3(0.0)) : lit_place(lit_at(there, up), there, up); // still water has a light of its own
        vec3 seen = under_clouds(water_over(water, top, stone, light, vec3(0.0), px_m, way_in), xy);
        if (stone.x > -0.45) seen = boulder_over(seen, to_world(top), stone, RIVER_STONE_M, vec3(0.0), cell, 0.85); // its shade
        outColour = vec4((BLACK + seen) * world_left(), 1.0);
        return;
    }
    if (is_wet) { // the waves bend the picture of the bed
        vec2 aside = bent_by_waves(top, water.x);
        xy += aside;
        place += aside;
    }
    vec3 pos = vPos;
    vec2 here = place; // of the pixel itself: a stone keeps its round outline
    if (!is_wet) { // the rest of the dry ground is asked for in the middle of a cell
        pos += vec3(cell.aside, dot(cell.aside, vForm.xy));
        xy = pos.xy;
        place = to_world(xy);
        z += dot(cell.aside, vForm.xy);
    }
    float white = 0.0; // how much of the ground the snow hides
    if (HAS_SNOW && !is_wet) {
        white = snow_white(vSnow, place);
        vec3 way_up = normalize(vec3(-vForm.xy, 1.0));
        if (white > 0.99) { // PERF: most of it, and all that is dear is under it
            outColour = vec4((BLACK + snow_ground(place, cell, px_m, lit_place(lit_at(pos, way_up), pos, way_up), way_up)) * world_left(), 1.0);
            return;
        }
    }
    vec2 frays; // so far off are the kinds of ground asked for: their borders are not straight
    int kind = kind_at(xy, place, water, z, frays);
    vec3 form = normalize(vec3(-vForm.xy, 1.0));
    vec2 rained = !HAS_RAIN || is_wet || kind == SAND || kind == WET_SAND ? vec2(0.0, -1.0) : rain_on(xy);
    if (HAS_RAIN && rained.y > 0.0) discard; // a hole for pond.glsl
    float not_shaded = is_wet ? lit_at(vec3(top, vPos.z + water.x), up) : lit_at(pos, form); // the shadow maps are asked once
    Lit lit = lit_place(not_shaded, pos, form);
    float wet = max(smoothstep(-0.14, -0.02, water.x), kind == WET_SAND ? mix(0.35, 0.85, smoothstep(0.34, 0.06, z - origin.w)) : 0.0);
    wet = max(wet, rained.x);
    bool is_burnt = !is_wet && burns.x > 0.0 && burnt_hides(burnt_at(vPos.xy).x, vPos.xy) >= 1.0; // PERF: nothing of what grew or lay there is seen
    vec4 low = vec4(-1.0); // the low layer of the meadow, up to its edge
    if (!is_burnt && (!HAS_WATER || !is_wet && kind != ROCK && kind != SAND && kind != WET_SAND)) {
        Slow slow = Slow(vGround, vSlow.x, vSlow.y, vSlow.z, vShade);
        vec3 stage = stage_facing(Lit(lit.not_shaded, lit.open, lit.from_sky, lit.lamps / low_grass_gain(lawn_of(tuft_at(xy, vec2(0.0))))), form);
        low = low_grass(xy, cell, slow, stage);
        if (low.a >= 0.0 && low.a < 0.5) {
            LandCell between = land_cell(vPos, vRise, 1.0);
            vec4 more = low_grass(vPos.xy + between.aside, between, slow, stage);
            if (more.a > low.a) low = more;
        }
    }
    vec4 large = vec4(-1.0), small = vec4(-1.0); // stones of the bank
    if (!IS_PLAIN && !is_wet && !is_burnt && (kind == PEBBLES || (water.x > -0.8 && kind != ROCK && water.w > -0.3))) { // they lie over the rim of the bank
        large = bank_stone(here, vec2(0.0), 0.95, 0.42, 63u);
        if (large.x < 0.0) small = bank_stone(here, vec2(4.0), 0.36, 0.75, 62u);
    }
    bool is_hidden = is_burnt || max(large.x, small.x) >= 0.0; // PERF: under a stone nobody sees the ground itself, the dear part
    bool may_be_yard = yards.z > 0.0 && !is_hidden && (kind == EARTH || kind == TRODDEN);
    Yard yard = may_be_yard ? yard_frayed(xy, place) : NO_YARD;
    vec3 seen = is_hidden ? vec3(0.0) : lit_ground(xy, place, yard.is_there ? TRODDEN : kind, yard.is_there ? 0.5 : -water.w, wet, is_wet, lit, frays); // 0.5: no ruts of its own
    if (HAS_WATER && kind == WET_SAND) seen += 0.10 * sky_colour(normalize(vec3(way_in.xy, -way_in.z))) * smoothstep(0.30, 0.02, z - origin.w);
    if (is_wet) {
        seen *= mix(1.0, nets(top, water.x), not_shaded) * 1.5 * kind_signs(place, px_m, kind);
        seen = under_clouds(water_over(water, top, stone, lit, seen, px_m, way_in), xy);
    } else if (!is_burnt) {
        if (!is_hidden) {
            vec2 at = xy + origin.xy; // a carpet of straw: it ends in tongues and islands, not along a line
            float frayed = 0.5 * sin(at.x * 2.3 + 1.7 * sin(at.y * 1.9)) + 0.3 * sin(at.y * 4.1 + 1.5 * sin(at.x * 3.7)) + 0.2 * sin(at.x * 8.3 + 2.0 * sin(at.y * 6.1));
            float fallen = texture(uFallen, (at + 0.5) / vec2(textureSize(uFallen, 0))).r;
            fallen = step(0.01, fallen) * smoothstep(0.28, 0.62, fallen + 0.20 * frayed + 0.25 * (vSlow.y - 0.5));
            seen = mix(seen, luminance(seen) * vec3(1.65, 1.28, 0.66), fallen);
            float sign_ = fallen > 0.5 ? one_of(FOUR(15, 60, 13, 29), cell.own) : soil_sign(kind, place, cell); // straw: / backslash - =
            vec3 green = ground_green() * less_orange(stage_facing(lit, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w);
            vec3 paper = dry_paper(vPos.xy, kind);
            float green_there = tuft_at(xy, vec2(0.0)).r, soil_ink = land_ink(cell, sign_) * quiet_near_her(xy);
            soil_ink *= step(chance(cell.own, 16u), 1.0 - 0.8 * smoothstep(0.0, 0.25, green_there)); // among grass only a few
            if (low.a >= 0.0) seen = mix(paper, low.rgb, low.a);
            else seen = yard.is_there ? yard_ground(yard, seen, paper, cell, sign_, place, green) : land_shown(seen * (kind == EARTH ? 1.0 + 0.7 * lit_rgb.w : 1.0), paper, cell, soil_ink); // or by day its small signs are too dim to read
        }
        vec3 light = less_orange(stage_facing(lit, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w);
        if (!IS_PLAIN && max(large.x, small.x) > -0.45) {
            seen = boulder_over(seen, here, small, 0.36, light, cell, 1.0 - 0.45 * wet);
            seen = boulder_over(seen, here, large, 0.95, light, cell, 1.0 - 0.45 * wet);
        } else if (kind == TRODDEN) {
            seen = boulder_over(seen, here, boulder(here, 0.60, tuft_at(vPos.xy + middle_of(here, 0.60) - here, vec2(0.0)).r > 0.10 ? 0.0 : yard.is_there ? stones_share(vPos.xy, here) : 0.10 - 0.06 * smoothstep(0.6, 0.95, -water.w), 64u), 0.60, light, cell, 0.9);
        }
        if (HAS_WATER && (kind == SAND || kind == WET_SAND)) seen = washed_up(xy, place, cell, seen, stage_facing(lit, up) * mix(MOON_GAIN, 1.0, lit_rgb.w));
        if (HAS_WATER && water.w > 0.05) { // a brook: threads of water between the stones
            vec3 light_here = stage_facing(lit, up) * mix(MOON_GAIN, 1.0, lit_rgb.w);
            float drawn = threads(place, water.yz / max(length(water.yz), 0.05), length(water.yz), px_m);
            float in_it = smoothstep(0.16, 0.42, water.w + 0.25 * (rough_at(place, 5.0) - 0.5));
            float ink = land_ink(cell, one_of(FOUR(94, 29, 13, 94), cell.own)); // ~ = - ~
            seen = mix(seen, (vec3(0.02, 0.05, 0.065) + vec3(0.22, 0.32, 0.38) * smoothstep(0.50, 0.58, drawn)) * light_here * mix(0.10, 1.4, ink), in_it);
        }
    }
    if (!IS_PLAIN && stone.x > -0.45) seen = boulder_over(seen, to_world(top), stone, RIVER_STONE_M, vec3(0.0), cell, 0.85); // its shade
    if (HAS_CRACKS && !is_wet) {
        vec2 crack = cracked(xy, px_m);
        if (crack.x + crack.y > 0.0) {
            vec3 fresh_earth = vec3(0.30, 0.21, 0.125) * less_orange(stage_facing(lit, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w);
            seen = mix(seen, fresh_earth, 0.9 * crack.y) * (1.0 - 0.92 * crack.x);
        }
    }
    if (burns.x > 0.0 && !is_wet) seen = burnt_over(seen, vPos.xy, cell, less_orange(stage_facing(lit, up)) * mix(MOON_GAIN, DAY_GAIN + 0.2, lit_rgb.w));
    if (white > 0.0) seen = mix(seen, snow_ground(place, cell, px_m, lit, form), white);
    outColour = vec4((BLACK + seen) * world_left(), 1.0);
}
#endif
