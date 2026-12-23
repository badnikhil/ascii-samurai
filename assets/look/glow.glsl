// only what is brighter than the rest, small; its mip levels are the glow
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uPicture;
out vec4 outColour;
void main() {
    vec3 seen = max(texture(uPicture, vUv).rgb, 0.0);
    float level = luminance(seen);
    outColour = vec4(min(seen * smoothstep(0.75, 1.7, level), 2.2), 1.0);
}
#endif
