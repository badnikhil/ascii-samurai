// only what is brighter than the rest, small; its mip levels are the glow
#ifdef VERTEX
out vec2 vUv;
flat out vec3 vEyes[2];
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    for (int i = 0; i < 2; i++) vEyes[i] = eye_on_screen(i);
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
flat in vec3 vEyes[2];
uniform sampler2D uPicture;
out vec4 outColour;
void main() {
    vec3 seen = max(texture(uPicture, vUv).rgb, 0.0);
    // her eyes have a glow of their own (develop.glsl): the coarse levels would set it beside her face
    for (int i = 0; i < 2; i++) seen *= smoothstep(0.7, 1.0, distance(vUv * screen.xy, vEyes[i].xy) / vEyes[i].z);
    float level = luminance(seen);
    outColour = vec4(min(seen * smoothstep(0.75, 1.7, level), 2.2), 1.0);
}
#endif
