// The ground is made of upright characters, one to a cell, on paper of one colour. A cell belongs to a place of the land
// and has about the same size in the picture wherever it lies: from afar it covers more metres, and seen flat it is
// longer. Signs that lay in the land, turned any way, were squeezed to blots by a low camera.
const float LAND_WIDE = 8.5, LAND_TALL = 1.6; // of a cell: pixels in a picture 1080 high; its height against that
struct LandCell {
    vec2 aside; // from here to its middle, metres: whoever asks for the ground asks there, so that it has one colour
    vec2 at;    // in the glyph, right and down; outside of 0..1 there is none
    uint own;   // a number of the cell
    float lod;  // of the glyph
    float shown; // 0..1: less while the camera turns and it gives way to another
};
// The next larger size of a few. PERF and calm: were it smooth, the net would bend and crawl as she walks
float stepped(float metres) { return exp2(0.5 * ceil(2.0 * log2(metres))); }
// The rows run across the picture, so a camera that turns must lay them anew. They keep to headings a step apart, and each
// place goes from one to the next at a moment of its own, spread over the whole step: the signs stay on the ground, one after
// the other goes out and another comes. All at once it was a jump of the whole picture.
const float USUAL_YAW = 1.0471976, HEADINGS = 24.0, YAW_STEP = 6.2831853 / HEADINGS; // YAW_RAD in orbit.c; 15 degrees
const float FADES = 0.05; // of a step: so long a sign takes to go out or to come
// So far ahead, metres, a row is moved at a place: over open land the rows wind, and they go round a rise. Straight ones were
// scan lines. With height_m the rows bend as contour lines do. Over a metre it must change by less than that, or rows fold.
float row_bends(vec2 world, float height_m, float share) {
    return share * (0.62 * sin(world.x * 0.55 + 1.1 * sin(world.y * 0.31)) + 0.42 * sin(world.y * 0.72 + world.x * 0.40 + 0.9 * sin(world.x * 0.23)) + 0.09 * sin(world.x * 3.3 + world.y * 0.8 + 0.6 * sin(world.y * 1.3)) + 0.8 * height_m);
}
// slope: how fast the ground rises there, east and north; heading: of the rows, in steps; net: 0, or 1 for a
// second lot of signs between the first: its rows bend elsewhere, so the two together have none
LandCell cell_in_rows(vec3 pos, vec2 slope, float heading, float net) {
    vec3 way = pos - eye.xyz;
    float far = length(way), closer = clamp(sqrt(screen.z / far * 1080.0 / min(screen.x, screen.y) / 140.0), 1.0, 1.3); // near the eye they are larger, but by less than the land
    float wide_m = closer * LAND_WIDE * min(screen.x, screen.y) / 1080.0 * far / screen.z, yaw = USUAL_YAW + YAW_STEP * heading;
    float steep = max((-way.z + dot(slope, way.xy)) / far, 0.08); // a metre of the land is so much higher in the picture
    vec2 ahead = vec2(cos(yaw), sin(yaw)), across = vec2(ahead.y, -ahead.x), world = pos.xy + mod(origin.xy, 1024.0) + net * vec2(13.7, 7.9);
    vec2 cell_m = vec2(stepped(wide_m), stepped(wide_m * LAND_TALL / steep));
    const float STEP_M = 0.05;
    float share = smoothstep(0.9, 0.35, cell_m.y); // far off and seen flat a cell is longer than the bends, and they broke it up
    float high = pos.z + origin.z, bend = row_bends(world, high, share), at_m = dot(world, ahead) + bend;
    // how fast the bend grows across and ahead
    float bends_across = (row_bends(world + across * STEP_M, high + dot(slope, across) * STEP_M, share) - bend) / STEP_M;
    float grows_ahead = max(1.0 + (row_bends(world + ahead * STEP_M, high + dot(slope, ahead) * STEP_M, share) - bend) / STEP_M, 0.3);
    cell_m.y *= grows_ahead; // or the rows would crowd where they bend
    cell_m.y = stepped(cell_m.y / 1.19); // 1.19: the middle of a step
    float row = floor(at_m / cell_m.y), to_row_m = (row + 0.5) * cell_m.y - at_m;
    // From here straight up or down the picture to the middle of the row: a way ahead over the land leans, and with it the signs did.
    vec3 seen_x = right.xyz - fwd.xyz * dot(way, right.xyz) / dot(way, fwd.xyz), seen_y = up.xyz - fwd.xyz * dot(way, up.xyz) / dot(way, fwd.xyz);
    float lean = dot(vec3(ahead, dot(slope, ahead)), seen_x) / dot(vec3(across, dot(slope, across)), seen_x), up_m = to_row_m / (grows_ahead - lean * bends_across), aside_m = -up_m * lean;
    float col = (dot(world, across) + aside_m) / cell_m.x + unit(hash_at(ivec2(int(row), int(heading)), 77u)); // each row begins elsewhere
    uint own = hash_at(ivec2(int(floor(col)), int(row)), 78u + uint(heading));
    float along_m = (floor(col) + 0.5 - col) * cell_m.x; // to the middle, along the bent row
    vec2 aside = across * (aside_m + along_m) + ahead * (up_m - along_m * bends_across / grows_ahead);
    float under_m = dot(vec3(aside, dot(slope, aside)), seen_y); // the middle is so much higher in the picture
    float in_y = 0.5 - 1.12 * under_m * grows_ahead / (cell_m.y * steep) + 0.24 * (chance(own, 0u) - 0.5); // no sign stands quite on its line, or it is a ruled page
    return LandCell(aside, vec2(fract(col), mix(0.86, 0.14, in_y)), own, max(log2(24.0 * far / screen.z / cell_m.x), 0.0), 1.0); // 24: texels of a glyph
}
// When in a step the place turns over, 0..1. It rises everywhere: where it lay flat many signs were gone at once, and a
// camera that stands between two headings saw bare soil
float turns_over(vec2 xy) {
    vec2 at = (xy + mod(origin.xy, 1024.0)) * 1.3;
    return fract(at.x * 0.50 + at.y * 0.35 + 0.3 * sin(at.x * 0.6 + 0.8 * sin(at.y * 0.5)) + 0.2 * sin(at.y * 0.8 + 0.7 * sin(at.x * 0.7)));
}
LandCell land_cell(vec3 pos, vec2 slope, float net) {
    // 0.002: the camera that never turns has one net. Counted round the circle, or one heading would have two
    float turned_ = mod((atan(fwd.y, fwd.x) - USUAL_YAW) / YAW_STEP + 0.002, HEADINGS), before = floor(turned_), part = max(turned_ - before - 0.002, 0.0);
    LandCell cell = cell_in_rows(pos, slope, before, net);
    float left = turns_over(pos.xy + cell.aside) - part;
    if (left < 0.0) { // asked in the middle of a sign, so none is cut in two
        cell = cell_in_rows(pos, slope, mod(before + 1.0, HEADINGS), net);
        left = part - turns_over(pos.xy + cell.aside);
    }
    cell.shown = part == 0.0 ? 1.0 : smoothstep(0.0, FADES, left);
    return cell;
}
// Every sign stands anywhere in its cell, as far as its ink leaves room: always in the middle they were a grid laid on the land.
// x: so far to either side; yz: so far down and up
vec3 room_of(float glyph) {
    if (glyph == 14.0 || glyph == 12.0) return vec3(0.28, 0.06, 0.46); // . ,
    if (glyph == 7.0 || glyph == 2.0) return vec3(0.22, 0.46, 0.06);   // ' "
    if (glyph == 26.0 || glyph == 27.0) return vec3(0.28, 0.06, 0.24); // : ;
    return glyph >= 65.0 && glyph <= 90.0 && glyph != 89.0 || glyph == 94.0 || glyph == 13.0 ? vec3(0.08, 0.06, 0.22) : vec3(0.06, 0.0, 0.0); // small letters ~ -
}
float land_ink(LandCell cell, float glyph) {
    vec3 room = room_of(glyph);
    uint more = hash_u(cell.own ^ 0x51u);
    vec2 at = cell.at + vec2((2.0 * chance(more, 0u) - 1.0) * room.x, mix(-room.y, room.z, chance(more, 8u)));
    float is_in = step(abs(cell.at.x - 0.5), 0.5) * step(abs(cell.at.y - 0.5), 0.40) * step(abs(at.x - 0.5), 0.5) * step(abs(at.y - 0.5), 0.5);
    return cell.shown * is_in * smoothstep(0.10, 0.50, textureLod(uGlyphs, vec3(at, glyph), cell.lod).r);
}
// Round her the signs of bare ground are dim: she is what one looks at
float quiet_near_her(vec2 xy) { return mix(1.0, 0.70, her.w * smoothstep(7.0, 2.0, distance(xy, her.xy))); }
// ground: its colour in the light there. The sign carries it; the paper between is a darker colour that changes softly over the
// land and knows nothing of cells or shadows, or a shadow is a heap of dark squares.
const float LAND_PAPER = 0.24, LAND_INK = 1.6;
// In strong light it gets hardly brighter: beside a lamp or a fire the ground was one orange wash.
vec3 land_paper(vec3 ground) { return LAND_PAPER * ground / (1.0 + 3.0 * luminance(ground)); }
vec3 land_shown(vec3 ground, vec3 paper, LandCell cell, float ink) { return mix(paper, ground * LAND_INK * mix(0.93, 1.07, chance(cell.own, 8u)), ink); }
