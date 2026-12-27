// Whatever is smooth (discs out of focus, streaks, glow, mist, sky) is shown in characters. The picture is laid out in cells
// that stand still; each takes the light in its middle and shows one character of it, the brighter the denser:
//     vec2 cell = letter_cell(9.0);
//     vec3 shown = in_letters(smooth_light(cell_middle(px, cell)), LETTERS_DISC, px, cell);
const int LETTERS_IN_SET = 10;
const int LETTERS_DISC = 0, LETTERS_MIST = 1, LETTERS_GLOW = 2, LETTERS_STREAK = 3;
const int LETTER_SETS[40] = int[](14, 26, 11, 88, 56, 56, 47, 47, 16, 32,  // . : + x X X O O 0 @
                                  14, 26, 13, 13, 94, 94, 94, 29, 29, 10,  // . : - - ~ ~ ~ = = *
                                  14, 14, 26, 26, 11, 11, 11, 10, 10, 10,  // . . : : + + + * * *
                                  14, 13, 13, 13, 13, 29, 29, 29, 29, 3);  // . - - - - = = = = #
const vec2 INKED = vec2(0.14, 0.86); // of the height of a glyph: no ink is above or below
// wide: pixels in a picture 1080 high
vec2 letter_cell(float wide) { return wide * screen.y / 1080.0 * vec2(1.0, 2.0 * (INKED.y - INKED.x)); }
vec2 cell_middle(vec2 px, vec2 cell) { return (floor(px / cell) + 0.5) * cell; }
// off: pixels from the middle of the cell. level: 0..1, how dense the character is.
float letter_ink(float level, int set, vec2 off, vec2 cell) {
    vec2 in_ = off / cell + 0.5;
    vec2 at = vec2(in_.x, mix(INKED.y, INKED.x, in_.y));
    float place = clamp(level, 0.0, 1.0) * float(LETTERS_IN_SET - 1), lod = max(log2(24.0 / cell.x), 0.0);
    int first = min(int(place), LETTERS_IN_SET - 2) + set * LETTERS_IN_SET;
    vec2 two = vec2(textureLod(uGlyphs, vec3(at, float(LETTER_SETS[first])), lod).r, textureLod(uGlyphs, vec3(at, float(LETTER_SETS[first + 1])), lod).r);
    two = smoothstep(0.10, 0.55, two) * step(abs(in_.x - 0.5), 0.5) * step(abs(in_.y - 0.5), 0.5);
    return mix(two.x, two.y, smoothstep(0.75, 1.0, fract(place))); // near the border both are half there: it never jumps
}
float letter_level(vec3 light) { return pow(luminance(light), 0.38); }
// The paper of a cell has one colour, a third of its light; the ink has the rest, so that a cell is about as bright as what
// it stands for. Dense characters need less of it. Ink is no brighter than white: what it cannot hold stays in the paper.
const float PAPER_LIGHT = 0.33;
vec3 inked(vec3 light, float ink) {
    float most = max(max(light.r, light.g), max(light.b, 1e-4)), covers = mix(0.10, 0.45, letter_level(light));
    float gain = clamp(1.0 / most, 1.0, (1.0 - PAPER_LIGHT * (1.0 - covers)) / covers);
    return light * mix(clamp((1.0 - covers * gain) / (1.0 - covers), PAPER_LIGHT, 0.55), gain, ink);
}
vec3 in_letters(vec3 light, int set, vec2 px, vec2 cell) {
    vec2 middle = cell_middle(px, cell);
    float uneven = 0.20 * (unit(hash_at(ivec2(middle / cell), 5u)) - 0.5); // or an even light is a wall of one letter
    return inked(light, letter_ink(letter_level(light) + uneven, set, px - middle, cell));
}
