// The shadows of sun and moon, from the two maps of glr_look.c. A shadow is sharp at the foot of what throws it and gets
// softer with the distance: first some looks find how far off that thing is, then more looks, spread as wide as the soft
// edge is there, say how much of the light passes it. The looks are turned by a pattern that is fixed to the land.
const float SOFT_PER_M = 0.014; // half the breadth of the edge for each metre. By eye: the true sun has 0.0047, which nobody sees
const float SOFTEST_M = 0.055;  // half the breadth at most
const float SOFTEST_IN_GROVE_M = 0.012; // or the shadows of bamboo leaves, 2 cm wide, melt into patches
const int FINDS = 8, LOOKS = 10;
uniform sampler2D uFallen; // where leaves of bamboo lie, a point for each metre of the land
const float LEAST_WORK = 0.4; // of the looks and the breadth, when time is short
const float LEAST_OFF_M = 0.012; // from the surface, or it would shade itself

float shadow_tap(sampler2DShadow map, vec3 at) {
    vec2 texel = 1.0 / vec2(textureSize(map, 0));
    float sum = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 off = vec2(i & 1, i >> 1) * 1.5 - 0.75;
        sum += textureLod(map, vec3(at.xy + off * texel, at.z), 0.0);
    }
    return sum * 0.25;
}
// each look 137 degrees on from the one before: so any number of them is spread evenly
vec2 way_round(int i, float turn) { return vec2(cos(2.39996 * float(i) + turn), sin(2.39996 * float(i) + turn)); }
// What one map says of a place: 1 in the light, 0 in shadow
float sun_through(sampler2DShadow map, sampler2D deep, mat4 to, vec3 pos, vec3 normal, bool is_soft) {
    const float DEPTH_M = 2.0 * SHADOW_DEEP_M;
    vec3 aside = vec3(to[0].x, to[1].x, to[2].x), up_ = vec3(to[0].y, to[1].y, to[2].y); // the axes of the map
    float per_m = 0.5 * length(aside), texel_m = 1.0 / (per_m * float(textureSize(map, 0).x));
    vec3 at = (to * vec4(pos + normal * (LEAST_OFF_M + 1.2 * texel_m), 1.0)).xyz * 0.5 + 0.5;
    at.z -= LEAST_OFF_M / DEPTH_M;
    if (!is_soft) return shadow_tap(map, at);
    // each look goes to where the plane of the place is there, or level ground under a low sun would shade itself
    vec2 slope = vec2(dot(normal, aside), dot(normal, up_)) / (2.0 * per_m) / max(dot(normal, to_light.xyz), 0.06);
    float turn = 6.2832 * unit(hash_at(ivec2(floor((pos.xy + mod(origin.xy, 1024.0)) * 90.0)), 7u));
    float work = mix(LEAST_WORK, 1.0, max(2.0 * quality[QUALITY_BLUR] - 1.0, 0.0)); // as the corners: at its least half way down
    int finds = int(float(FINDS) * work), looks = int(float(LOOKS) * work);
    float gaps = 0.0, found = 0.0;
    for (int i = 0; i < finds; i++) {
        float out_ = float(i) / float(finds); // closer together near the middle, where things on the ground are found
        vec2 off = SOFTEST_M * work * out_ * sqrt(out_) * way_round(i, turn);
        float gap = (at.z - textureLod(deep, at.xy + off * per_m, 0.0).r) * DEPTH_M + dot(slope, off);
        if (gap > 0.0 && gap * SOFT_PER_M + 1.5 * texel_m > length(off)) { gaps += gap; found += 1.0; }
    }
    if (found == 0.0) return 1.0; // PERF: most of the land
    if (found == float(finds)) return 0.0; // PERF: under a crown: whatever way one looks something is before the light
    float bamboo = textureLod(uFallen, (pos.xy + origin.xy + 0.5) / vec2(textureSize(uFallen, 0)), 0.0).r;
    float softest_m = mix(SOFTEST_M, SOFTEST_IN_GROVE_M, smoothstep(0.0, 0.2, bamboo));
    float soft_m = clamp(gaps / found * SOFT_PER_M, texel_m, max(softest_m * work, texel_m)), sum = 0.0;
    for (int i = 0; i < looks; i++) {
        vec2 off = soft_m * sqrt((float(i) + 0.5) / float(looks)) * way_round(i, turn);
        sum += textureLod(map, vec3(at.xy + off * per_m, at.z + dot(slope, off) / DEPTH_M), 0.0);
    }
    return sum / float(looks);
}
// 1 in the light, 0 in shadow
float lit_at(vec3 pos, vec3 normal, bool is_soft) {
    if (!has(SHADOW) || to_light.w <= 0.0) return 1.0;
    vec2 near = abs((to_shadow[0] * vec4(pos, 1.0)).xy), far = abs((to_shadow[1] * vec4(pos, 1.0)).xy);
    float inside = smoothstep(0.96, 0.88, max(near.x, near.y)), lit = 1.0; // the near map has all that stands there
    if (inside < 1.0 && max(far.x, far.y) < 0.98) lit = sun_through(uShadowFar, uFarDeep, to_shadow[1], pos, normal, is_soft);
    if (inside > 0.0) lit = mix(lit, sun_through(uShadowNear, uNearDeep, to_shadow[0], pos, normal, is_soft), inside);
    return mix(1.0, lit * cloud_light(pos.xy), to_light.w);
}
#ifdef VERTEX // PERF: what is lit at its corners, as a blade of grass, is smaller than a soft edge is wide
float lit_at(vec3 pos, vec3 normal) { return lit_at(pos, normal, false); }
#else
float lit_at(vec3 pos, vec3 normal) { return lit_at(pos, normal, has(SOFT)); }
#endif
