// The ground and the fresh water of the wild land. Where people keep it, it is land.glsl.
#ifdef VERTEX
out vec3 vPos;
void main() {
    bool hole;
    vPos = land_point(hole);
    gl_Position = hole ? vec4(2.0, 2.0, 2.0, 1.0) : to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
out vec4 outColour;
const float DAY_GAIN = 0.62; // she leads
const float MOON_GAIN = 3.4; // the moon must still draw the shape of the land
// as in ground_material.h
const int EARTH = 0, SAND = 1, WET_SAND = 2, ROCK = 3, PEBBLES = 4, LITTER = 5, SHEATHS = 6, MUD = 7, TRODDEN = 8;
// The signs of each: close ones that shut the surface, and larger ones strewn over them. code - 32
const ivec4 CLOSE[9] = ivec4[](
    ivec4(5, 3, 10, 6), ivec4(5, 26, 10, 27), ivec4(94, 29, 5, 13), ivec4(3, 5, 29, 15), ivec4(6, 16, 5, 32),
    ivec4(6, 5, 10, 94), ivec4(15, 29, 60, 5), ivec4(94, 29, 5, 63), ivec4(5, 3, 6, 10));
const ivec4 STREWN[9] = ivec4[](
    ivec4(12, 27, 2, 94), ivec4(14, 94, 13, 7), ivec4(94, 13, 63, 94), ivec4(15, 60, 13, 63), ivec4(79, 16, 8, 67),
    ivec4(12, 8, 94, 9), ivec4(15, 60, 8, 13), ivec4(94, 63, 8, 13), ivec4(12, 14, 94, 26));
const vec3 TINT[9] = vec3[](
    vec3(0.150, 0.100, 0.062), vec3(0.520, 0.390, 0.235), vec3(0.170, 0.142, 0.115), vec3(0.270, 0.270, 0.290),
    vec3(0.230, 0.225, 0.215), vec3(0.200, 0.092, 0.040), vec3(0.300, 0.240, 0.120), vec3(0.085, 0.078, 0.050),
    vec3(0.390, 0.268, 0.165));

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
// Which way the ripples of the sand run, and where in a ripple a place is
float ripple_at(vec2 place) {
    vec2 bent = vec2(grain(place, 21.0).r, grain(place + 7.0, 34.0).r) - 0.5;
    return dot(place, vec2(0.42, 0.91)) * 19.0 + bent.x * 15.0 + bent.y * 34.0;
}
const float ROCK_M = 1.9;
vec2 rock_beds(vec2 place) { // the blocks lie longer than they are deep
    return vec2(dot(place, vec2(0.80, 0.60)), dot(place, vec2(-0.60, 0.80)) * 1.8) + (grain(place, 13.0).rg - 0.5) * 0.4;
}
// The small shape of the ground. x: how high, metres; y: how bright by itself, about 1
vec2 shape_of(int kind, vec2 place, float trodden) {
    float broad = grain(place, 63.0).r, rough = grain(place, 9.0).r, fine = grain(place, 2.6).r;
    float tone = 0.45 + 1.1 * broad, high = 0.05 * rough + 0.02 * fine;
    if (kind == SAND || kind == WET_SAND) {
        float phase = ripple_at(place), whole = smoothstep(0.30, 0.62, grain(place + 31.0, 27.0).r);
        high = 0.09 * rough + (0.034 * sin(phase) + 0.009 * sin(2.0 * phase + 1.0)) * whole;
        tone = 0.72 + 0.4 * broad + 0.24 * whole * sin(phase + 0.8) + 0.25 * (fine - 0.5);
        if (kind == WET_SAND) { high *= 0.35; tone = 0.7 + 0.5 * rough; }
    } else if (kind == ROCK) {
        vec2 warped = rock_beds(place);
        vec3 block = stones(warped, ROCK_M, 1.0, 0.16), part = stones(warped + 5.0, 0.70, 1.0, 0.13);
        vec3 mass = stones(warped + 9.0, 5.2, 1.0, 0.10);
        float open_ = smoothstep(0.36, 0.60, grain(place + 17.0, 23.0).r); // elsewhere the blocks have grown together
        float crack = mix(1.0, smoothstep(0.015, 0.08, block.z), open_) * mix(1.0, smoothstep(0.01, 0.06, part.z), 0.6 * (1.0 - open_));
        crack *= smoothstep(0.010, 0.045, mass.z);
        // ledges: it breaks off in steps, each with a bright lip over a dark foot
        float step_ = fract((height_at(place - mod(origin.xy, 1024.0)) + 0.55 * (rough - 0.5) + 0.35 * block.y) / 0.85);
        float ledge = 1.0 - 0.80 * smoothstep(0.20, 0.10, step_) + 0.55 * smoothstep(0.80, 0.97, step_);
        vec2 leans = vec2(cos(block.y * 6.28), sin(block.y * 6.28)) * 0.55 + vec2(cos(part.y * 6.28), sin(part.y * 6.28)) * 0.22;
        high = 0.14 * block.x + 0.03 * part.x + 0.03 * fine + dot(place, leans); // each face looks another way
        tone = ledge * (0.45 + 0.55 * mix(mass.y, fract(block.y * 7.0), 0.35 + 0.4 * open_) * 1.7) * (0.8 + 0.4 * part.y) * (0.04 + 0.96 * crack) * (0.75 + 0.5 * rough);
    } else if (kind == PEBBLES) {
        vec3 big = stones(place, 0.46, 0.30, 0.42), small = stones(place + 3.0, 0.21, 0.95, 0.62);
        bool is_big = big.x > 0.25; // round, not of the shape of its cell
        high = is_big ? 0.03 + 0.10 * big.x : 0.045 * small.x;
        tone = is_big ? 0.75 + 0.75 * big.y : (0.35 + 0.95 * small.y) * smoothstep(0.12, 0.55, small.x);
        tone *= 0.7 + 0.6 * broad;
    } else if (kind == TRODDEN) {
        float middle = smoothstep(0.55, 0.95, trodden);
        float rut = exp(-pow((trodden - 0.80) / 0.055, 2.0)) * smoothstep(0.35, 0.6, grain(place, 24.0).r + 0.1);
        vec3 stone = stones(place, 0.34, 0.16 - 0.08 * middle, 0.5);
        float line = abs(grain(place, 15.0).r - 0.5), root = smoothstep(0.022, 0.004, line) * smoothstep(0.85, 0.6, trodden);
        high = 0.05 * rough * (1.0 - 0.6 * middle) + 0.018 * fine - 0.05 * middle - 0.09 * rut + 0.07 * stone.x + 0.05 * root;
        tone = (0.50 + 0.35 * broad + 0.62 * middle) * (0.75 + 0.5 * fine) * (1.0 - 0.6 * rut);
        tone = mix(tone, 1.0 + 0.7 * stone.y, smoothstep(0.1, 0.4, stone.x));
        tone = mix(tone, 0.45, root * 0.7);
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
vec3 lit_ground(vec2 xy, vec2 place, int kind, float trodden, float wet) {
    vec2 way = to_light.xy / max(length(to_light.xy), 0.05);
    const float STEP_M = 0.035;
    vec2 here = shape_of(kind, place, trodden), there = shape_of(kind, place + way * STEP_M, trodden);
    float rise = clamp((there.x - here.x) / STEP_M, -1.0, 1.0); // towards the light: this side turns from it
    vec3 normal = normal_at(xy, 1.5);
    normal = normalize(vec3(normal.xy * 1.8, normal.z)); // told a little more strongly than it is
    float around = 0.25 * (height_at(xy + vec2(3.0, 0.0)) + height_at(xy - vec2(3.0, 0.0)) + height_at(xy + vec2(0.0, 3.0)) + height_at(xy - vec2(0.0, 3.0)));
    float z = height_at(xy), hollow = clamp(1.0 - 1.3 * (around - z), 0.55, 1.25);
    vec4 tuft = textureLod(uTuftMap, (xy + (grain(place, 7.0).rg - 0.5) * 2.2 + (grain(place, 1.3).rg - 0.5) * 0.8 - map.xy) / map.zw, 0.0);
    vec3 tint = TINT[kind];
    if (kind != ROCK) tint = mix(tint, vec3(0.085, 0.105, 0.040), 0.75 * smoothstep(0.10, 0.6, tuft.r)); // under the grass
    vec3 stage = stage_of(vec3(xy, z), normal) * mix(0.45, 1.0, stand_shade(xy, 0.0));
    float slant = clamp(1.0 - 0.95 * rise, 0.18, 1.9);
    vec3 seen = tint * max(here.y, 0.05) * slant * hollow * mix(1.0, 0.42, wet) * (stage + 0.05);
    seen *= mix(MOON_GAIN, DAY_GAIN, lit_rgb.w);
    return mix(mix(luminance(seen) * vec3(0.62, 0.98, 1.70), seen, 0.38), seen, lit_rgb.w); // little colour by the moon
}
vec4 kind_signs(vec2 place, float px_m, int kind) { // x: ink, y: how bright this sign is
    vec2 dir = vec2(0.91, -0.42);
    float turn = 6.28;
    if (kind == SAND || kind == WET_SAND) turn = 0.9;
    if (kind == ROCK) { // hatched, each face its own way
        float a = 6.28 * stones(rock_beds(place), ROCK_M, 1.0, 0.16).y;
        dir = vec2(cos(a), sin(a));
        turn = 0.5;
    }
    vec2 small = kind == SAND || kind == WET_SAND ? vec2(0.036, 0.050) : vec2(0.048, 0.066);
    float coarse = max(px_m / 0.0098, 1.0); // seen from far away they are larger, or they would be dust
    small *= coarse;
    vec2 low = signs_on(place, px_m, small, dir, turn, 1.0, 11u, CLOSE[kind]);
    vec2 mid = signs_on(place + 0.37, px_m, small * 1.45, dir, turn, 0.62, 12u, CLOSE[kind]);
    vec2 top = signs_on(place + 0.71, px_m, small * 1.9, dir, turn, 0.40, 13u, STREWN[kind]);
    // each lot is brighter than what it lies on, so that every sign can be read
    vec2 seen = vec2(low.x, 0.26 + 0.16 * low.y);
    seen = mix(seen, vec2(1.0, 0.55 + 0.45 * mid.y), mid.x);
    seen = mix(seen, vec2(1.0, 1.05 + 0.85 * top.y), top.x);
    if (kind == SAND || kind == WET_SAND || kind == ROCK) seen.y = mix(0.85, seen.y, 0.55); // of one piece: the form leads
    return vec4(seen, top);
}
int kind_at(vec2 xy, vec2 place, vec4 water) {
    vec2 aside = (grain(place, 11.0).rg - 0.5) * 2.8 + (grain(place, 2.1).rg - 0.5) * 1.5;
    float ragged = 0.5 + 0.32 * (grain(place, 6.0).r - 0.5) + 0.25 * (grain(place, 1.7).r - 0.5);
    if (-water.w > ragged) return TRODDEN;
    int kind = ground_at(xy + origin.xy + aside);
    if (kind == TRODDEN) kind = EARTH;
    if (water.x > -0.22 - 0.25 * (grain(place, 5.0).r - 0.5)) return PEBBLES; // the bank
    float above = height_at(xy) - origin.w; // the sea washes the sand in a bent line
    if (kind == SAND || kind == WET_SAND) kind = above < 0.26 + 0.18 * (grain(place, 17.0).r - 0.5) ? WET_SAND : SAND;
    return kind;
}
// what the sea has left on the sand: shells everywhere, weed in a line as high as the last flood
vec3 washed_up(vec2 xy, vec2 place, float px_m, int kind, vec3 seen, vec3 light) {
    if (kind != SAND && kind != WET_SAND) return seen;
    float above = height_at(xy) - origin.w;
    float line = exp(-pow((above - 0.42 - 0.12 * (grain(place, 19.0).r - 0.5)) / 0.018, 2.0)) * smoothstep(0.42, 0.62, grain(place, 8.0).r);
    vec2 weed = signs_on(place + 0.2, px_m, vec2(0.09, 0.12), vec2(0.91, -0.42), 4.0, 0.7 * line, 21u, ivec4(94, 91, 6, 93));
    vec2 shell = signs_on(place + 0.9, px_m, vec2(0.080, 0.095), vec2(1.0, 0.0), 6.28, 0.010 + 0.07 * line, 22u, ivec4(8, 67, 32, 10));
    seen = mix(seen, vec3(0.060, 0.062, 0.024) * light, weed.x);
    return mix(seen, vec3(0.62, 0.55, 0.47) * light, shell.x);
}

// the current as an ink brush draws it: noise drawn out along the way of the water, which goes with it
float threads(vec2 place, vec2 way, float speed) {
    float sum = 0.0;
    for (int k = 0; k < 2; k++) { // two pictures in turn, each carried along for a while and then set back
        float phase = fract(screen.w / 2.4 + 0.5 * float(k)), one = 0.0;
        vec2 at = place - way * speed * 2.4 * (phase - 0.5) + float(k) * 5.3;
        for (int i = -6; i <= 6; i++) one += grain(at + way * float(i) * 0.24, 8.0).g;
        sum += one / 13.0 * (1.0 - abs(2.0 * phase - 1.0));
    }
    return sum;
}
vec3 water_over(vec4 water, vec2 bed_place, vec3 bed, float px_m, vec3 way_in) {
    vec2 top = vPos.xy - way_in.xy / way_in.z * water.x, place = to_world(top); // the eye meets the surface first
    float speed = length(water.yz), deep = water.x;
    vec2 way = speed > 0.02 ? water.yz / speed : vec2(0.91, -0.42);
    vec3 light = stage_of(vec3(top, vPos.z + deep), vec3(0.0, 0.0, 1.0)) * mix(MOON_GAIN, 1.0, lit_rgb.w);
    // stones that stand out of it, and what the water does below them
    float shoal = smoothstep(0.75, 0.15, deep);
    vec3 rock = stones(place, 0.75, 0.13 * shoal, 0.55);
    float white = smoothstep(0.12, 0.38, rock.x);
    for (int i = 1; i < 5; i++) white = max(white, stones(place - way * 0.28 * float(i), 0.75, 0.13 * shoal, 0.55).x * (1.0 - 0.2 * float(i)));
    white *= smoothstep(0.05, 0.3, speed);
    float drawn = speed > 0.05 ? threads(place, way, speed) : 0.5 + 0.12 * sin(dot(place, vec2(0.42, 0.91)) * 5.0 + 6.0 * grain(place + screen.w * 0.05, 17.0).r);
    float calm = grain(place - way * speed * 0.0, 33.0).r;
    float bright = smoothstep(0.530, 0.585, drawn + 0.05 * (calm - 0.5)), foam = smoothstep(0.535, 0.57, drawn + 0.05 * white);
    float edge = smoothstep(0.06, 0.01, deep) * smoothstep(0.45, 0.62, grain(place - way * screen.w * 0.2, 3.0).r + 0.12);
    foam = max(foam * smoothstep(0.1, 0.5, white), 0.8 * edge);
    // dark, with the sky in it
    vec3 mirrored_way = vec3(way_in.xy, -way_in.z);
    vec3 sky_in = sky_colour(normalize(mirrored_way + vec3(0.25 * way * (drawn - 0.5) * 8.0, 0.0)));
    vec3 body = vec3(0.012, 0.042, 0.058) * light + 0.16 * sky_in * (0.5 + 0.9 * calm);
    vec3 colour = body * (0.55 + 0.9 * smoothstep(0.42, 0.56, drawn));
    colour += (vec3(0.20, 0.31, 0.36) * light + 0.55 * sky_in) * bright;
    colour = mix(colour, bed * vec3(0.40, 0.62, 0.66), exp(-5.5 * deep) * (1.0 - bright));
    colour = mix(colour, vec3(0.62, 0.70, 0.74) * light, foam);
    if (rock.x > 0.42) { // lit from above, dark and wet at the foot
        vec2 to_sun_ = to_light.xy / max(length(to_light.xy), 0.05);
        float rise = stones(place + to_sun_ * 0.05, 0.75, 0.13 * shoal, 0.55).x - rock.x;
        vec4 signs = kind_signs(place, px_m, PEBBLES);
        return vec3(0.24, 0.24, 0.235) * light * (0.25 + 0.75 * smoothstep(0.42, 0.9, rock.x)) * clamp(1.0 - 3.0 * rise, 0.3, 1.8) * (0.7 + 0.6 * rock.y) * signs.x * signs.y;
    }
    float coarse = max(px_m / 0.0098, 1.0);
    vec2 low = signs_on(place, px_m, vec2(0.066, 0.052) * coarse, way, 0.35, 1.0, 31u, ivec4(94, 29, 94, 5));
    vec2 over = signs_on(place + 0.5, px_m, vec2(0.095, 0.075) * coarse, way, 0.30, 0.72, 32u, ivec4(94, 29, 13, 94));
    float ink = max(low.x * 0.42, over.x);
    if (ink < 0.25 && deep > 0.12 && uMirror < 0.5) discard; // between them one sees what is mirrored
    return colour * ink * (0.65 + 0.8 * over.y) * mix(2.6, 1.0, lit_rgb.w);
}

void main() {
    vec2 xy = vPos.xy, place = to_world(xy);
    vec3 way_in = vPos - eye.xyz;
    float far = length(way_in), px_m = far / screen.z;
    vec4 water = water_at(xy);
    bool is_wet = water.x > 0.0 && height_at(xy) + water.x > origin.w + 0.02;
    int kind = kind_at(xy, place, water);
    float wet = max(smoothstep(-0.14, -0.02, water.x), kind == WET_SAND ? 0.55 : 0.0);
    vec3 seen = lit_ground(xy, place, kind, -water.w, wet);
    if (kind == WET_SAND) seen += 0.10 * sky_colour(normalize(vec3(way_in.xy, -way_in.z))) * smoothstep(0.30, 0.02, height_at(xy) - origin.w);
    if (is_wet) {
        seen = water_over(water, place, seen, px_m, way_in);
    } else {
        vec4 signs = kind_signs(place, px_m, kind);
        seen *= signs.x * signs.y;
        seen = washed_up(xy, place, px_m, kind, seen, stage_of(vPos, vec3(0.0, 0.0, 1.0)) * mix(MOON_GAIN, 1.0, lit_rgb.w));
        if (water.w > 0.05) { // a brook: threads of water between the stones
            vec3 light_here = stage_of(vPos, vec3(0.0, 0.0, 1.0)) * mix(MOON_GAIN, 1.0, lit_rgb.w);
            float drawn = threads(place, water.yz / max(length(water.yz), 0.05), length(water.yz));
            float in_it = smoothstep(0.16, 0.42, water.w + 0.25 * (grain(place, 5.0).r - 0.5));
            vec2 mark = signs_on(place, px_m, vec2(0.085, 0.068), water.yz / max(length(water.yz), 0.05), 0.3, 0.95, 33u, ivec4(94, 29, 13, 94));
            seen = mix(seen, (vec3(0.02, 0.05, 0.065) + vec3(0.22, 0.32, 0.38) * smoothstep(0.50, 0.58, drawn)) * light_here * mark.x, in_it);
        }
    }
    outColour = vec4(BLACK + seen, 1.0);
}
#endif
