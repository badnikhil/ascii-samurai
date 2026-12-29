// Lanterns and lit doors: the light that falls from them and what stands in its way. look_lamps.c says
// which lamps there are and how they burn, glr_lamps.c draws what each of them sees.
layout(std140) uniform Lamps {
    vec4 lamp_state[LOOK_LAMPS];         // of every lamp of the set: its lean east and north, rad; -; lit
    vec4 lamp_hook[LOOK_LAMPS];          // where it hangs, from the origin
    vec4 lamp_now[LAMPS_SHINING];          // the few that shine here: place from the origin; w: how strong, 0: none
    vec4 lamp_rest[LAMPS_SHINING];         // the same without wind and flicker
    vec4 lamp_inside[LAMPS_WITH_SHADOW];  // behind a door: the flame in the room; w: how much their shadows count
    vec4 lamp_door[LAMPS_WITH_SHADOW];    // squares of its lattice, across and down; how near its shadows begin, 0: no door; w: 1 of a lamp in a room, 2 of its fire, 3 in a room of the village
    vec4 lamp_across[LAMPS_WITH_SHADOW], lamp_up[LAMPS_WITH_SHADOW], lamp_ahead[LAMPS_WITH_SHADOW]; // seen from that flame
    vec4 lamp_halo[LAMPS_SHINING / 4];   // how much each lights the air in the light picture
    vec4 lamp_ground;                    // the land that uLampGround shows: its south-west corner, its side; w: how much light hangs in the air
    ivec4 lamp_count;                    // so many places of lamp_now are in use, some of them empty; y: a bit for each that is an open fire
};
uniform sampler2D uLampGround;
uniform sampler2DArrayShadow uLampDepth; // six ways round for each of the first lamps
const vec3 WARM = vec3(1.0, 0.43, 0.115);
// By eye: how bright the light of a lamp of strength 1 is a metre away, and the most that any place gets
const float LAMP_GAIN = 7.0, LAMP_MOST = 2.8;
vec3 lamp_seen(float sum) { return WARM * LAMP_MOST * (1.0 - exp(-sum * LAMP_GAIN / LAMP_MOST)); }
// A pool under each lamp and black beyond it: the thin light that many lamps throw far would add up to an even brown.
// Asked of each lamp's own light before anything stands in its way: asked of the sum, it made half a shadow a full one.
const vec2 POOL = vec2(0.04, 0.04); // by night and by day: half of this much is seen, and softly more of what is more; by eye
vec2 lamp_pool(vec2 light) { return light * light / (light + mix(POOL.x, POOL.y, lit_rgb.w)); }
const float LAMP_NEAR_M = 0.12, LAMP_WIDER = 1.02; // a face sees a little past its edge, for the soft edge there

// a thing that hangs from a lamp's hook, where the wind holds it; lamp: from 1, 0: stands still
// It is stiff and turns as a whole; were each height only moved aside, it would bend like paper.
vec3 swing_way(vec3 from, uint lamp) { // as lantern_swing_turned
    float lean = lamp == 0u ? 0.0 : length(lamp_state[lamp - 1u].xy);
    if (lean < 1e-5) return from;
    vec2 to = lamp_state[lamp - 1u].xy / lean;
    float along = dot(from.xy, to), s = sin(lean), c = cos(lean);
    return vec3(from.xy + to * (along * (c - 1.0) - from.z * s), from.z * c + along * s);
}
vec3 swung(vec3 pos, uint lamp) {
    if (lamp == 0u) return pos;
    vec3 hook = lamp_hook[lamp - 1u].xyz;
    return hook + swing_way(pos - hook, lamp);
}
// how bright the paper of that lamp is, 0.05 .. 1; 0: of no lamp
float paper_lit(uint lamp) { return mix(0.05, 1.0, smoothstep(0.0, 0.5, shade_rgb.w) * (lamp == 0u ? 1.0 : lamp_state[lamp - 1u].w)); }
float lamps_left() { return mix(0.05, 1.0, shade_rgb.w); }
// paper with no light behind it: by night no more than a pale thing in the dark
float no_light_behind() { return mix(1.0, 0.16, shade_rgb.w); }
vec3 paper_dark(vec3 stage) { return paper_by_day(stage) * no_light_behind(); }

// a way from a lamp as one of the six faces round it sees it: aside, up, ahead
vec3 on_face(vec3 way, int face) {
    float to = (face & 1) == 0 ? 1.0 : -1.0;
    return face < 2 ? vec3(way.yz, way.x * to) : face < 4 ? vec3(way.xz, way.y * to) : vec3(way.xy, way.z * to);
}
int face_of(vec3 way) {
    vec3 a = abs(way);
    return a.x >= a.y && a.x >= a.z ? (way.x > 0.0 ? 0 : 1) : a.y >= a.z ? (way.y > 0.0 ? 2 : 3) : (way.z > 0.0 ? 4 : 5);
}
vec3 on_door(int i, vec3 pos) {
    return vec3(dot(lamp_across[i], vec4(pos, 1.0)), dot(lamp_up[i], vec4(pos, 1.0)), dot(lamp_ahead[i], vec4(pos, 1.0)));
}
// seen: aside, up, ahead -> a place for gl_Position
vec4 lamp_clip(vec3 seen, float near_m) {
    float deep = LAMP_FARTHEST_M - near_m;
    return vec4(seen.xy, ((LAMP_FARTHEST_M + near_m) * seen.z - 2.0 * LAMP_FARTHEST_M * near_m) / deep, seen.z);
}
#ifdef VERTEX
const int LAMP_TAPS = 1; // the letters and blades beside it make the edge soft
#else
const int LAMP_TAPS = LAMP_TAPS_PER_PIXEL;
#endif
// there is no textureLod for such a picture; this one asks for no slopes either
float lamp_read(vec2 at, float layer, float deep) { return textureGrad(uLampDepth, vec4(at, layer, deep), vec2(0.0), vec2(0.0)); }
float lamp_tap(vec3 seen, float near_m, float layer) {
    vec4 clip = lamp_clip(vec3(seen.xy, seen.z - 0.02), near_m);
    vec3 at = vec3(seen.xy / seen.z, clip.z / clip.w) * 0.5 + 0.5;
    if (LAMP_TAPS == 1) return lamp_read(at.xy, layer, at.z);
    // a flame is some 3 cm across: the farther a place, the smaller that looks from there
    float sum = 0.0, wide = 1.0 / float(textureSize(uLampDepth, 0).x) + 0.010 / seen.z;
    for (int i = 0; i < 4; i++) sum += lamp_read(at.xy + (vec2(i & 1, i >> 1) * 1.6 - 0.8 + vec2(i >> 1, -(i & 1)) * 0.5) * wide, layer, at.z);
    return sum * 0.25;
}
// 1 where that lamp's light arrives. off_m: the place, moved off its own surface
float lamp_free(int i, vec3 off_m, vec3 from) {
    vec3 way = off_m - from;
    int face = face_of(way);
    vec3 seen = on_face(way, face);
    if (seen.z < LAMP_NEAR_M) return 1.0;
    seen.xy /= LAMP_WIDER;
    return mix(1.0, lamp_tap(seen, LAMP_NEAR_M, float(i * 6 + face)), lamp_inside[i].w);
}
// inverse square, brought to nothing at the end of its reach
float lamp_falls(float far2, float reach_m) {
    float part = far2 / (reach_m * reach_m), left = max(1.0 - part * part, 0.0);
    return left * left / (far2 + 0.05);
}
float lamp_falls(float far2) { return lamp_falls(far2, LAMP_REACH_M); }
float reach_of(int i) { return clamp(LAMP_REACH_M * lamp_rest[i].w / LAMP_REACHES_ON, LAMP_REACH_M, LAMP_FARTHEST_M); } // as look_lamp_reach_m
// Open fires: a strong light close to the ground, before which all others give way. x: how much falls on a place that
// faces there; y: how much there is, whichever way it faces, without shadow and flicker. Both 0..1.
const vec3 FIRELIGHT = vec3(1.0, 0.39, 0.09);
bool is_fire(int i) { return (lamp_count.y >> i & 1) == 1; }
vec2 fire_on(vec3 pos, vec3 normal) {
    vec2 sum = vec2(0.0);
    if (lamp_count.y == 0) return sum;
    for (int i = 0; i < min(lamp_count.x, LAMPS_WITH_SHADOW); i++) {
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), reach_m = reach_of(i);
        if (!is_fire(i) || far2 > reach_m * reach_m) continue;
        float falls = lamp_falls(far2, reach_m), facing = (dot(normal, way) / sqrt(far2 + 1e-4) + 0.15) / 1.15; // flames are wide
        if (facing > 0.0) sum.x += lamp_now[i].w * falls * facing * lamp_free(i, pos + normal * 0.03, lamp_now[i].xyz);
        sum.y += lamp_rest[i].w * falls;
    }
    return 1.0 - exp(-vec2(0.75, 2.5) * sum);
}
// Through the lattice of a door: bars of light, sharp close to it and softer farther on, for the flame is no point.
float through_door(int i, vec3 pos, vec3 off_m) {
    vec3 seen = on_door(i, off_m);
    float near_m = lamp_door[i].z;
    if (seen.z < near_m || any(greaterThan(abs(seen.xy), vec2(seen.z)))) return 0.0;
    vec2 at = vec2(seen.x, -seen.y) / seen.z * 0.5 + 0.5, bar = abs(fract(at * lamp_door[i].xy - 0.02) - 0.5);
    float soft = 0.02 + 0.06 * (1.0 - near_m / seen.z);
    vec2 open = 1.0 - smoothstep(0.42 - soft, 0.42 + soft, bar);
    vec2 edge = smoothstep(0.0, 0.03, at) * smoothstep(0.0, 0.03, 1.0 - at);
    return open.x * open.y * edge.x * edge.y * lamp_tap(seen, near_m, float(i * 6));
}
const float SHADED_FROM = 0.002; // PERF: fainter light goes everywhere: nobody sees its shadows, and each costs a look at a map
const float DOOR_GLOW = 0.06, DOOR_THROUGH = 24.0; // what the paper scatters, and what comes straight through; by eye

// wrap: how much of it a side gets that looks away, 0 for a wall and more for a blade, which has no side
vec2 lamp_sums(vec3 pos, vec3 normal, vec2 wrap) { // for two things that share a place
    vec2 sum = vec2(0.0);
    vec3 off_m = pos + normal * 0.03;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), reach_m = reach_of(i);
        if (lamp_now[i].w <= 0.0 || far2 > reach_m * reach_m) continue;
        vec2 facing = max(mix(vec2(dot(normal, way) / sqrt(far2 + 1e-4)), vec2(1.0), wrap), 0.0), light = lamp_now[i].w * lamp_falls(far2, reach_m) * facing;
        bool is_door = i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0;
        light = lamp_pool(is_door ? light * DOOR_GLOW : light);
        if (i < LAMPS_WITH_SHADOW) {
            if (is_door) {
                vec3 in_ = lamp_inside[i].xyz - pos;
                float deep2 = dot(in_, in_);
                vec2 faces = max(mix(vec2(dot(normal, in_) / sqrt(deep2)), vec2(1.0), wrap), 0.0);
                light = light * smoothstep(-0.4, 0.4, on_door(i, pos).z) + (max(faces.x, faces.y) > 0.0 && deep2 < LAMP_REACH_M * LAMP_REACH_M ? lamp_pool(lamp_now[i].w * DOOR_THROUGH * faces * lamp_falls(deep2)) * through_door(i, pos, off_m) : vec2(0.0));
            } else if (max(light.x, light.y) > SHADED_FROM && lamp_inside[i].w > 0.0) {
                light *= lamp_free(i, off_m, lamp_now[i].xyz);
            }
        }
        sum += light;
    }
    return sum;
}
float lamp_sum(vec3 pos, vec3 normal, float wrap) { return lamp_sums(pos, normal, vec2(wrap)).x; }
const float ON_SOIL = 0.30, ON_BLADES = 0.60; // crumbs and blades: some of them face any lamp
vec3 lamp_light(vec3 pos, vec3 normal) { return lamp_seen(lamp_sum(pos, normal, 0.10)); }
// Of what light goes through, as petals: it has no side that looks away. PERF: and no shadows, a crown has 100 000 corners
vec3 lamp_through(vec3 pos) {
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), reach_m = reach_of(i);
        if (far2 < reach_m * reach_m) sum += lamp_pool(vec2(lamp_now[i].w * lamp_falls(far2, reach_m) * (i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0 ? DOOR_GLOW : 1.0))).x;
    }
    return lamp_seen(sum);
}
// the same from lamp_ground.glsl, as far as it reaches; x: on the soil, y: on what stands there.
vec2 lamp_on_land(vec3 pos) {
    if (lamp_count.x == 0) return vec2(0.0);
    vec2 at = (pos.xy - lamp_ground.xy) / lamp_ground.z;
    if (all(greaterThan(at, vec2(0.002))) && all(lessThan(at, vec2(0.998)))) return textureLod(uLampGround, at, 0.0).rg;
    return vec2(lamp_sum(pos, vec3(0.0, 0.0, 1.0), ON_SOIL));
}

// What comes straight through a cut in a paper door: a hard light on whoever stands before it. 0..1
float beam_on(vec3 pos, vec3 normal) {
    float sum = 0.0;
    for (int i = 0; i < min(lamp_count.x, LAMPS_WITH_SHADOW); i++) {
        if (lamp_door[i].w < 2.5 || lamp_now[i].w <= 0.0) continue;
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), facing = max(dot(normal, way) / sqrt(far2 + 1e-4) + 0.1, 0.0);
        if (facing > 0.0) sum += lamp_now[i].w * lamp_falls(far2, reach_of(i)) * facing * lamp_free(i, pos + normal * 0.03, lamp_now[i].xyz);
    }
    return 1.0 - exp(-0.5 * sum);
}
// Paper of a door, seen from outside: how much of the light of the fire comes to it from behind (an oil lamp alone would only show the furniture). Who walks there is a shadow on it.
float light_behind(vec3 pos, vec3 normal) {
    float all = 1e-4, there = 1e-4;
    for (int i = 0; i < min(lamp_count.x, LAMPS_WITH_SHADOW); i++) {
        vec3 way = lamp_rest[i].xyz - pos;
        float far2 = dot(way, way);
        if (lamp_door[i].w < 1.5 || dot(way, normal) > 0.0 || far2 > LAMP_REACH_M * LAMP_REACH_M) continue;
        float falls = lamp_falls(far2);
        all += lamp_rest[i].w * falls;
        there += lamp_now[i].w * falls * lamp_free(i, pos - normal * 0.10, lamp_now[i].xyz);
    }
    float share = there / all;
    return min(share, 1.0) * share; // by eye
}
// The same as if nothing moved or stood in the way. Which sign stands somewhere goes by this one: it must
// not change when a flame flickers or when she passes.
float lamp_sum_still(vec3 pos, vec3 normal) {
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_rest[i].xyz - pos;
        float far2 = dot(way, way), facing = dot(normal, way) / sqrt(far2 + 1e-4);
        sum += lamp_rest[i].w * max(0.25 + 0.75 * facing, 0.0) / (far2 + 0.25) * exp(-far2 * 0.09);
    }
    return sum;
}
vec3 lamp_seen_still(float sum) { return WARM * sum * 2.4; }
vec3 lamp_light_still(vec3 pos, vec3 normal) { return lamp_seen_still(lamp_sum_still(pos, normal)); }
// lamps mirrored in what is wet or smooth
vec3 lamp_gleam(vec3 pos, vec3 normal, float sharp) {
    float sum = 0.0;
    vec3 to_eye = normalize(seen_from() - pos);
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), reach_m = reach_of(i);
        if (lamp_now[i].w <= 0.0 || far2 > reach_m * reach_m) continue;
        sum += lamp_now[i].w * lamp_falls(far2, reach_m) * sqrt(far2) * pow(max(dot(normal, normalize(normalize(way) + to_eye)), 0.0), sharp);
    }
    return WARM * sum;
}
// The lamps as wet ground or still water throws them to the eye: a streak towards whoever looks, the longer the
// rougher it is. tight: 1 a mirror, 0 wet earth.
vec3 lamps_mirrored(vec3 pos, float tight) {
    vec3 way = normalize(pos - eye.xyz);
    way.z = -way.z;
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 to = lamp_now[i].xyz - pos;
        float far = length(to), aside = dot(to / far, right.xyz), over = to.z / far - way.z;
        sum += lamp_now[i].w * exp(-aside * aside * mix(30.0, 160.0, tight) - over * over * mix(2.0, 2.6, tight)) / (0.6 + 0.35 * far);
    }
    return vec3(1.0, 0.50, 0.16) * sum;
}
// What one place of the ground has whichever way it faces, once for all that asks there: PERF, the spheres that darken
// it and the lamps cost most of the light.
struct Lit { float not_shaded, open, from_sky; vec3 lamps; };
Lit lit_place(float not_shaded, vec3 pos, vec3 normal) {
    float open = contact_at(pos, normal);
    return Lit(not_shaded, open, sky_open(pos + before_wall(normal)), (lamp_seen(lamp_on_land(pos).x) + fly_lit(pos)) * mix(0.35, 1.0, open) + bounced(pos) * open);
}
vec3 stage_facing(Lit here, vec3 normal) {
    float faces = clamp(0.35 + 1.1 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = here.not_shaded * max(mix(lit_rgb.w, faces, to_light.w), sky.w);
    return max(stage_mixed(lit, here.from_sky) + from_west(normal) - sky_as_flat(normal, here.from_sky), 0.0) * here.open + here.lamps;
}
vec3 stage_with(float not_shaded, vec3 pos, vec3 normal) { return stage_facing(lit_place(not_shaded, pos, normal), normal); }
