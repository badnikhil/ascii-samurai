// The body of the falling water: thin, dark and clear where it goes over the edge, then a veil with holes in which the
// signs of fall_water.glsl fall. Both ask the same water_in(), so a clot of white signs has its veil behind it.
#ifdef VERTEX
uniform sampler2D uFallWays;
uniform vec3 uLip;
uniform vec4 uFall;
out vec3 vPos;
out vec3 vPart; // lane, age, how broken
void main() {
    const ivec2 CORNER[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(1, 1), ivec2(0, 0), ivec2(1, 1), ivec2(0, 1));
    int quad = gl_VertexID / 6;
    ivec2 at = ivec2(quad % 60, quad / 60) + CORNER[gl_VertexID % 6];
    vec4 there = texelFetch(uFallWays, ivec2(min(at.x * 2, 127), at.y), 0);
    vPos = there.xyz + uLip;
    vPart = vec3(float(at.y) + 0.5, float(at.x) / 24.0, there.w);
    gl_Position = to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec3 vPart;
uniform vec3 uLip;
uniform vec4 uFall;
uniform vec2 uStream;
uniform float uLevel;
out vec4 outColour;
void main() {
    float lane = vPart.x, born = screen.w - vPart.y, broken = vPart.z, fell = uLip.z + uLevel - vPos.z;
    if (vPos.z < uLip.z - uFall.z + 0.01) discard;
    float amount = water_in(lane, born) + share_of(lane);
    // much finer threads, drawn out by the fall
    float fine = textureLod(uRough, vec2(lane * 0.55 + born * 0.093, born * 0.15), 0.0).r, finest = textureLod(uRough, vec2(lane * 1.31 + born * 0.21, born * 0.34), 0.0).r;
    float thread_ = smoothstep(0.30, 0.75, 0.55 * fine + 0.45 * finest);
    float hole = hole_of(broken), veil = smoothstep(hole - 0.05, hole + 0.16, amount);
    float beside = lane - 0.5, ends = smoothstep(0.03, 0.22, mix(share_at(int(floor(beside))), share_at(int(floor(beside)) + 1), fract(beside)));
    float lit = mix(1.0, textureLod(uShadowFar, ((to_shadow[1] * vec4(vPos + vec3(uFall.xy, 0.0) * 0.3, 1.0)).xyz * 0.5 + 0.5) - vec3(0.0, 0.0, 0.0016), 0.0), to_light.w);
    vec3 stage = on_foam(lit) * mix(1.75, 0.80, lit_rgb.w);
    // glass at the edge: it bends over, and one line of it throws the sky into the eye
    float bend = exp(-pow((fell - 0.10) / 0.10, 2.0));
    vec3 clear_ = vec3(0.014, 0.042, 0.046) + vec3(0.12, 0.20, 0.21) * pow(thread_, 3.0) + vec3(0.20, 0.27, 0.29) * bend * (0.35 + 0.65 * thread_);
    vec3 white = vec3(0.20, 0.275, 0.31) * (0.35 + 0.9 * thread_);
    float alpha = mix(0.46 + 0.3 * bend, 0.78 * veil * (0.45 + 0.55 * thread_), smoothstep(0.15, 0.95, broken)) * ends * smoothstep(-0.02, 0.06, fell + 0.06);
    outColour = vec4(mix(clear_, white, smoothstep(0.25, 0.95, broken)) * stage, alpha);
    outColour.rgb *= world_left();
}
#endif
