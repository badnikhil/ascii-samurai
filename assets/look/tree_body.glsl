// the inside of the trees: a flat ball for a cloud of needles or leaves, a tapered post for a piece of
// wood. It hides what is behind it, throws the shadows, and is closed with dim signs, one in each cell of two
// nets turned against each other; the bright signs that stand out from it are tree_signs.glsl
#ifdef VERTEX
layout(location = 0) in vec4 aAt;
layout(location = 1) in vec4 aTo;
layout(location = 2) in vec4 aColour;
layout(location = 3) in vec4 aOwn;
uniform int uPass;    // 0 the picture, 1 + n shadow map n
uniform float uWood;
out vec3 vOn;         // on a cloud: the place on its unit ball
out vec2 vPlane;      // metres from its middle in the plane of the picture
out vec3 vLight;
out float vFacing;    // the eye: 1 in the middle of the disc that the ball is in the picture, 0 on its rim
flat out vec3 vColour;
flat out float vOwn, vPxPerM;
flat out float vFilled; // 1: flowers, whose signs are closer and brighter
flat out uint vFour;  // the signs that close it
flat out float vLaden; // 0..1: how much snow lies on it
out float vUp;         // of wood: how much it looks up
out vec3 vWhite;
const int COLS = 16, ROWS = 8, SIDES = 8;
const float INSIDE = 0.74; // of the cloud: the bright signs stand out over its edge

void main() {
    vec2 corner = vec2(gl_VertexID % (COLS + 1), gl_VertexID / (COLS + 1)); // column and row
    int kind = int(aOwn.z);
    vec3 pos, normal;
    vOwn = aOwn.y;
    vLaden = uWood < 0.5 && has_snow() ? fract(aOwn.z) : 0.0;
    vWhite = vec3(0.0);
    vUp = 0.0;
    vColour = aColour.rgb;
    vFilled = uWood < 0.5 && kind >= 5 ? 1.0 : 0.0; // FOLIAGE_BLOSSOM
    vFour = kind == 0 ? FOUR(15, 92, 60, 86) : kind == 1 ? FOUR(86, 57, 92, 62) : kind == 2 ? FOUR(10, 88, 86, 10) : kind < 5 ? FOUR(5, 6, 88, 24) : FOUR(10, 6, 24, 10); // / | \\ v, v Y | ^, * x v *, % & x 8, * & 8 *
    if (uWood > 0.5) {
        vec3 way = aTo.xyz - aAt.xyz;
        vec3 x = normalize(cross(way, vec3(0.31, 0.95, 0.02))), y = normalize(cross(way, x));
        float turn = 6.2831853 * corner.x / float(SIDES);
        vOn = vec3(0.0);
        normal = x * cos(turn) + y * sin(turn);
        pos = mix(aAt.xyz, aTo.xyz, corner.y) + normal * mix(aAt.w, aTo.w, corner.y);
        if (corner.y == 0.0) pos += normalize(way) * dot(normal * aAt.w, aOwn.xzw); // the end that a blade cut
    } else {
        float turn = 6.2831853 * corner.x / float(COLS);
        float down = 3.1415927 * corner.y / float(ROWS);
        vOn = vec3(vec2(cos(turn), sin(turn)) * sin(down), cos(down));
        // lumps, no egg; the coarse ball far off would have corners of them
#ifdef RAGGED
        const vec2 LUMPS = vec2(0.78, 1.16);
#else
        const vec2 LUMPS = vec2(0.92, 1.08);
#endif
        float lump = mix(LUMPS.x, LUMPS.y, unit(hash_at(ivec2(int(corner.x) % COLS / 2, int(corner.y) / 2), uint(aOwn.y * 8191.0))));
        vec3 ahead = normalize(vec3(fwd.xy, 0.0)), flat_ = vec3(vOn.x, vOn.y / aTo.x, vOn.z / aTo.y);
        normal = normalize(right.xyz * flat_.x + ahead * flat_.y + vec3(0.0, 0.0, flat_.z));
        pos = aAt.xyz + (right.xyz * vOn.x + ahead * vOn.y * aTo.x + vec3(0.0, 0.0, vOn.z * aTo.y)) * aAt.w * (INSIDE - 0.12 * vFilled) * lump;
    }
    vPlane = vec2(dot(pos - aAt.xyz, right.xyz), dot(pos - aAt.xyz, up.xyz));
    vLight = vec3(0.0);
    vFacing = uWood > 0.5 ? 1.0 : dot(vOn, normalize(vec3(0.0, -length(fwd.xy) / aTo.x, -fwd.z / aTo.y)));
    gl_Position = uPass == 0 ? to_screen * vec4(mirrored(pos), 1.0) : to_shadow[uPass - 1] * vec4(pos, 1.0);
    vPxPerM = screen.z / max(length(eye.xyz - aAt.xyz), 0.5);
    vec3 stage = uPass > 0 ? vec3(0.0) : vFilled > 0.0 ? bloom_there(pos, normal, aColour.w) : stage_there(pos, normal, aColour.w);
    if (uPass == 0 && uWood > 0.5 && has_snow()) vUp = normal.z;
    if (uPass == 0 && (vLaden > 0.0 || vUp > 0.2)) vWhite = snow_light(stage_there(pos, vec3(0.0, 0.0, 1.0), 1.0), 1.0, normalize(normal + vec3(0.0, 0.0, 0.5)));
    if (uPass == 0 && vFilled > 0.0) stage += 0.6 * glows_through(pos, 0.5);
    if (uPass == 0) vLight = stage * mix(0.55, 1.1, aColour.w) * (uWood > 0.5 ? 1.0 : mix(sky_on(vOn.z) * crown_light(aTo.w, aColour.w), 1.0, 0.5 * vFilled)) * mix(vFilled > 0.0 ? 0.75 : 0.16, 1.0, smoothstep(0.50, 0.85, length(eye.xyz - aAt.xyz) / eye.w)); // as in tree_signs.glsl
}
#else
in vec3 vOn;
in vec2 vPlane;
in vec3 vLight;
in float vFacing;
flat in vec3 vColour;
flat in float vOwn, vPxPerM;
flat in float vFilled;
flat in uint vFour;
flat in float vLaden;
in float vUp;
in vec3 vWhite;
uniform int uPass;
uniform float uWood;
#ifdef DEPTH_ONLY
void main() {
    if (uWood < 0.5) { // light falls through: holes
        ivec3 cell = ivec3(floor(vOn * 6.5 + vOwn * 40.0));
        float open = vFilled > 0.0 ? mix(1.0, 0.36, smoothstep(TREE_BLOOM_CASTS_FROM, 2.0 * TREE_BLOOM_CASTS_FROM, to_light.z)) : 0.36; // a low sun comes through thin petals
        if (unit(hash_at(cell.xy, uint(cell.z + 64))) < open) discard;
    }
}
#else
out vec4 outColour;
const float LEAST_CELL_PX = 9.0; // a smaller sign is a blot
const float CELL_M[3] = float[](0.088, 0.070, 0.062), TURN[3] = float[](0.42, -0.55, 0.12);

void main() {
    if (uMirror > 0.0) { // plain: the water lays signs over it (rays.glsl)
        outColour = vec4(vColour * vLight * (uWood > 0.5 ? 0.20 : 0.85) * world_left(), 1.0);
        return;
    }
    vec3 dark = vec3(0.0009, 0.0010, 0.0018); // as deep water: nothing is blacker
    vec3 seen = dark + vColour * vLight * (uWood > 0.5 ? 0.018 : 0.010);
    float whole = 1.0, coarser = vFilled == 0.0 ? 1.0 : exp2(max(ceil(log2(LEAST_CELL_PX / (CELL_M[2] * vPxPerM))), 0.0));
    for (int net = 0; net < (vFilled > 0.0 ? 3 : 2) && uWood < 0.5; net++) {
        float c = cos(TURN[net]), s = sin(TURN[net]), cell_m = CELL_M[net] * coarser;
        vec2 at = mat2(c, s, -s, c) * vPlane / cell_m + vOwn * 50.0, cell = floor(at);
        uint own = hash_at(ivec2(cell), uint(net) + uint(vOwn * 8191.0));
        vec2 off = at - cell - 0.5 - 0.22 * (vec2(chance(own, 0u), chance(own, 8u)) - 0.5);
        float turn = 1.1 * (chance(own, 16u) - 0.5) - TURN[net], big = mix(0.80, 1.15, chance(own, 24u)) * (1.0 + 0.30 * vFilled);
        off = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * off / big;
        vec2 in_ = vec2(off.x * 2.0 + 0.5, 0.5 - off.y);
        float inside = step(abs(off.x), 0.25) * step(abs(off.y), 0.5);
        float lod = log2(48.0 / (cell_m * big * vPxPerM)) - 0.5;
        float ink = smoothstep(0.08, 0.42, textureLod(uGlyphs, vec3(in_, one_of(vFour, own >> 5u)), max(lod, 0.0)).r) * inside;
        float tone = net == 0 ? mix(0.03, 0.10, chance(own, 10u)) : mix(0.05, 0.20, chance(own, 12u));
        if (vFilled > 0.0) tone = mix(0.45, 1.40, chance(own, 12u)) * (net == 0 ? 0.7 : 1.0);
#ifdef RAGGED // towards its rim the ball is only leaves, with nothing between them
        if (net == (vFilled > 0.0 ? 2 : 1) && vFacing < mix(0.28, 0.85, chance(own, 3u))) { whole = ink; tone = max(tone, 0.45); }
#endif
        seen = mix(seen, dark + vColour * vLight * tone, ink);
    }
    if (vLaden > 0.0) { // a cushion over the needles, with a torn rim, closed by its own signs
        const vec2 STEP_M = vec2(0.050, 0.078);
        vec2 step_m = STEP_M * exp2(max(ceil(log2(LEAST_CELL_PX / (STEP_M.y * vPxPerM))), 0.0)), at = vPlane / step_m + vOwn * 37.0, cell = floor(at);
        uint own = hash_at(ivec2(cell), uint(vOwn * 8191.0) + 5u);
        float rim = vOn.z + 0.30 * (unit(own) - 0.5) + 0.22 * sin(vPlane.x * 21.0 + 40.0 * vOwn);
        if (rim > mix(1.0, -0.02, vLaden)) {
            float sign_ = ink_at(snow_sign(own), vec2(fract(at.x), 1.0 - fract(at.y)));
            seen = snow_seen(vWhite, vec2(sign_, chance(own, 8u)));
            whole = 1.0;
        }
    }
    if (vUp > 0.45) { // a strip along the limb
        vec2 at = gl_FragCoord.xy / vec2(5.0, 9.0) / (screen.y / 1080.0);
        uint own = hash_at(ivec2(floor(at)), uint(vOwn * 8191.0));
        seen = snow_seen(vWhite, vec2(ink_at(snow_sign(own), fract(at)), chance(own, 8u)));
    }
    outColour = vec4(seen * world_left(), whole);
}
#endif
#endif
