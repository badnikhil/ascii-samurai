// The holes that her feet press into the snow. Before the land is drawn: first what is seen in them, walls and floor,
// behind the foot that stands there; then their lids, depth alone, so that the snow leaves them open. After the land:
// the lip round them, which multiplies the picture.
uniform int uPart;
const int INSIDE = 0, LID = 1, LIP = 2;
#ifdef VERTEX
layout(location = 0) in vec4 aPrint; // where the ground is under her ankle; which way the toes point
layout(location = 1) in vec4 aHow;   // how deep, metres; a number of its own; so far it was drawn out behind and ahead
out vec3 vPos;
out vec2 vAt;        // metres along the foot and to its left, from its middle
flat out vec2 vWay;  // along the foot
flat out vec4 vHow;  // aHow, no deeper than the snow
flat out float vSnow;
const vec2 HALF = vec2(0.24, 0.17);
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6], left = vec2(-sin(aPrint.w), cos(aPrint.w));
    vWay = vec2(cos(aPrint.w), sin(aPrint.w));
    vAt = corner * HALF + vec2(corner.x < 0.0 ? -aHow.z : aHow.w, 0.0);
    vec2 middle = aPrint.xy + vWay * 0.06; // the ankle stands behind the middle of the foot
    vec2 xy = middle + vWay * vAt.x + left * vAt.y;
    vSnow = snow_depth(middle, normal_at(middle, 0.7));
    vHow = vec4(min(aHow.x, vSnow), aHow.yzw);
    vPos = vec3(xy, height_at(xy) + snow_depth(xy, normal_at(xy, 0.7)));
    gl_Position = to_screen * vec4(vPos, 1.0);
    gl_Position.z -= nearer_z(uPart == INSIDE ? 0.0 : 0.05, gl_Position.w);
}
#else
in vec3 vPos;
in vec2 vAt;
flat in vec2 vWay;
flat in vec4 vHow;
flat in float vSnow;
out vec4 outColour;
const float SOLE_M = 0.085; // the straight part of it, each way
// 0 under the foot as it stood .. 1 where it came in and where it was out again
float drawn_at(vec2 at) { return clamp(max((at.x - SOLE_M) / (vHow.w + 0.07), (-SOLE_M - at.x) / (vHow.z + 0.07)), 0.0, 1.0); }
// 1 in the hole, 0 outside; a sole, narrower at the heel, its edge broken
float hole_at(vec2 at) {
    float wide = 0.074 + 0.010 * smoothstep(-0.10, 0.10, at.x) + 0.005 * sin(at.x * 71.0 + vHow.y * 2.3) + 0.004 * sin(at.y * 97.0 + vHow.y);
    wide *= mix(1.0, 0.45, drawn_at(at)); // the tip of the foot alone went there
    vec2 q = vec2(max(max(at.x - SOLE_M - vHow.w, -SOLE_M - vHow.z - at.x), 0.0), at.y);
    return smoothstep(wide + 0.014, wide - 0.010, length(q));
}
// how high it is in there against the snow round it: flat under the sole, rising to where the foot came in and went out
float floor_at(vec2 at) {
    return -vHow.x * hole_at(at) * (1.0 - drawn_at(at)) + 0.002 * sin(at.x * 53.0 + vHow.y) * sin(at.y * 61.0 + 2.0 * vHow.y);
}
vec2 along_foot(vec2 way) { return vec2(dot(way, vWay), dot(way, vec2(-vWay.y, vWay.x))); }
// the colour of the snow in the hole; at: on the foot; down: metres below the surface
vec3 snow_in_there(vec2 at, float down) {
    const float STEP_M = 0.008;
    vec2 rise = vec2(floor_at(at + vec2(STEP_M, 0.0)) - floor_at(at - vec2(STEP_M, 0.0)), floor_at(at + vec2(0.0, STEP_M)) - floor_at(at - vec2(0.0, STEP_M))) / (2.0 * STEP_M);
    rise = clamp(rise, -2.5, 2.5);
    vec3 normal = normalize(vec3(-(rise.x * vWay + rise.y * vec2(-vWay.y, vWay.x)), 1.0));
    // the light comes in over the edge, or it does not
    vec2 edge = at + along_foot(to_light.xy) / max(to_light.z, 0.10) * down;
    float not_shaded = lit_at(vPos, vec3(0.0, 0.0, 1.0)) * mix(1.0, smoothstep(0.2, 0.8, hole_at(edge)), smoothstep(0.004, 0.020, down) * to_light.w);
    float open = mix(0.80, 0.16, smoothstep(0.0, 0.075, down));
    Lit lit = lit_place(not_shaded, vPos, vec3(0.0, 0.0, 1.0));
    lit.lamps *= open;
    vec2 roofs = shelter_at(vPos.xy), place = to_world(vPos.xy);
    vec3 light = snow_light(stage_facing(lit, normal) * mix(0.20, 1.0, open), lit.open * open * mix(0.55, 1.0, roofs.x * roofs.y), normal);
    return light * mix(vec3(0.40, 0.52, 0.76), vec3(0.88), open) * mix(vec3(1.0), vec3(0.50, 0.40, 0.33), 0.85 * snow_trodden(vPos.xy, place, vSnow));
}
void main() {
    outColour = vec4(0.0);
    if (uPart == LIP) {
        float hole = hole_at(vAt), rim = max(hole_at(vAt * vec2(0.86, 0.74)) - hole, 0.0);
        vec2 sun = along_foot(to_light.xy / max(length(to_light.xy), 0.05));
        float slant = dot(normalize(vAt + 1e-4), sun), raised = smoothstep(0.0, 0.05, vHow.x);
        outColour = vec4(vec3(1.0) + raised * rim * (0.10 - 0.22 * slant * to_light.w) * vec3(1.0, 0.98, 0.94), 1.0);
        return;
    }
    if (hole_at(vAt) < 0.5 || vHow.x < 0.004) discard;
    if (uPart == LID) {
        gl_FragDepth = gl_FragCoord.z; // the other part writes its own, so this one must too
        return;
    }
    // along the look from the surface down to the first wall or floor: in steps, then by halves
    vec3 way = normalize(vPos - eye.xyz);
    float far = min(vHow.x * 1.1 / max(-way.z, 0.02), 0.30 + vHow.z + vHow.w), in_ = 0.0, out_ = far;
    vec2 aside = along_foot(way.xy);
    const int LOOKS = 14;
    for (int i = 1; i <= LOOKS; i++) {
        float t = far * float(i) / float(LOOKS);
        if (way.z * t <= floor_at(vAt + aside * t)) { out_ = t; break; }
        in_ = t;
    }
    for (int i = 0; i < 4; i++) {
        float t = 0.5 * (in_ + out_);
        if (way.z * t <= floor_at(vAt + aside * t)) out_ = t; else in_ = t;
    }
    vec3 pos = vPos + way * out_;
    vec4 there = to_screen * vec4(pos, 1.0);
    gl_FragDepth = clamp(0.5 * there.z / there.w + 0.5, 0.0, 1.0);
    outColour = vec4((BLACK + snow_in_there(vAt + aside * out_, vPos.z - pos.z)) * world_left(), 1.0);
}
#endif
