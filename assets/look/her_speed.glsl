// How far every point of her and of other people has moved in the picture since the picture before.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 3) in uint aStuff;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
layout(location = 7) in vec3 aPosBefore;
layout(std140) uniform BonesBefore { vec4 bones_before[2 * 4 * (FORMS_MAX + 1)]; };
uniform vec4 uScreenBefore[4]; // to_screen of the picture before
out vec4 vNow, vBefore;
flat out int vStuff;
vec3 carried_before(vec3 p, uint part, float share) { // as carried() in common.glsl
    if (part > uint(FORMS_MAX)) return p;
    vec3 to[2];
    for (int i = 0; i < 2; i++) {
        int bone = int(part) * 8 + i * 4;
        to[i] = bones_before[bone].xyz * p.x + bones_before[bone + 1].xyz * p.y + bones_before[bone + 2].xyz * p.z + bones_before[bone + 3].xyz;
    }
    return mix(to[0], to[1], share);
}
void main() {
    vStuff = int(aStuff);
    vNow = to_screen * vec4(carried(aPos, aPart, aShare), 1.0);
    vBefore = mat4(uScreenBefore[0], uScreenBefore[1], uScreenBefore[2], uScreenBefore[3]) * vec4(carried_before(aPosBefore, aPart, aShare), 1.0);
    gl_Position = vNow;
}
#else
in vec4 vNow, vBefore;
flat in int vStuff;
out vec4 outWay; // pixels; then 1 / how far off, 1 / m
void main() {
    // always to be read: her face, and in a cut her sword and the hands on it. The arc of letters is the streak of the blade
    bool is_sharp = vStuff == FACE || vStuff == EYE || vStuff == BLADE || vStuff == GUARD || vStuff == HILT || is_skin(vStuff);
    vec2 way = is_sharp || vBefore.w <= 0.0 ? vec2(0.0) : (vNow.xy / vNow.w - vBefore.xy / vBefore.w) * 0.5 * screen.xy;
    outWay = vec4(way, gl_FragCoord.w, 0.0);
}
#endif
