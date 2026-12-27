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
// The light that lit things near by throw onto a place, and that of the sky (bounce.glsl), in the measure of stage_of. It was worked out in the
// picture before for what was seen there.
uniform sampler2D uBounce;
vec3 bounced(vec3 pos) {
    vec4 there = to_last * vec4(pos, 1.0);
    return has(BOUNCE) || has(SKYLIGHT) ? textureLod(uBounce, there.xy / there.w * 0.5 + 0.5, 0.0).rgb : vec3(0.0);
}
// What stage_mixed() and from_west() hold of the light of the sky: it goes where bounced() brings the true one.
vec3 sky_as_flat(vec3 normal, float from_sky) {
    return has(SKYLIGHT) ? flat_sky() * from_sky + from_west(normal) : vec3(0.0);
}
// 1 / how far off what a sample of a pixel shows is, metres along the line of sight. That is what the card keeps as depth.
float nearness(sampler2DMS depth, ivec2 at, int samp) {
    float per_m = (1.0 - texelFetch(depth, at, samp).r) / ORBIT_NEAR_M;
    // still water leaves no depth (pond.glsl): it is where the line of sight meets its level
    float falls = -fwd.z - up.z * (float(at.y) + 0.5 - 0.5 * screen.y) / screen.z;
    return per_m < 1e-3 && falls > 0.0 && eye.z > flood.x ? falls / (eye.z - flood.x) : per_m;
}
// light as the screen wants it (sRGB); the grain keeps the dark free of bands
vec4 on_screen(vec3 light, vec2 px) {
    float grain = fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
    vec3 bright = 1.055 * pow(max(light, 1e-6), vec3(1.0 / 2.4)) - 0.055;
    return vec4(mix(bright, light * 12.92, lessThan(light, vec3(0.0031308))) + (grain - 0.5) / 255.0, 1.0);
}
