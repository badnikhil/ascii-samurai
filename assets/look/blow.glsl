// The letters of a blow (look_blow.c): the arc behind her blade and the line of the cut on what it met.
// They are light: nothing dims them, and they are bright enough that at night the glow takes them up.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aAlong;
layout(location = 2) in vec3 aOver;
layout(location = 3) in vec3 aLook; // how much of it is left, how white, the glyph
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph, vLeft;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    // whichever way she cuts, the letters are never seen from behind
    vec3 along = dot(cross(aAlong, aOver), eye.xyz - aPos) < 0.0 ? -aAlong : aAlong;
    vAt = corner * vec2(0.5, -0.5) + 0.5;
    vGlyph = aLook.z;
    vLeft = min(1.0, 1.6 * aLook.x);
    vColour = mix(vec3(1.05, 1.15, 1.40), vec3(2.6, 2.7, 2.9), aLook.y) * mix(0.5, 1.0, aLook.x);
    gl_Position = to_screen * vec4(aPos + along * corner.x + aOver * corner.y, 1.0);
    gl_Position.z -= nearer_z(0.03, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph, vLeft;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt) * vLeft;
    if (ink < 0.02) discard;
    outColour = vec4(vColour, ink);
}
#endif
