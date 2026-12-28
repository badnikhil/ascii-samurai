// The letters of a blow (look_blow.c): the arc behind her blade and the line of the cut on what it met.
// They are light: nothing dims them, and they are bright enough that at night the glow takes them up.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aAlong;
layout(location = 2) in vec3 aOver;
layout(location = 3) in vec3 aLook; // how much of it is left, how white, the glyph
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph, vLeft, vKind;
void main() {
    vKind = aLook.y;
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    // whichever way she cuts, the letters are never seen from behind
    vec3 along = dot(cross(aAlong, aOver), eye.xyz - aPos) < 0.0 ? -aAlong : aAlong;
    vAt = corner * vec2(0.5, -0.5) + 0.5;
    vGlyph = aLook.z;
    vLeft = min(1.0, 2.0 * aLook.x);
    vColour = mix(vec3(1.05, 1.40, 1.90), vec3(2.8, 3.4, 4.1), min(aLook.y, 1.0)) * mix(0.6, 1.0, aLook.x);
    if (aLook.y > 1.5) vColour = aLook.y > 2.5 ? vec3(0.95, 0.66, 0.36) : mix(vec3(1.6, 0.45, 0.10), vec3(3.0, 2.2, 1.2), aLook.x); // a splinter; a spark cools
    if (aLook.y > 13.95) { // dark crumbs of earth, some of them torn grass
        vColour = mix(vec3(0.125, 0.082, 0.050), vec3(0.230, 0.290, 0.085), fract(aLook.y + 0.001)) * (lit_rgb.rgb + sky.rgb) * world_left();
        vLeft = min(1.0, 2.0 * aLook.x);
    } else if (aLook.y > 12.5) { // earth and chips of wood that a landing throws up
        vColour = mix(vec3(0.17, 0.11, 0.06), vec3(0.40, 0.28, 0.15), fract(aLook.y)) * (lit_rgb.rgb + sky.rgb) * world_left();
        vLeft = min(1.0, 2.0 * aLook.x);
    } else if (aLook.y > 11.5) { // wood that is being cut
        vColour = vec3(2.1, 1.65, 1.0);
    } else if (aLook.y > 10.5) { // the print of a hoof: hardly any light comes into it
        vColour = vec3(0.045, 0.034, 0.028) * (lit_rgb.rgb + sky.rgb) * world_left();
        vLeft = aLook.x;
    } else if (aLook.y > 9.5) { // where a bolt has torn the bark off
        vColour = mix(vec3(0.62, 0.50, 0.34) * (lit_rgb.rgb + sky.rgb), vec3(3.0, 0.85, 0.16), aLook.x) * world_left();
        vLeft = 0.9;
    } else if (aLook.y > 8.5) { // the air round a bolt
        vColour = vec3(0.75, 1.15, 2.60);
        vLeft = aLook.x;
    } else if (aLook.y > 7.5) { // the bolt
        vColour = mix(vec3(1.6, 1.3, 3.2), vec3(2.6, 3.0, 3.9), aLook.x);
        vLeft = min(1.0, 1.6 * aLook.x);
    } else if (aLook.y > 5.5) { // the light of her eyes
        float edge = aLook.y - 6.0;
        vColour = vGlyph < 0.0 ? mix(vec3(0.004, 0.05, 0.16), vec3(0.10, 0.75, 1.50), edge * edge * edge) : mix(vec3(0.10, 0.60, 1.10), vec3(0.75, 2.10, 2.90), edge);
        vLeft = aLook.x;
    } else if (aLook.y > 4.5) { // a drop of water has the light of the hour
        vColour = (0.8 * lit_rgb.rgb + 0.8 * sky.rgb + 0.5 * horizon.rgb + vec3(0.03, 0.04, 0.05)) * world_left();
        vColour = mix(vec3(dot(vColour, vec3(0.3, 0.6, 0.1))) * vec3(0.92, 1.0, 1.08), vColour, 0.3); // clear water: in a red sun it is no ember,
        vColour *= min(1.0, 0.8 / max(vColour.g, 0.01)); // and it never glows
        vLeft = 0.9;
        if (aLook.y > 5.1) { // before a large fire: water glitters, steam is pale
            vColour = (aLook.y > 5.3 ? vec3(1.15, 1.20, 1.25) : vec3(1.02, 0.98, 0.95)) * world_left();
            vLeft = aLook.y > 5.3 ? 0.95 : 0.85 * aLook.x;
        }
    } else if (aLook.y > 3.5) { // dust: it has no light of its own
        vColour = vec3(0.52, 0.44, 0.36) * world_left();
        vLeft = 0.6 * aLook.x;
        if (snow_lies.z > 0.0) { // powder of snow, some of it in its own shade, or it would not be seen before snow
            vColour = (mix(0.35, 1.5, unit(hash_u(uint(gl_InstanceID)))) * (1.3 * lit_rgb.rgb + 0.8 * sky.rgb) + flash_lit(aPos)) * world_left();
            vLeft = aLook.x;
        }
    }
    gl_Position = to_screen * vec4(aPos + along * corner.x + aOver * corner.y, 1.0);
    gl_Position.z -= nearer_z(0.03, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph, vLeft, vKind;
#ifdef STILL
out vec4 outWay; // as in her_speed.glsl
void main() {
    if (vKind < 12.95 || ink_at(vGlyph, vAt) * vLeft < 0.2) discard;
    outWay = vec4(0.0, 0.0, gl_FragCoord.w, 1.0);
}
#else
out vec4 outColour;
void main() {
    if (vGlyph < -1.5) {
        outColour = vec4(vColour, 0.80 * vLeft);
        return;
    }
    if (vGlyph < 0.0) { // the glow; a glow belongs to the dark
        vec2 off = vAt * 2.0 - 1.0;
        float soft = max(1.0 - dot(off, off), 0.0);
        outColour = vec4(0.22, 0.62, 1.25, 0.03 * soft * soft * vLeft * mix(0.3, 1.0, shade_rgb.w));
        return;
    }
    float ink = ink_at(vGlyph, vAt) * vLeft;
    if (ink < 0.02) discard;
    outColour = vec4(vColour, ink);
}
#endif
#endif
