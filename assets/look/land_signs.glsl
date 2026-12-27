// The ground is made of upright characters, one to a cell, on paper of one colour. A cell belongs to a place of the land
// and has about the same size in the picture wherever it lies: from afar it covers more metres, and seen flat it is
// longer. Signs that lay in the land, turned any way, were squeezed to blots by a low camera.
const float LAND_WIDE = 9.0, LAND_TALL = 1.6; // of a cell: pixels in a picture 1080 high; its height against that
struct LandCell {
    vec2 aside; // from here to its middle, metres: whoever asks for the ground asks there, so that it has one colour
    vec2 at;    // in the glyph, right and down; outside of 0..1 there is none
    uint own;   // a number of the cell
    float lod;  // of the glyph
};
// The next larger size of a few. PERF and calm: were it smooth, the net would bend and crawl as she walks
float stepped(float metres) { return exp2(0.5 * ceil(2.0 * log2(metres))); }
// The rows run across the picture. A camera that turns takes them along in steps: they turn round a point far away,
// and the smallest turn would sweep all signs over the land.
const float USUAL_YAW = 1.0471976, YAW_STEP = 0.2617994; // YAW_RAD in orbit.c; 15 degrees
vec2 rows_ahead() {
    float yaw = USUAL_YAW + YAW_STEP * floor((atan(fwd.y, fwd.x) - USUAL_YAW) / YAW_STEP + 0.5);
    return vec2(cos(yaw), sin(yaw));
}
// slope: how fast the ground rises there, east and north
LandCell land_cell(vec3 pos, vec2 slope) {
    vec3 way = pos - eye.xyz;
    float far = length(way), wide_m = LAND_WIDE * min(screen.x, screen.y) / 1080.0 * far / screen.z;
    float steep = max((-way.z + dot(slope, way.xy)) / far, 0.08); // a metre of the land is so much higher in the picture
    vec2 ahead = rows_ahead(), across = vec2(ahead.y, -ahead.x), world = pos.xy + mod(origin.xy, 1024.0);
    vec2 cell_m = vec2(stepped(wide_m), stepped(wide_m * LAND_TALL / steep));
    float row = floor(dot(world, ahead) / cell_m.y), up_m = (row + 0.5) * cell_m.y - dot(world, ahead);
    // From here straight up or down the picture to the middle of the row: a way ahead over the land leans, and with it the signs did.
    vec3 seen_x = right.xyz - fwd.xyz * dot(way, right.xyz) / dot(way, fwd.xyz);
    float lean = dot(vec3(ahead, dot(slope, ahead)), seen_x) / dot(vec3(across, dot(slope, across)), seen_x), aside_m = -up_m * lean;
    float col = (dot(world, across) + aside_m) / cell_m.x + unit(hash_at(ivec2(int(row), 0), 77u)); // each row begins elsewhere
    uint own = hash_at(ivec2(int(floor(col)), int(row)), 78u);
    float in_y = 0.5 - 1.12 * up_m / cell_m.y + 0.24 * (chance(own, 0u) - 0.5); // no sign stands quite on its line, or it is a ruled page
    return LandCell(across * (aside_m + (floor(col) + 0.5 - col) * cell_m.x) + ahead * up_m, vec2(fract(col), mix(0.86, 0.14, in_y)),
                    own, max(log2(24.0 * far / screen.z / cell_m.x), 0.0)); // 24: texels of a glyph
}
float land_ink(LandCell cell, float glyph) {
    return step(abs(cell.at.x - 0.5), 0.5) * step(abs(cell.at.y - 0.5), 0.40) * smoothstep(0.10, 0.50, textureLod(uGlyphs, vec3(cell.at, glyph), cell.lod).r);
}
// ground: its colour in the light there. The sign carries it, and the paper has what is left.
const float LAND_PAPER = 0.20, LAND_INK = 1.7;
// In strong light it gets hardly brighter: beside a lamp or a fire the ground was one orange wash.
vec3 land_paper(vec3 ground) { return LAND_PAPER * ground / (1.0 + 3.0 * luminance(ground)); }
vec3 land_shown(vec3 ground, LandCell cell, float ink) { return mix(land_paper(ground), ground * LAND_INK * mix(0.65, 1.35, chance(cell.own, 8u)), ink); }
