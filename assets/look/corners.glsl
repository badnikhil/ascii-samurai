// Dark where the light of the sky cannot come in: under eaves and brims, in corners, where a thing stands on the ground.
// Found in the picture itself, by its depth, in three passes (glr_corners.c). COPY: how far off each place is, at half the
// size. FIND: how high the neighbours of each place stand over it, some ways round. The last one smooths that and lays it
// on the picture.
#ifdef VERTEX
void main() {
    gl_Position = vec4(vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1), 0.0, 1.0);
}
#else
uniform sampler2DMS uDepth;
out vec4 outColour;
// how far off the picture is there, along the way the camera looks
float far_at(ivec2 px) {
    float z = texelFetch(uDepth, px, 0).r * 2.0 - 1.0;
    return 2.0 * ORBIT_FAR_M * ORBIT_NEAR_M / (ORBIT_FAR_M + ORBIT_NEAR_M - z * (ORBIT_FAR_M - ORBIT_NEAR_M));
}
#if defined COPY
void main() { outColour = vec4(far_at(ivec2(gl_FragCoord.xy) * 2)); }
#elif defined FIND
uniform sampler2D uGlow; // what COPY made, and the same coarser and coarser
const float REACH_M = 2.2;  // what stands farther off darkens nothing
const float MOST_PX = 200.0;
const int MOST_WAYS = 4, LEAST_WAYS = 2, STEPS = 4;
const float LEAST_RISE = 0.07; // a sine: what is flatter than this is the ground itself, or its grass
// the place that is seen at a point of the copy, from the eye: right, up, and away from it
vec3 place_at(vec2 at, float lod) {
    vec2 size = vec2(textureSize(uGlow, 0));
    at = clamp(at, vec2(0.5), size - 0.5);
    float far = textureLod(uGlow, at / size, lod).r;
    return vec3((2.0 * at - 0.5 * screen.xy) / screen.z * far, far);
}
vec3 nearer(vec3 a, vec3 b) { return abs(a.z) < abs(b.z) ? a : b; }
void main() {
    vec2 at = clamp(gl_FragCoord.xy, vec2(1.5), vec2(textureSize(uGlow, 0)) - 1.5); // with a neighbour on each side
    vec3 here = place_at(at, 0.0);
    outColour = vec4(1.0, here.z, 0.0, 0.0);
    if (here.z > 0.5 * ORBIT_FAR_M) return; // the sky
    vec3 along = nearer(place_at(at + vec2(1.0, 0.0), 0.0) - here, here - place_at(at - vec2(1.0, 0.0), 0.0));
    vec3 upward = nearer(place_at(at + vec2(0.0, 1.0), 0.0) - here, here - place_at(at - vec2(0.0, 1.0), 0.0));
    vec3 normal = normalize(cross(upward, along)); // to the eye
    float reach_px = min(0.5 * REACH_M * screen.z / here.z, MOST_PX);
    int own = (int(at.x) & 3) + 4 * (int(at.y) & 3); // sixteen patterns, which the last pass takes together again
    float turn = float(own * 7 & 15) / 16.0, start = float(own * 11 & 15) / 16.0, hidden = 0.0;
    int ways = int(mix(float(LEAST_WAYS), float(MOST_WAYS), quality[QUALITY_BLUR]));
    for (int w = 0; w < ways; w++) {
        float angle = 6.2832 * (float(w) + turn) / float(ways), rise = 0.0;
        for (int s = 0; s < STEPS; s++) {
            float out_ = (float(s) + start) / float(STEPS), out_px = 1.0 + reach_px * out_ * out_;
            // PERF: far looks go to a coarser copy, or each would fetch memory of its own
            vec3 to = place_at(at + out_px * vec2(cos(angle), sin(angle)), log2(out_px / 8.0)) - here;
            float off_m = length(to);
            rise = max(rise, (dot(to, normal) / off_m - LEAST_RISE) * smoothstep(REACH_M, 0.3 * REACH_M, off_m));
        }
        hidden += rise / float(ways);
    }
    outColour.x = 1.0 - hidden;
}
#else
uniform sampler2DMS uPicture; // as it was drawn
uniform sampler2D uGlow; // what FIND found: how open, how far off
const float STRENGTH = 5.0;   // by eye, a power
const float SAME_M = 0.15;    // a neighbour that far before or behind is something else
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float far = far_at(px), open = 1e-4, sum = 1e-4; // where no neighbour is like it: open
    for (int i = 0; i < 4; i++) { // each look takes in 2 x 2, all together 4 x 4
        vec2 there = textureLod(uGlow, (vec2(px / 2 + ivec2(i & 1, i >> 1) * 2)) / vec2(textureSize(uGlow, 0)), 0.0).xy;
        float same = max(1.0 - abs(there.y - far) / SAME_M, 0.0);
        open += there.x * same;
        sum += same;
    }
    // what shines by itself after dark, as lit paper, needs no light of the sky
    float shines = shade_rgb.w > 0.0 ? shade_rgb.w * smoothstep(0.15, 0.60, luminance(texelFetch(uPicture, px, 0).rgb)) : 0.0;
    outColour = vec4(vec3(mix(pow(clamp(open / sum, 0.0, 1.0), STRENGTH), 1.0, shines)), 1.0);
}
#endif
#endif
