// The ground is made of upright characters, one to a cell, on paper of one colour. A cell belongs to a place of the land
// and has about the same size in the picture wherever it lies: from afar it covers more metres, and seen flat it is
// longer. Signs that lay in the land, turned any way, were squeezed to blots by a low camera.
const float LAND_WIDE = 8.0, LAND_TALL = 1.6; // of a cell: pixels in a picture 1080 high; its height against that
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
// slope: how fast the ground rises there, east and north; heading: of the rows, in steps
LandCell cell_in_rows(vec3 pos, vec2 slope, float heading) {
    vec3 way = pos - eye.xyz;
    float far = length(way), wide_m = LAND_WIDE * min(screen.x, screen.y) / 1080.0 * far / screen.z, yaw = USUAL_YAW + YAW_STEP * heading;
    float steep = max((-way.z + dot(slope, way.xy)) / far, 0.08); // a metre of the land is so much higher in the picture
    vec2 ahead = vec2(cos(yaw), sin(yaw)), across = vec2(ahead.y, -ahead.x), world = pos.xy + mod(origin.xy, 1024.0);
    vec2 cell_m = vec2(stepped(wide_m), stepped(wide_m * LAND_TALL / steep));
    float row = floor(dot(world, ahead) / cell_m.y), up_m = (row + 0.5) * cell_m.y - dot(world, ahead);
    // From here straight up or down the picture to the middle of the row: a way ahead over the land leans, and with it the signs did.
    vec3 seen_x = right.xyz - fwd.xyz * dot(way, right.xyz) / dot(way, fwd.xyz), seen_y = up.xyz - fwd.xyz * dot(way, up.xyz) / dot(way, fwd.xyz);
    float lean = dot(vec3(ahead, dot(slope, ahead)), seen_x) / dot(vec3(across, dot(slope, across)), seen_x), aside_m = -up_m * lean;
    float col = (dot(world, across) + aside_m) / cell_m.x + unit(hash_at(ivec2(int(row), int(heading)), 77u)); // each row begins elsewhere
    uint own = hash_at(ivec2(int(floor(col)), int(row)), 78u + uint(heading));
    vec2 aside = across * (aside_m + (floor(col) + 0.5 - col) * cell_m.x) + ahead * up_m;
    float under_m = dot(vec3(aside, dot(slope, aside)), seen_y); // the middle is so much higher in the picture
    float in_y = 0.5 - 1.12 * under_m / (cell_m.y * steep) + 0.24 * (chance(own, 0u) - 0.5); // no sign stands quite on its line, or it is a ruled page
    return LandCell(aside, vec2(fract(col), mix(0.86, 0.14, in_y)), own, max(log2(24.0 * far / screen.z / cell_m.x), 0.0), 1.0); // 24: texels of a glyph
}
// When in a step the place turns over, 0..1. It rises everywhere: where it lay flat many signs were gone at once, and a
// camera that stands between two headings saw bare soil
float turns_over(vec2 xy) {
    vec2 at = (xy + mod(origin.xy, 1024.0)) * 1.3;
    return fract(at.x * 0.50 + at.y * 0.35 + 0.3 * sin(at.x * 0.6 + 0.8 * sin(at.y * 0.5)) + 0.2 * sin(at.y * 0.8 + 0.7 * sin(at.x * 0.7)));
}
LandCell land_cell(vec3 pos, vec2 slope) {
    // 0.002: the camera that never turns has one net. Counted round the circle, or one heading would have two
    float turned_ = mod((atan(fwd.y, fwd.x) - USUAL_YAW) / YAW_STEP + 0.002, HEADINGS), before = floor(turned_), part = max(turned_ - before - 0.002, 0.0);
    LandCell cell = cell_in_rows(pos, slope, before);
    float left = turns_over(pos.xy + cell.aside) - part;
    if (left < 0.0) { // asked in the middle of a sign, so none is cut in two
        cell = cell_in_rows(pos, slope, mod(before + 1.0, HEADINGS));
        left = part - turns_over(pos.xy + cell.aside);
    }
    cell.shown = part == 0.0 ? 1.0 : smoothstep(0.0, FADES, left);
    return cell;
}
float land_ink(LandCell cell, float glyph) {
    return cell.shown * step(abs(cell.at.x - 0.5), 0.5) * step(abs(cell.at.y - 0.5), 0.40) * smoothstep(0.10, 0.50, textureLod(uGlyphs, vec3(cell.at, glyph), cell.lod).r);
}
// ground: its colour in the light there. The sign carries it, and the paper has what is left.
const float LAND_PAPER = 0.24, LAND_INK = 1.6;
// In strong light it gets hardly brighter: beside a lamp or a fire the ground was one orange wash.
vec3 land_paper(vec3 ground) { return LAND_PAPER * ground / (1.0 + 3.0 * luminance(ground)); }
vec3 land_shown(vec3 ground, LandCell cell, float ink) { return mix(land_paper(ground), ground * LAND_INK * mix(0.85, 1.15, chance(cell.own, 8u)), ink); }
