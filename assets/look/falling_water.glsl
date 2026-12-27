// The water of the fall and its pool, for every program that shows some of it; after common.glsl.
// How much water is in the sheet there: threads that wander slowly, and the clots that fall in them. Both belong to the
// moment at which that water came over the edge, so they fall with it.
float water_in(float lane, float born) {
    // the picture of the noise comes round again: gone through aslant, by the golden section, it does not do so within hours
    float threads_ = textureLod(uRough, vec2(lane * 0.031 + born * 0.0266, born * 0.043), 0.0).r;
    float clots = textureLod(uRough, vec2(lane * 0.057 + 0.37 + born * 0.315, born * 0.51), 0.0).r;
    float fine = textureLod(uRough, vec2(lane * 0.19 + 0.11 + born * 0.680, born * 1.10), 0.0).r;
    // it comes in pulses, one or two a second, a little later at the sides
    float beat = textureLod(uRough, vec2(0.21 + (born + 0.004 * abs(lane - 32.0)) * 0.0618, (born + 0.004 * abs(lane - 32.0)) * 0.1), 0.0).r;
    return 0.46 * threads_ + 0.30 * clots + 0.16 * fine + 0.24 * beat - 0.07;
}
uniform vec4 uShares[16]; // how much of the water each lane has, against the mean; more after rain
float share_at(int i) { i = clamp(i, 0, 63); return uShares[i >> 2][i & 3]; } // of an even share: 0 behind a stone that stands out, 3 where the edge is low
float share_of(float lane) { float s = share_at(int(lane)); return 0.11 * (min(s, 2.4) - 1.0) - smoothstep(0.16, 0.03, s); }
float hole_of(float broken) { return mix(0.20, 0.445, broken); } // more water than this: there it is no hole
// the light on white water: whiter than on stone, for it throws back the whole sky with the sun
vec3 on_foam(float lit) {
    vec3 sun = less_orange(lit_rgb.rgb);
    sun = mix(sun, luminance(sun) * vec3(0.90, 0.98, 1.04), 0.65 * lit_rgb.w * smoothstep(0.32, 0.6, to_sun.z));
    vec3 shade = shade_rgb.rgb * 1.7 + 0.06; // in the shade it has the light of the sky, paler than stone shows it
    return mix(mix(shade, vec3(luminance(shade)) * vec3(0.92, 1.05, 1.30) * 1.5, 0.6 * lit_rgb.w), sun, lit);
}
// The pool's mirror lies whole only between the waves and away from the fall, in pieces longer across than deep: how much
// of it is seen at a place. local: from the lip, down the stream and to the left; r: from the line where the water lands
float pool_mirror(vec2 place, vec2 local, float r) {
    float calm = smoothstep(1.6, 4.2, r) * (1.0 - smoothstep(5.0, 6.6, local.x)), t = screen.w;
    if (calm <= 0.0) return 0.0;
    vec2 seen_at = vec2(dot(place, right.xy), dot(place, normalize(fwd.xy)));
    float piece = 0.6 * rough_at(seen_at * vec2(0.45, 2.1) + vec2(0.05, 0.10) * t, 6.0) + 0.4 * rough_at(seen_at * vec2(0.9, 4.7) - vec2(0.07, 0.16) * t, 6.0);
    return smoothstep(0.42, 0.52, piece) * calm;
}
float from_landing(vec2 local) { return length(vec2(local.x - 1.7, max(abs(local.y) - 2.0, 0.0))); }
