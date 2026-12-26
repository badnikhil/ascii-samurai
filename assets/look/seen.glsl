// What the finished picture shows in a pixel, by the depth of its samples.
// how far what is seen in a pixel is from the eye, metres along the line of sight
float seen_m(sampler2DMS depth, vec2 px) {
    vec2 at = (px * 2.0 - screen.xy) / (2.0 * screen.z);
    return length(vec3(at, 1.0)) * 2.0 * ORBIT_NEAR_M / max(1.0 - (texelFetch(depth, ivec2(px), 0).r * 2.0 - 1.0), 1e-5);
}
// is it she (or a man) who is seen there? Her form is known also where a house stands before her
bool is_somebody(sampler2D form, sampler2DMS depth, vec2 px) {
    vec4 there = texelFetch(form, ivec2(px), 0);
    return there.w > 0.5 && seen_m(depth, px) > there.z - 0.25;
}
