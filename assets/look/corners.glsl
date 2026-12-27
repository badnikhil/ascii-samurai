// Dark in creases, where the light of the sky cannot come in: where a wall meets the ground, under the edge of eaves, under
// the brim of her hat, between her sleeves and her body, in folds, round whatever stands on the ground. An open wall takes
// nothing. Found in the picture itself, by its depth, in three passes (glr_corners.c). COPY: how far off each place is, at
// half the size. FIND: how high the neighbours of each place stand over it, some ways round. The last one smooths that
// and lays it on the picture.
// not dimmed: it works on the finished picture
#ifdef VERTEX
void main() {
    gl_Position = vec4(vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1), 0.0, 1.0);
}
#else
uniform sampler2DMS uDepth;
uniform vec2 uFoundPx; // the first two passes draw so many texels: half the picture, less when time is short
out vec4 outColour;
// how far off the picture is there, along the way the camera looks
float far_at(ivec2 px) {
    float z = texelFetch(uDepth, px, 0).r * 2.0 - 1.0;
    return 2.0 * ORBIT_FAR_M * ORBIT_NEAR_M / (ORBIT_FAR_M + ORBIT_NEAR_M - z * (ORBIT_FAR_M - ORBIT_NEAR_M));
}
#if defined COPY
void main() { outColour = vec4(far_at(ivec2(gl_FragCoord.xy * screen.xy / uFoundPx))); }
#elif defined FIND
uniform sampler2D uGlow; // what COPY made, and the same coarser and coarser
uniform sampler2D uHerForm;
const float REACH_M = 1.0; // the widest shade, that under eaves; what stands farther off darkens nothing
const float CREASE_M = 0.38; // the deepest: so near to what rises beside it
const float MOST_PX = 160.0;
const int WAYS = 4, STEPS = 4;
const float LEAN_M = 0.35;
const float LEAST_RISE = 0.12; // a sine: what is flatter than this is the ground itself
const float CREASE_DARK = 13.0, WIDE_DARK = 0.9, BODY_DARK = 7.0; // powers, by eye; BODY: a crease of hers or of a man
// is it she or a man, or something right before them?
bool is_body(vec2 at) { return texelFetch(uHerForm, ivec2(at * screen.xy / uFoundPx), 0).w > 0.5; }
// the place that is seen at a point of the copy, from the eye: right, up, and away from it
vec3 place_at(vec2 at, float lod) {
    at = clamp(at, vec2(0.5), uFoundPx - 0.5);
    float far = textureLod(uGlow, at / vec2(textureSize(uGlow, 0)), lod).r;
    return vec3((at / uFoundPx - 0.5) * screen.xy / screen.z * far, far);
}
vec3 nearer(vec3 a, vec3 b) { return abs(a.z) < abs(b.z) ? a : b; }
void main() {
    vec2 at = clamp(gl_FragCoord.xy, vec2(1.5), uFoundPx - 1.5); // with a neighbour on each side
    vec3 here = place_at(at, 0.0);
    outColour = vec4(1.0, here.z, 0.0, 0.0);
    if (here.z > 0.5 * ORBIT_FAR_M) return; // the sky
    vec3 along = nearer(place_at(at + vec2(1.0, 0.0), 0.0) - here, here - place_at(at - vec2(1.0, 0.0), 0.0));
    vec3 upward = nearer(place_at(at + vec2(0.0, 1.0), 0.0) - here, here - place_at(at - vec2(0.0, 1.0), 0.0));
    vec3 normal = normalize(cross(upward, along)); // to the eye
    float px_per_m = screen.z / here.z * uFoundPx.x / screen.x, reach_px = min(REACH_M * px_per_m, MOST_PX);
    ivec2 own_at = ivec2(gl_FragCoord.xy) & 3;
    int own = own_at.x + 4 * own_at.y; // sixteen patterns, which the last pass takes together again
    float turn = float(own * 7 & 15) / 16.0, start = float(own * 11 & 15) / 16.0;
    float crease = 0.0, wide = 0.0, on_body = 0.0;
    // Blades of grass are no walls, and a meadow has the shade of its own stand already (stand_shade): with this one on
    // top open land at noon was dark by a fifth.
    vec3 land = eye.xyz + right.xyz * here.x + up.xyz * here.y + fwd.xyz * here.z;
    float stand = 0.0;
    float over_m = land.z - height_at(land.xy);
    if (over_m < 1.0) { // blades lean over the bald spots beside them
        for (int i = 0; i < 4; i++) stand = max(stand, tuft_at(land.xy, LEAN_M * (vec2(i & 1, i >> 1) * 2.0 - 1.0)).r);
        stand = smoothstep(0.02, 0.20, stand) * smoothstep(1.0, 0.35, over_m); // or a line runs across who stands in it
    }
    bool is_one = is_body(at);
    for (int w = 0; w < WAYS; w++) {
        float angle = 6.2832 * (float(w) + turn) / float(WAYS), highest = 0.0, close_ = 0.0, mean = 0.0, near = 1e-3;
        bool beside_body = is_one;
        for (int s = 0; s < STEPS; s++) {
            float out_ = (float(s) + start) / float(STEPS), out_px = 1.0 + reach_px * out_ * out_;
            // PERF: far looks go to a coarser copy, or each would fetch memory of its own
            vec2 there = at + out_px * vec2(cos(angle), sin(angle));
            vec3 to = place_at(there, log2(out_px / 8.0)) - here;
            if (s == 1 && !is_one) beside_body = is_body(clamp(there, vec2(0.0), uFoundPx - 1.0)); // the ground at their feet
            float off_m = length(to), rise = max(dot(to, normal) / off_m - LEAST_RISE, 0.0);
            float by_px = smoothstep(2.0 * CREASE_M, 0.0, out_px / px_per_m); // looks that are about a crease
            float beside = rise * smoothstep(CREASE_M, 0.4 * CREASE_M, off_m);
            close_ = max(close_, beside);
            mean += beside * by_px;
            near += by_px;
            highest = max(highest, rise * smoothstep(REACH_M, 0.3 * REACH_M, off_m));
        }
        wide += highest / float(WAYS);
        // the root carries the shade of a body farther; elsewhere it is mostly the mean, for one blade of grass is no wall
        if (beside_body) on_body += sqrt(close_) / float(WAYS);
        else crease += mix(mean / near, close_, 0.5) / float(WAYS);
    }
    crease *= 1.0 - stand;
    wide *= 1.0 - stand;
    outColour.x = pow(max(1.0 - crease, 0.0), CREASE_DARK) * pow(max(1.0 - on_body, 0.0), BODY_DARK) * pow(1.0 - wide, WIDE_DARK);
}
#else
uniform sampler2DMS uPicture; // as it was drawn
uniform sampler2D uGlow; // what FIND found: how open, how far off
uniform float uShade;    // so much of the shade is laid on, 0..1
const float SAME = 0.012;     // a neighbour that much nearer or farther, by the distance of the place, is something else; with less, flat ground is striped
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float far = far_at(px), open = 1e-4, sum = 1e-4; // where no neighbour is like it: open
    for (int i = 0; i < 4; i++) { // each look takes in 2 x 2, all together 4 x 4
        vec2 there = textureLod(uGlow, (floor(vec2(px) * uFoundPx / screen.xy) + vec2(i & 1, i >> 1) * 2.0) / vec2(textureSize(uGlow, 0)), 0.0).xy;
        float same = max(1.0 - abs(there.y - far) / (SAME * far), 0.0);
        open += there.x * same;
        sum += same;
    }
    // what shines by itself after dark, as lit paper, needs no light of the sky
    float shines = shade_rgb.w > 0.0 ? shade_rgb.w * smoothstep(0.15, 0.60, luminance(texelFetch(uPicture, px, 0).rgb)) : 0.0;
    outColour = vec4(vec3(mix(1.0, open / sum, uShade * (1.0 - shines))), 1.0);
}
#endif
#endif
