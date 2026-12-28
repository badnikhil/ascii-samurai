// How much of the sky a place sees, from the heights of all that stands round it (glr_sky_shade.c draws them from above).
// x: on the ground, y: 1.5 m over it; z: how high the top is there, w: the ground, both from sky_box.w
// not dimmed: it works on the finished picture
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uPicture; // heights from above
out vec4 outColour;
const float FAR_M[4] = float[](0.35, 1.0, 2.4, 5.5);
float top_at(vec2 uv) { return SKY_SHADE_DEEP_M * (1.0 - 2.0 * texture(uPicture, uv).r); }
void main() {
    float ground = height_at(sky_box.xy + vUv / sky_box.z) - sky_box.w, top = top_at(vUv);
    vec2 open = vec2(0.0);
    for (int i = 0; i < 12; i++) {
        float turn = 0.5236 * float(i);
        vec2 way = vec2(cos(turn), sin(turn)) * sky_box.z, rise = vec2(0.0);
        for (int k = 0; k < 4; k++) rise = max(rise, (top_at(vUv + way * FAR_M[k]) - ground - vec2(0.15, 1.5)) / FAR_M[k]);
        open += 1.0 / (1.0 + rise * rise) / 12.0; // the sky over that edge, by how squarely its light falls
    }
    open = pow(open, vec2(2.6)); // by eye: told more strongly than it is, or nobody sees that a house stands on the ground
    outColour = vec4(open, top > ground + 0.3 ? top : ground + 8.0, ground);
}
#endif
