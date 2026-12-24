// light to colours of the screen
#ifdef VERTEX
uniform sampler2D uPicture;
out vec2 vUv;
flat out vec4 vEyes[2]; // w: how bright the eye is in the picture, 0 when something covers it
void main() {
    for (int i = 0; i < 2; i++) {
        vec3 at = eye_on_screen(i), sum = vec3(0.0);
        for (int tap = 0; tap < 9; tap++)
            sum += textureLod(uPicture, (at.xy + (vec2(tap % 3, tap / 3) - 1.0) * 0.12 * at.z) / screen.xy, 0.0).rgb;
        vEyes[i] = vec4(at, clamp((sum.b - sum.r) / 9.0, 0.0, 1.0) * eyes[i].w);
    }
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
flat in vec4 vEyes[2];
uniform sampler2D uPicture, uGlow;
out vec4 outColour;
void main() {
    vec3 seen = texture(uPicture, vUv).rgb;
    if (has(GLOW)) {
        vec3 glow = textureLod(uGlow, vUv, 1.5).rgb * 0.22 + textureLod(uGlow, vUv, 3.0).rgb * 0.22
                  + textureLod(uGlow, vUv, 4.5).rgb * 0.18;
        for (int i = 0; i < 2; i++) {
            float off = distance(vUv * screen.xy, vEyes[i].xy) / vEyes[i].z;
            float z = vEyes[i].z, off2 = off * off;
            vec3 far = EYE_LIGHT * (0.42 * exp(-1.6 * off2) + 0.040 * exp(-0.15 * off2));
            vec3 between = EYE_LIGHT * vec3(0.55, 0.90, 1.0) * (0.30 * exp(-3.2 * off2) + 0.022 * exp(-0.30 * off2)); // the eyes are 1.8 z apart: two lights, not one
            vec3 near = EYE_LIGHT * (0.130 * exp(-2.4 * off2) + 0.014 * exp(-0.35 * off2));
            glow += vEyes[i].w * mix(mix(far, between, smoothstep(5.0, 7.0, z)), near, smoothstep(7.0, 22.0, z));
        }
        seen += glow * mix(0.03, 1.0, shade_rgb.w); // a glow belongs to the dark
    }
    vec2 off = (vUv - 0.5) * vec2(1.0, 0.8);
    seen *= 1.0 - 0.45 * dot(off, off);
    seen *= 1.25;
    seen = seen * (1.0 + seen / 9.0) / (1.0 + seen * 0.85);
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    outColour = vec4(pow(max(seen, 0.0), vec3(1.0 / 2.2)) + (noise - 0.5) / 255.0, 1.0);
}
#endif
