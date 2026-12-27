// The signs of the ground, strewn once at the start into pictures that repeat without a seam: two for each
// kind of ground, and one of noise for running water. The ground then looks them up. r: ink as the font has it, g: a number of the sign.
// not dimmed: it bakes patterns, no picture
#ifdef VERTEX
out vec2 vCell;
void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; // one triangle over the whole of it
    vCell = corner * float(STREWN_CELLS);
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
#else
in vec2 vCell;
uniform int uLayer;
out vec4 outColour;
// The signs of each: close ones that shut the surface, and larger ones strewn over them. code - 32
const ivec4 CLOSE[9] = ivec4[](
    ivec4(5, 3, 10, 6), ivec4(5, 26, 10, 27), ivec4(94, 29, 5, 13), ivec4(3, 5, 29, 15), ivec4(6, 16, 5, 32),
    ivec4(6, 5, 10, 94), ivec4(15, 29, 60, 5), ivec4(94, 29, 5, 63), ivec4(5, 3, 6, 10));
const ivec4 STREWN[9] = ivec4[](
    ivec4(12, 27, 2, 94), ivec4(14, 94, 13, 7), ivec4(94, 13, 63, 94), ivec4(3, 5, 26, 6), ivec4(79, 16, 8, 67),
    ivec4(12, 8, 94, 9), ivec4(15, 60, 8, 13), ivec4(94, 63, 8, 13), ivec4(12, 14, 94, 26));
const float SHARE[2] = float[](0.60, 0.34); // of the cells that have one
const int SAND = 1, WET_SAND = 2, ROCK = 3; // as in ground_material.h
// noise drawn out along x, as an ink brush draws a current; it repeats after COMBED_M
float combed() {
    float sum = 0.0;
    for (int i = -7; i <= 7; i++) sum += textureLod(uGrain, vCell / float(STREWN_CELLS) + vec2(float(i) * 0.12 / COMBED_M, 0.0), 0.0).g; // no longer steps than its grains
    return sum / 15.0;
}
void main() {
    if (uLayer == COMBED_LAYER) {
        outColour = vec4(combed(), 0.0, 0.0, 1.0);
        return;
    }
    int kind = uLayer / 2, lot = uLayer % 2;
    ivec4 set = lot == 0 ? CLOSE[kind] : STREWN[kind];
    // along x lies the way of the signs; how far they stray from it
    float turn = kind == SAND || kind == WET_SAND ? 0.9 : kind == ROCK ? 0.5 : 6.28;
    vec2 base = floor(vCell - 0.5), best = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 cell = base + vec2(i & 1, i >> 1);
        uint own = hash_at(ivec2(mod(cell, float(STREWN_CELLS))), 12u + uint(uLayer)), more = hash_u(own);
        if (unit(more) > SHARE[lot]) continue;
        vec2 aside = vec2(own & 255u, (own >> 8) & 255u) / 255.0 - 0.5;
        vec2 v = (vCell - (cell + 0.5 + aside * 0.7)) * vec2(1.0, STREWN_TALL);
        float a = turn * (float((own >> 16) & 255u) / 255.0 - 0.5), big = 1.25 + 0.75 * float(own >> 24) / 255.0;
        vec2 in_ = vec2(v.x * cos(a) + v.y * sin(a), v.x * sin(a) - v.y * cos(a)) / (vec2(1.0, STREWN_TALL) * big) + 0.5;
        if (any(lessThan(in_, vec2(0.0))) || any(greaterThan(in_, vec2(1.0)))) continue;
        float ink = textureLod(uGlyphs, vec3(in_, float(set[(more >> 3) & 3u])), 0.5).r;
        if (ink > best.x) best = vec2(ink, unit(hash_u(more)));
    }
    outColour = vec4(best, 0.0, 1.0);
}
#endif
