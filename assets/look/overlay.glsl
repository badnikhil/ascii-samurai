// the text of the HUD over the picture; colours are times their own share
// not dimmed: the words over the picture
#ifdef VERTEX
void main() { gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0, 1); }
#else
uniform sampler2D uCells;
uniform vec4 uView;  // the picture in the window
uniform vec3 uPlace; // the screen's size in pixels, 1 - how much the picture is dimmed
out vec4 outColour;
void main() {
    vec2 px = vec2(gl_FragCoord.x - uView.x, uView.y + uView.w - gl_FragCoord.y) * uPlace.xy / uView.zw;
    vec2 cells = vec2(textureSize(uCells, 0)), at = px / uPlace.xy * cells;
    vec4 cell = texelFetch(uCells, ivec2(at), 0);
    float glyph = floor(cell.r * 255.0 + 0.5);
    float keep = uPlace.z;
    vec3 add = vec3(0.0);
    if (glyph > 0.5) {
        keep *= 0.3;
        add = vec3(6.0, 8.0, 12.0) / 255.0;
        if (glyph < float(textureSize(uGlyphs, 0).z) - 0.5 && textureLod(uGlyphs, vec3(fract(at), glyph), 0.0).r > 0.5) {
            keep = 0.0;
            add = cell.gba;
        }
    }
    outColour = vec4(add, 1.0 - keep);
}
#endif
