// light to colours of the screen
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uPicture, uGlow;
out vec4 outColour;
void main() {
    vec3 seen = texture(uPicture, vUv).rgb;
    if (has(GLOW)) {
        vec3 glow = textureLod(uGlow, vUv, 1.5).rgb * 0.22 + textureLod(uGlow, vUv, 3.0).rgb * 0.22
                  + textureLod(uGlow, vUv, 4.5).rgb * 0.18;
        seen += glow;
    }
    vec2 off = (vUv - 0.5) * vec2(1.0, 0.8);
    seen *= 1.0 - 0.75 * dot(off, off);
    float rods = dot(seen, vec3(0.033, 0.765, 0.202));
    seen = mix(mix(seen, rods * vec3(0.55, 0.85, 1.75), 0.55), seen, direct.w);
    seen *= 1.25;
    seen = seen * (1.0 + seen / 9.0) / (1.0 + seen * 0.85);
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    outColour = vec4(pow(max(seen, 0.0), vec3(1.0 / 2.2)) + (noise - 0.5) / 255.0, 1.0);
}
#endif
