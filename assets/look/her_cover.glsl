// How much of her is hidden: a net of points over her, one pixel each, of which only those are drawn that lie on her
// (uWhole 1) or on what is hidden of her (0). The card counts them (glr_through.c); nothing is seen of it.
// not dimmed: it is about her, who stays bright
#ifdef VERTEX
uniform sampler2D uHerForm;
uniform sampler2DMS uDepth;
uniform float uWhole;
const int NET = 40;
bool is_drawn(vec2 px) {
    vec4 form = texelFetch(uHerForm, ivec2(px), 0);
    if (form.w <= 0.5 || form.w >= float(CLOTH_OF_MEN)) return false;
    if (uWhole > 0.5) return true;
    vec2 at = (px * 2.0 - screen.xy) / (2.0 * screen.z);
    float up_way = normalize(fwd.xyz + right.xyz * at.x + up.xyz * at.y).z, deep_m = seen_m(uDepth, px);
    for (int i = 0; i < 4; i++) { // on the edge of a man or of her sleeve the sample shows him or it: that hides nothing
        vec4 beside = texelFetch(uHerForm, ivec2(px) + ivec2(i & 1, i >> 1) * 2 - 1, 0);
        if (beside.w > 0.5) form.z = min(form.z, beside.z);
    }
    return form.z - deep_m > 0.21 && eye.z + up_way * deep_m > her.z + 0.70; // as hides() in her.glsl
}
void main() {
    vec4 middle = to_screen * vec4(her.xyz + vec3(0.0, 0.0, 0.85), 1.0);
    vec2 cell = vec2(gl_VertexID % NET, gl_VertexID / NET) / float(NET - 1) * 2.0 - 1.0;
    vec2 px = floor((middle.xy / middle.w * 0.5 + 0.5) * screen.xy + cell * screen.z / middle.w) + 0.5;
    bool is_in = middle.w > 0.0 && all(greaterThan(px, vec2(0.0))) && all(lessThan(px, screen.xy));
    gl_Position = is_in && is_drawn(px) ? vec4(px / screen.xy * 2.0 - 1.0, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
#else
out vec4 outColour;
void main() { outColour = vec4(0.0); }
#endif
