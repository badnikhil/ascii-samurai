// What water and wet ground throw back. A ray leaves each of their places as a mirror would send it and is followed
// through the picture itself, by its depth, until it is behind something: that is what is seen there. What the picture
// does not hold (beside it, behind something) has no answer: then the water keeps the sky it was drawn with.
// Two passes, glr_rays.c: TRACE finds the light, four pixels to one; the other lays it on the water as signs.
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uPicture, uDepth;
out vec4 outColour;
const int NONE = 0, POND = 1, PUDDLE = 2, STILL = 3, RIVER = 4, WET = 5;
struct Mirror { int kind; vec3 at; vec2 flow; float strong; };

// how far off the picture is there, along the way the camera looks
float far_at(vec2 uv) {
    float z = textureLod(uDepth, uv, 0.0).r * 2.0 - 1.0;
    return 2.0 * ORBIT_FAR_M * ORBIT_NEAR_M / (ORBIT_FAR_M + ORBIT_NEAR_M - z * (ORBIT_FAR_M - ORBIT_NEAR_M));
}
// what mirrors at that place of the picture
Mirror mirror_at(vec2 uv) {
    vec2 off = (uv - 0.5) * screen.xy / screen.z;
    vec3 way = fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    float far = far_at(uv);
    vec3 at = eye.xyz + way * far;
    Mirror none = Mirror(NONE, at, vec2(0.0), 0.0);
    if (way.z > -0.02) return none;
    if (pond.z > 0.0) { // it is a hole in the land: what is seen there lies behind it, or it hides it
        float to = (water_z() - eye.z) / way.z;
        if (far > to - 0.01 && pond_at(eye.xy + way.xy * to) < 1.0) return Mirror(POND, eye.xyz + way * to, vec2(0.0), 1.0);
    }
    if (flood.y > 0.0) { // so is a puddle, but it lies as high as the land round it
        float to = (water_z() - eye.z) / way.z;
        for (int i = 0; i < 2; i++) to = (height_at(eye.xy + way.xy * to) - eye.z) / way.z;
        if (far > to + 0.05 && puddle_at(eye.xy + way.xy * to) > 0.0) return Mirror(PUDDLE, eye.xyz + way * to, vec2(0.0), 1.0);
    }
    if (counts.w == 0) {
        vec4 water = water_at(at.xy);
        float bed = height_at(at.xy), level = bed + water.x;
        water.x = frayed(to_world(at.xy), water.x);
        if (water.x > 0.0 && at.z < level + 0.03 && level > origin.w + 0.05) {
            bool is_still = length(water.yz) < STILL_MPS;
            vec3 top = at + way * ((level - at.z) / way.z);
            return Mirror(is_still ? STILL : RIVER, top, water.yz, smoothstep(0.0, 0.15, water.x) * (is_still ? 1.0 : 0.6));
        }
    }
    if (flood.z > 0.0 && abs(at.z - height_at(at.xy)) < 0.05) {
        float bare = 1.0 - smoothstep(0.05, 0.4, tuft_at(at.xy, vec2(0.0)).r);
        float wet = smoothstep(0.1, 0.8, rain_on(at.xy).x) * bare;
        if (wet > 0.0) return Mirror(WET, at, vec2(0.0), wet);
    }
    return none;
}

#ifdef TRACE
const float REACH_M = 6.0, THICK_M = 0.30; // how far a ray is followed; how thick what it meets is taken to be
const float MOON_WIDE = 0.020; // by eye: half of it, as a slope; four times the true one
const vec2 MOON_HANGS = vec2(0.068, -0.092); // where in the picture calm water shows it: slopes to the right and up

vec3 normal_of(Mirror m, float px_m) {
    vec2 place = to_world(m.at.xy);
    if (m.kind == WET) { // it lies as rough as earth does
        vec2 rough = vec2(rough_at(place, 2.3), rough_at(place + 7.0, 2.3)) - 0.5;
        return normalize(vec3(rough * 0.16, 1.0));
    }
    vec2 slope = swell_slope(place, screen.w);
    if (m.kind == RIVER) { // the threads that wild_land.glsl draws, as ridges
        float speed = length(m.flow), here = threads(place, m.flow / speed, speed, px_m);
        const float STEP_M = 0.06;
        slope = vec2(threads(place + vec2(STEP_M, 0.0), m.flow / speed, speed, px_m), threads(place + vec2(0.0, STEP_M), m.flow / speed, speed, px_m)) - here;
        slope *= 1.4 / STEP_M;
    }
    // the small ones that the swell carries: they break the picture into pieces and leave it where it is
    vec2 lies = vec2(dot(place, right.xy), 2.2 * dot(place, normalize(fwd.xy)));
    vec2 fine = 0.075 * (vec2(rough_at(lies + vec2(0.11, 0.17) * screen.w, 5.0), rough_at(lies - vec2(0.13, 0.15) * screen.w, 5.0)) - 0.5);
    vec2 drops = flood.z > 0.0 ? 0.030 * sin(place.yx * vec2(23.0, 19.0) + screen.w * vec2(9.0, 11.0)) : vec2(0.0);
    return normalize(vec3(-slope * 0.009 + fine + drops, 1.0));
}
vec2 on_picture(vec4 at) { return at.xy / at.w * 0.5 + 0.5; }
// what the ray meets; w: how sure that is, 0..1
vec4 met_by(vec3 from, vec3 ray, float jitter, bool is_rough) {
    vec4 start = to_screen * vec4(from, 1.0), going = to_screen * vec4(ray, 0.0);
    int steps = int(mix(9.0, 14.0, quality[QUALITY_TRACED]) + 0.5);
    float reach = min(REACH_M, 2.6 * ORBIT_HALF_VIEW * start.w), was_m = 0.0;
    for (int i = 0; i < steps; i++) {
        float along = reach * pow((float(i) + jitter) / float(steps), 1.4);
        vec4 at = start + going * along;
        vec2 uv = on_picture(at);
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float behind = at.w - far_at(uv);
        if (behind > 0.0 && behind < THICK_M + along - was_m) {
            float before = was_m, after = along;
            for (int k = 0; k < 4; k++) { // where it went in
                float middle = 0.5 * (before + after);
                at = start + going * middle;
                if (at.w > far_at(on_picture(at))) after = middle; else before = middle;
            }
            at = start + going * after;
            uv = on_picture(at);
            if (at.w - far_at(uv) < 0.10 + 0.35 * along) { // else it passes behind something thin near by; far off one had rather see the side that is known
                vec2 edge = smoothstep(vec2(0.0), vec2(0.10), min(uv, 1.0 - uv)), px = 1.0 / screen.xy;
                vec3 sum = vec3(0.0);
                for (int tap = 0; tap < 4; tap++) sum += textureLod(uPicture, uv + (vec2(tap & 1, tap >> 1) * 2.0 - 1.0) * px * (is_rough ? vec2(2.0, 9.0) : vec2(1.0)), 0.0).rgb;
                return vec4(sum * 0.25, edge.x * edge.y * (1.0 - smoothstep(0.7, 1.0, along / reach)));
            }
        }
        was_m = along;
    }
    return vec4(0.0);
}
// The lamps in what is wet: a long streak towards whoever looks, for every grain of the ground throws it a little elsewhere.
vec3 streaks_at(vec3 pos, vec3 ray, float narrow) {
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        if (i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0) continue; // a door is a wall of light: the ray itself finds it
        vec3 to = lamp_now[i].xyz - pos;
        float far = length(to), aside = dot(to / far - ray, right.xyz), over = to.z / far - ray.z;
        float light = lamp_now[i].w * exp(-aside * aside * narrow - over * over * 2.4) / (0.6 + 0.35 * far);
        if (light < 0.004) continue;
        if (i < LAMPS_WITH_SHADOW) light *= lamp_free(i, pos + vec3(0.0, 0.0, 0.05), lamp_now[i].xyz);
        sum += light;
    }
    return WARM * sum;
}
// The moon as a disc. The camera never looks towards the true one: its image is hung where the camera can see it, but it
// is there only when the moon is up, and as full as that is.
vec3 moon_at(vec3 ray) {
    float shines = to_light.w * smoothstep(0.02, 0.15, to_light.z) * (1.0 - direct.w) * step(0.01, distance(to_light.xyz, to_sun.xyz));
    if (shines <= 0.0) return vec3(0.0);
    vec3 seen = fwd.xyz + right.xyz * MOON_HANGS.x + up.xyz * MOON_HANGS.y;
    seen = normalize(vec3(seen.xy, -seen.z));
    vec3 side = right.xyz, over = cross(side, seen);
    vec2 off = vec2(dot(ray - seen, side), dot(ray - seen, over)) / MOON_WIDE;
    float far2 = dot(off, off);
    if (far2 > 1.0) return vec3(0.0);
    float full = dot(to_sun.xyz, to_light.xyz); // -1: the sun stands behind whoever looks
    float lit = dot(vec3(off.x, off.y, sqrt(1.0 - far2)), vec3(sqrt(max(1.0 - full * full, 0.0)), 0.0, -full));
    float seas = 0.75 + 0.35 * sin(off.x * 4.0 + 2.0 * sin(off.y * 3.0)) * sin(off.y * 5.0 + 1.0);
    return vec3(0.80, 0.90, 1.0) * seas * shines * smoothstep(-0.05, 0.15, lit) * smoothstep(1.0, 0.75, far2);
}
void main() {
    outColour = vec4(0.0);
    Mirror m = mirror_at(vUv);
    if (m.kind == NONE) return;
    vec3 way = m.at - eye.xyz;
    float far = length(way), px_m = far / screen.z;
    way /= far;
    seen_from_m = far;
    vec3 ray = reflect(way, normal_of(m, px_m)), calm = vec3(way.xy, -way.z);
    ray.z = max(ray.z, 0.05);
    // By eye: true water gives back a fiftieth where one looks down on it, and one would see nothing. It does grow at a flat angle.
    float flat_ = 1.0 - max(-way.z, 0.0), gives = m.strong * min(0.55 + 1.4 * flat_ * flat_, 1.0);
    vec4 met = met_by(m.at + vec3(0.0, 0.0, 0.02), normalize(ray), 0.7 + 0.3 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), m.kind == WET);
    vec3 light = met.rgb * met.a;
    // on water the swell breaks it into pieces, on earth the grain spreads it
    float turned = m.kind == WET ? 2.4 : 1.1 * smoothstep(0.40, 0.75, swell(to_world(m.at.xy) * 1.7, screen.w));
    light += streaks_at(m.at, ray, m.kind == WET ? 220.0 : 900.0) * turned * world_left(true);
    if (m.kind != WET) light += moon_at(normalize(mix(calm, ray, 0.09))) * (1.0 - met.a) * world_left() * 0.27;
    outColour = vec4(light, met.a) * gives;
}
#else
uniform sampler2D uGlow;  // what TRACE has found
uniform vec2 uFoundPx;    // so much of it is in use
vec4 found_at(vec2 uv) { return textureLod(uGlow, clamp(uv * uFoundPx, vec2(0.5), uFoundPx - 0.5) / vec2(textureSize(uGlow, 0)), 0.0); }
void main() {
    vec4 near = found_at(vUv);
    if (max(luminance(near.rgb), 0.1 * near.a) < 0.003) discard; // nothing that the eye would find
    Mirror m = mirror_at(vUv);
    if (m.kind == NONE) discard;
    float px_m = length(m.at - eye.xyz) / screen.z;
    seen_from_m = px_m * screen.z;
    vec2 place = to_world(m.at.xy), across = right.xy, ahead = normalize(fwd.xy);
    if (m.kind == RIVER && river_stone(place).x > 0.0) discard;
    // The sign belongs to its place on the water and never changes; the picture runs through the signs as light.
    bool is_wet = m.kind == WET;
    vec2 cell_m = (is_wet ? vec2(0.050, 0.125) : vec2(0.046, 0.086)) * exp2(max(ceil(log2(px_m / 0.0100)), 0.0));
    vec2 grid = vec2(dot(place, across), dot(place, ahead)) / cell_m;
    if (is_wet) grid.y += 7.0 * chance(hash_u(uint(int(floor(grid.x)) + 65536)), 0u); // no rows: they made a mat of it
    vec2 cell = floor(grid), at = grid - cell;
    uint own = hash_at(ivec2(cell), 117u);
    vec2 off = (0.5 - at) * cell_m;
    vec4 there = to_screen * vec4(m.at + vec3(across * off.x + ahead * off.y, 0.0), 1.0);
    vec4 found = found_at(there.xy / there.w * 0.5 + 0.5);
    float ink;
    if (is_wet) { // drops and runs of water between the crumbs, thick in some places and lost in others
        float film = smoothstep(0.42, 0.62, 0.5 * rough_at(place, 5.0) + 0.5 * rough_at(place, 1.3) + 0.10 * (chance(own, 8u) - 0.5));
        ink = sign_ink(one_of((own & 4u) == 0u ? FOUR(92, 1, 27, 26) : FOUR(8, 9, 92, 7), own >> 5), at, cell_m.x / px_m); // | ! ; : ( ) | '
        outColour = vec4(found.rgb * (0.14 + 2.6 * ink * film * (0.5 + chance(own, 16u))), 0.0);
        return;
    }
    ink = sign_ink(one_of((own & 4u) == 0u ? FOUR(3, 24, 40, 56) : FOUR(56, 5, 46, 11), own >> 5), at, cell_m.x / px_m); // # 8 H X X % N +
    outColour = vec4(near.rgb * 0.30 + found.rgb * 2.2 * ink * (0.7 + 0.6 * chance(own, 8u)), 0.80 * near.a);
}
#endif
#endif
