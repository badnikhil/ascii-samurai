// The prints of her feet: holes in the snow, told by light alone. What comes out multiplies the picture.
#ifdef VERTEX
layout(location = 0) in vec4 aPrint; // where the ground is under her ankle; which way the toes point
layout(location = 1) in vec2 aHow;   // how deep, metres; a number of its own
out vec2 vAt;       // metres along the foot and to its left, from its middle
flat out vec2 vSun; // the way of the light on that
flat out float vDeep, vOwn;
const vec2 HALF = vec2(0.24, 0.17);
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 along = vec2(cos(aPrint.w), sin(aPrint.w)), left = vec2(-along.y, along.x);
    vAt = CORNER[gl_VertexID % 6] * HALF;
    vDeep = aHow.x;
    vOwn = aHow.y;
    vec2 to = to_light.xy / max(length(to_light.xy), 0.05);
    vSun = vec2(dot(to, along), dot(to, left));
    vec2 xy = aPrint.xy + along * (vAt.x + 0.06) + left * vAt.y; // the ankle stands behind the middle of the foot
    vec3 pos = vec3(xy, height_at(xy) + snow_depth(xy, normal_at(xy, 0.7)));
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= nearer_z(0.05, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec2 vSun;
flat in float vDeep, vOwn;
out vec4 outColour;
// 1 in the hole, 0 outside; a sole, narrower at the heel, its edge broken
float hole_at(vec2 at) {
    float wide = 0.062 + 0.012 * smoothstep(-0.10, 0.10, at.x) + 0.006 * sin(at.x * 71.0 + vOwn * 2.3) + 0.004 * sin(at.y * 97.0 + vOwn);
    vec2 q = vec2(max(abs(at.x) - 0.085, 0.0), at.y);
    return smoothstep(wide + 0.020, wide - 0.012, length(q));
}
void main() {
    float deep = smoothstep(0.0, 0.07, vDeep), hole = hole_at(vAt);
    // the wall towards the light lies in its own shadow, the one across from it is lit
    float slant = hole_at(vAt - vSun * 0.030) - hole_at(vAt + vSun * 0.030);
    float dark = hole * mix(0.45, 0.72, deep), lit = max(slant, 0.0) * mix(0.10, 0.35, to_light.w), away = max(-slant, 0.0) * mix(0.15, 0.40, to_light.w);
    float rim = max(hole_at(vAt * 0.80) - hole, 0.0); // pushed up round it
    vec3 left_ = mix(vec3(1.0), vec3(0.20, 0.31, 0.52), clamp(dark + away, 0.0, 0.92)) + (lit + 0.16 * rim) * vec3(1.0, 0.98, 0.92);
    outColour = vec4(mix(vec3(1.0), left_, deep), 1.0);
}
#endif
