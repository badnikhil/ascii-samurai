// the body under the letters: dark, and it hides what is behind it
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
uniform int uPass; // 0 the picture, 1 + n shadow map n, 3 the outline
out vec3 vPos, vNormal;
out vec2 vPlace;
flat out int vStuff;
void main() {
    vPos = aPos; vNormal = aNormal; vPlace = aPlace; vStuff = int(aStuff);
    if (uPass == 1 || uPass == 2) {
        gl_Position = to_shadow[uPass - 1] * vec4(aPos, 1.0);
        return;
    }
    float grow = uPass == 3 ? 1.6 / screen.z * length(aPos - eye.xyz) : 0.0;
    gl_Position = to_screen * vec4(aPos + aNormal * grow, 1.0);
    gl_Position.z -= 2.0 * NEAR_M * nearer_m(vStuff) / max(gl_Position.w, NEAR_M);
}
#else
in vec3 vPos, vNormal;
in vec2 vPlace;
flat in int vStuff;
uniform int uPass;
out vec4 outColour;
void main() {
    if (uPass == 3) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
    if (uPass != 0) { outColour = vec4(1.0); return; }
    vec3 normal = normalize(vNormal), to_eye = normalize(eye.xyz - vPos);
    if (dot(normal, to_eye) < 0.0) normal = -normal;
    float open = contact_at(vPos, normal) * 0.5 + 0.5;
    vec3 light = light_on(vPos, normal, open) * fold_open(vStuff, vPlace) * stage_light(vStuff < WOOD);
    vec3 colour = stuff_colour(vStuff, vPlace);
    float mass = vStuff == FACE || vStuff == SKIN ? 0.80 : 0.055;
    // with the sun behind her its light creeps round the edge
    float behind = has(RIM) ? max(dot(-to_eye, to_light.xyz), 0.0) : 0.0;
    float edge = pow(max(1.0 - abs(dot(normal, to_eye)), 0.0), 3.0) * behind * smoothstep(-0.7, 0.0, dot(normal, to_light.xyz));
    vec3 seen = colour * light * mass + (colour * 0.7 + 0.2) * direct.rgb * edge * 1.3;
    if (!has(FILL)) seen = vec3(0.0);
    if (!has(SURFACE) && has(LETTERS)) { // to compare: the letters of a grid on the screen
        vec2 cell = gl_FragCoord.xy / vec2(6.0, 12.0);
        float level = luminance(light) / max(luminance(direct.rgb + sky.rgb), 1e-4);
        vec3 pick = ramp_pick(0, pow(level, 0.72), 0.0);
        seen = mix(seen, colour * light * 1.05, ink_of(pick, vec2(fract(cell.x), 1.0 - fract(cell.y))));
    }
    outColour = vec4(haze(seen, vPos), 1.0);
}
#endif
