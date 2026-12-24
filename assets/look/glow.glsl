// only what is brighter than the rest, small; then coarser copies of it, and back up with each added to the
// finer one (glr_glow.c). A light keeps its middle in every step: a texel gives itself to the two next to it by
// how near they are, 3 to 1 on the way down.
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
uniform sampler2D uPicture, uGlow;
uniform int uStep;     // 0 what is bright, 1 down, 2 up
uniform float uShare; // of the coarser copy
out vec4 outColour;
vec3 bright(vec2 uv) {
    vec3 seen = max(texture(uPicture, uv).rgb, 0.0);
    // her eyes have a glow of their own (develop.glsl): the coarse levels would set it beside her face
    for (int i = 0; i < 2; i++) seen *= smoothstep(0.7, 1.0, distance(uv * screen.xy, vEyes[i].xy) / vEyes[i].z);
    float level = luminance(seen);
    return min(seen * smoothstep(0.75, 1.7, level), 2.2);
}
void main() {
    vec2 texel = 1.0 / vec2(textureSize(uGlow, 0)), off = uStep == 0 ? 1.0 / screen.xy : texel * (uStep == 1 ? 0.75 : 0.5);
    vec3 sum = vec3(0.0);
    for (int tap = 0; tap < 4; tap++) {
        vec2 uv = vUv + (vec2(tap & 1, tap >> 1) * 2.0 - 1.0) * off;
        sum += uStep == 0 ? bright(uv) : textureLod(uGlow, uv, 0.0).rgb;
    }
    outColour = vec4(sum * 0.25 * (uStep == 2 ? uShare : 1.0), 1.0);
}
#endif
