// the light of a firefly: one small sign that swells and fades. What it throws on the grass, the water and
// her comes in through lamp_light (common.glsl).
#ifdef VERTEX
layout(location = 0) in vec4 aFly; // where; w: glow
out vec2 vAt;
flat out vec3 vColour;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    vec3 pos = mirrored(aFly.xyz);
    float far = length(pos - eye.xyz);
    float size = max(0.055, 13.0 * far / screen.z) * mix(0.70, 1.05, aFly.w) * smoothstep(0.9, 2.2, far); // half its height; none before the lens, where it was a green sun
    pos += (right.xyz * corner.x * 0.5 + up.xyz * corner.y) * size;
    // green-yellow, and whiter at the height of the flash
    vColour = mix(vec3(0.42, 1.00, 0.08), vec3(0.80, 1.35, 0.05), aFly.w * aFly.w) * aFly.w * (uMirror > 0.0 ? 0.42 : 4.5) /* the water gives the sign back, too faint for a halo */ * world_left(true);
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = laid_in_water(pos);
}
#else
in vec2 vAt;
flat in vec3 vColour;
out vec4 outColour;
void main() {
    float ink = ink_at(79.0, vAt); // o: the stars in the water are * and +
    if (ink < 0.03) discard;
    outColour = vec4(vColour, ink);
}
#endif
