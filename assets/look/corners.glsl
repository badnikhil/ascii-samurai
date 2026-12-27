// Dark where the light of the sky cannot come in: under eaves and brims, in corners, where a thing stands on the ground.
// Found in the picture itself, by its depth. Two passes (glr_corners.c): FIND asks at half the size, for each place, how
// high its neighbours stand over it, up to eight ways round; the other smooths that and lays it on the picture.
#ifdef VERTEX
void main() {
    gl_Position = vec4(vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1), 0.0, 1.0);
}
#else
uniform sampler2DMS uDepth;
out vec4 outColour;
// how far off the picture is there, along the way the camera looks
float far_at(ivec2 px) {
    float z = texelFetch(uDepth, clamp(px, ivec2(0), ivec2(screen.xy) - 1), 0).r * 2.0 - 1.0;
    return 2.0 * ORBIT_FAR_M * ORBIT_NEAR_M / (ORBIT_FAR_M + ORBIT_NEAR_M - z * (ORBIT_FAR_M - ORBIT_NEAR_M));
}
#ifdef FIND
const float REACH_M = 2.2;  // what stands farther off darkens nothing
const float MOST_PX = 400.0;
const int MOST_WAYS = 8, LEAST_WAYS = 4, STEPS = 6;
const float LEAST_RISE = 0.10; // a sine: what is flatter than this is the ground itself, or its grass
// from the eye: right, up, and away from it
vec3 place_at(ivec2 px) {
    float far = far_at(px);
    return vec3((vec2(px) + 0.5 - 0.5 * screen.xy) / screen.z * far, far);
}
vec3 nearer(vec3 a, vec3 b) { return abs(a.z) < abs(b.z) ? a : b; }
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy) * 2;
    vec3 here = place_at(px);
    outColour = vec4(1.0, here.z, 0.0, 0.0);
    if (here.z > 0.5 * ORBIT_FAR_M) return; // the sky
    vec3 along = nearer(place_at(px + ivec2(2, 0)) - here, here - place_at(px - ivec2(2, 0)));
    vec3 upward = nearer(place_at(px + ivec2(0, 2)) - here, here - place_at(px - ivec2(0, 2)));
    vec3 normal = normalize(cross(upward, along)); // to the eye
    float reach_px = min(REACH_M * screen.z / here.z, MOST_PX);
    int own = (px.x / 2 & 3) + 4 * (px.y / 2 & 3); // sixteen patterns, which the other pass takes together again
    float turn = float(own * 7 & 15) / 16.0, start = float(own * 11 & 15) / 16.0, hidden = 0.0;
    int ways = int(mix(float(LEAST_WAYS), float(MOST_WAYS), quality[QUALITY_BLUR]));
    for (int w = 0; w < ways; w++) {
        float angle = 6.2832 * (float(w) + turn) / float(ways), rise = 0.0;
        for (int s = 0; s < STEPS; s++) {
            float out_ = (float(s) + start) / float(STEPS);
            vec3 to = place_at(px + ivec2((2.0 + reach_px * out_ * out_) * vec2(cos(angle), sin(angle)))) - here;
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
const float STRENGTH = 3.2;   // by eye, a power
const float SAME_M = 0.15;    // a neighbour that far before or behind is something else
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy), most = textureSize(uGlow, 0) - 1;
    float far = far_at(px), open = 0.0, sum = 1e-4;
    for (int i = 0; i < 16; i++) {
        vec2 there = texelFetch(uGlow, clamp(px / 2 + ivec2(i & 3, i >> 2) - 2, ivec2(0), most), 0).xy;
        float same = max(1.0 - abs(there.y - far) / SAME_M, 1e-4);
        open += there.x * same;
        sum += same;
    }
    // what shines by itself after dark, as lit paper, needs no light of the sky
    float shines = shade_rgb.w * smoothstep(0.15, 0.60, luminance(texelFetch(uPicture, px, 0).rgb));
    outColour = vec4(vec3(mix(pow(clamp(open / sum, 0.0, 1.0), STRENGTH), 1.0, shines)), 1.0);
}
#endif
#endif
