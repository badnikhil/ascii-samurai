// The birds: one net of a few sheets that is bent into a sparrow, a crow or a heron (glr_fowl.c). C says how each
// holds itself (LookFowl); its form and its coat are here. Signs lie in the feathers as in the coat of the deer: each
// belongs to its place and takes its light and colour from there. So far off that no feather could be told, a bird is
// one letter: v and ^ as its wings go up and down.
const int BODY = 0, NECK = 1, HEAD = 2, LEFT_WING = 3, RIGHT_WING = 4, TAIL_FAN = 5, LEFT_LEG = 6, RIGHT_LEG = 7, LETTER = 8; // SHEETS in glr_fowl.c
const int SPARROW = 0, CROW = 1, HERON = 2; // FowlKind
// metres, from memory of the living ones
const vec3 HALF_BODY[3] = vec3[](vec3(0.046, 0.024, 0.026), vec3(0.165, 0.058, 0.063), vec3(0.210, 0.078, 0.090)); // long, wide, high
const vec2 NECK_THICK[3] = vec2[](vec2(0.020, 0.0155), vec2(0.052, 0.040), vec2(0.034, 0.017)); // at the breast, at the head
const vec4 HEAD_FORM[3] = vec4[](vec4(0.0180, 0.0165, 0.012, 0.0058), vec4(0.054, 0.042, 0.068, 0.0270), vec4(0.058, 0.024, 0.125, 0.0125)); // half its length, its radius; the bill: length, half its height
const vec3 WING_FORM[3] = vec3[](vec3(0.098, 0.056, 0.75), vec3(0.460, 0.205, 0.85), vec3(0.830, 0.330, 0.66)); // from the shoulder to the tip, breadth, how much of that is left at the hand
const float TAIL_LONG[3] = float[](0.056, 0.190, 0.130);
const vec3 LEG_FORM[3] = vec3[](vec3(0.0016, 0.022, 0.0), vec3(0.0055, 0.070, 0.0), vec3(0.0080, 0.110, 0.0)); // half as thick, its toes
const float ELBOW = 0.42;          // of the way to the tip of a wing
const float LEAST_WHOLE = 0.017;   // of the height of the picture: a smaller bird is one letter
#ifdef VERTEX
layout(location = 0) in uvec4 aCorner; // which sheet; where on it, 0..255
layout(location = 1) in vec4 aMiddle;  // FowlMark
layout(location = 2) in vec4 aAhead;
layout(location = 3) in vec4 aUp;
layout(location = 4) in vec4 aHead;
layout(location = 5) in vec4 aFaces;
layout(location = 6) in vec4 aWing;
layout(location = 7) in vec4 aFeet[2];
uniform int uPass; // 0 the picture, 1 the shadow map near her
out vec3 vPos, vNormal;       // vNormal: 0 where the sheet itself has to say it
out vec2 vPlace;              // along and across the sheet, 0..1
flat out vec2 vWide;          // metres that these two go over
flat out ivec2 vWhat;         // the sheet; the kind
flat out float vOwn, vPxPerM; // a number of its own
flat out float vGlyph;

float roundness(float u) { return pow(max(sin(3.14159265 * pow(clamp(u, 0.0, 1.0), 1.27)), 0.0), 0.70); }
float bill_at(vec4 form, float x) { // half the height of head and bill, x from the middle of the head
    float skull = form.y * sqrt(max(1.0 - x * x / (form.x * form.x), 0.0));
    float bill = x > 0.0 ? form.w * pow(max(1.0 - x / (form.x + form.z), 0.0), 0.65) : 0.0;
    return max(skull, bill);
}
void main() {
    int part = int(aCorner.x), kind = int(aMiddle.w);
    float u = float(aCorner.y) / 255.0, v = float(aCorner.z) / 255.0;
    vec3 ahead = aAhead.xyz, up = aUp.xyz, left = cross(up, ahead), middle = aMiddle.xyz, body = HALF_BODY[kind];
    float around = 6.2831853 * v;
    float per_m = screen.z / max(dot(middle - eye.xyz, fwd.xyz), 0.1);
    bool flies = aFaces.w > 0.3, is_letter = max(flies ? 2.0 * WING_FORM[kind].x : 0.0, 2.4 * body.x) * per_m < LEAST_WHOLE * screen.y;
    vPos = middle; vNormal = vec3(0.0); vPlace = vec2(u, v); vWide = vec2(1.0); vWhat = ivec2(part, kind);
    vOwn = aAhead.w; vPxPerM = per_m; vGlyph = 0.0;
    if (is_letter != (part == LETTER)) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    if (part == BODY) {
        float x = mix(-1.0, 1.0, u) * body.x, r = roundness(u), slope = (roundness(u + 0.03) - roundness(u - 0.03)) / (0.12 * body.x);
        vPos = middle + ahead * x + (up * cos(around) * body.z + left * sin(around) * body.y) * r;
        vNormal = normalize(up * cos(around) * body.y + left * sin(around) * body.z - ahead * slope * body.y * body.z);
        vWide = vec2(2.0 * body.x, 6.28 * body.y);
    } else if (part == NECK) {
        // from the breast to the head: a curve of one length, so it folds into an S when the head comes near
        vec3 from = middle + ahead * body.x * 0.62 + up * body.z * 0.30, to = aHead.xyz - aFaces.xyz * HEAD_FORM[kind].x * 0.4;
        float far = distance(from, to), handle = max(0.35 * far, 0.95 * (aHead.w - far) + 0.20 * far);
        vec3 a = from + normalize(ahead + 0.5 * up) * handle, b = to - aFaces.xyz * handle;
        float w = 1.0 - u;
        vec3 at = w * w * w * from + 3.0 * w * w * u * a + 3.0 * w * u * u * b + u * u * u * to;
        vec3 way = normalize(w * w * (a - from) + 2.0 * w * u * (b - a) + u * u * (to - b) + 1e-6 * ahead);
        vec3 over = normalize(cross(way, left)), out_ = over * cos(around) + cross(way, over) * sin(around);
        vPos = at + out_ * mix(NECK_THICK[kind].x, NECK_THICK[kind].y, pow(u, 0.7));
        vNormal = out_;
        vWide = vec2(max(aHead.w, far), 6.28 * NECK_THICK[kind].y);
    } else if (part == HEAD) {
        vec4 form = HEAD_FORM[kind];
        vec3 side = normalize(cross(vec3(0.0, 0.0, 1.0), aFaces.xyz) + 1e-5 * left), over = cross(aFaces.xyz, side);
        float x = mix(-form.x, form.x + form.z, u), r = bill_at(form, x), slope = (bill_at(form, x + 0.08 * form.x) - bill_at(form, x - 0.08 * form.x)) / (0.16 * form.x);
        vec3 out_ = over * cos(around) + side * sin(around);
        vPos = aHead.xyz + aFaces.xyz * x + (over * cos(around) + side * sin(around) * (x > form.x ? 0.7 : 0.92)) * r;
        vNormal = normalize(out_ - aFaces.xyz * clamp(slope, -3.0, 3.0));
        vWide = vec2(2.0 * form.x + form.z, 6.28 * form.y);
    } else if (part == LEFT_WING || part == RIGHT_WING) {
        float side = part == LEFT_WING ? 1.0 : -1.0;
        vec3 form = WING_FORM[kind], shoulder = middle + ahead * body.x * 0.45 + up * body.z * 0.50 + left * side * body.y * 0.75;
        float wide = form.y * mix(1.0, form.z, u) * sqrt(max(1.0 - pow(u, 5.0) * 0.93, 0.0));
        vec3 arm = left * side * cos(aWing.x) + up * sin(aWing.x), hand = left * side * cos(aWing.y) + up * sin(aWing.y);
        float back = aWing.z + 0.12;
        hand = hand * cos(back) - ahead * sin(back);
        float front = form.y * (0.22 + 0.40 * sin(3.14159265 * min(u / 0.84, 1.0)));
        vec3 open = shoulder + arm * min(u, ELBOW) * form.x + hand * max(u - ELBOW, 0.0) * form.x + ahead * (front - v * wide)
                  + up * wide * (0.09 * sin(3.14159265 * sqrt(v)) - 0.22 * aWing.w * v * v * (0.3 + u));
        // folded it lies along the body, its tip over the tail
        float x = body.x * 0.62 - u * (1.45 * body.x + 0.42 * TAIL_LONG[kind]), lies = mix(0.22, 1.65, v * mix(1.0, 0.45, u));
        float r = max(roundness(0.5 + 0.5 * x / body.x), 0.30) * 1.13;
        vec3 folded = middle + ahead * x + (up * cos(lies) * body.z + left * side * sin(lies) * body.y) * r;
        vPos = mix(folded, open, smoothstep(0.0, 1.0, aFaces.w));
        vWide = vec2(form.x, form.y);
    } else if (part == TAIL_FAN) {
        float across = 2.0 * v - 1.0, turn = across * mix(0.07, 0.75, aUp.w), long_ = TAIL_LONG[kind] * (1.0 - 0.18 * across * across * (1.0 - aUp.w));
        vPos = middle - ahead * body.x * 0.80 + up * body.z * 0.10 + left * across * body.y * mix(0.62, 0.42, aUp.w) + (left * sin(turn) - ahead * cos(turn)) * long_ * u;
        vWide = vec2(TAIL_LONG[kind], body.y);
    } else if (part == LETTER) {
        float px = max(1.25 * (flies ? 1.6 * WING_FORM[kind].x : 2.0 * body.x) * per_m, 0.0125 * screen.y);
        vec2 off = (vec2(u, v) - 0.5) * vec2(0.62, 1.0) * px;
        vPos = middle + (right.xyz * off.x + up.xyz * 0.0 + cross(right.xyz, fwd.xyz) * off.y) / per_m;
        vNormal = vec3(0.0, 0.0, 1.0);
        vGlyph = !flies ? 66.0 : aWing.x > 0.30 ? 86.0 : aWing.x < -0.15 ? 62.0 : 94.0; // b, and v ^ ~
    } else { // a leg: down to the joint that bends back, to the foot, and a toe
        vec4 foot = aFeet[part - LEFT_LEG];
        if (foot.w <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
        float side = part == LEFT_LEG ? 1.0 : -1.0;
        vec3 hip = middle - ahead * body.x * 0.05 - up * body.z * 0.62 + left * side * body.y * 0.45, on = foot.xyz;
        vec3 level = normalize(vec3(ahead.xy, 0.0)), joint = mix(hip, on, 0.50) - level * 0.16 * distance(hip, on) * (1.0 - smoothstep(0.7, 1.0, aFaces.w));
        vec3 from = u < 0.34 ? hip : u < 0.68 ? joint : on, to = u < 0.34 ? joint : u < 0.68 ? on : on + (aFaces.w > 0.7 ? -level : level) * LEG_FORM[kind].y;
        float share = u < 0.34 ? u / 0.334 : u < 0.68 ? (u - 0.334) / 0.334 : (u - 0.667) / 0.333;
        vec3 at = mix(from, to, clamp(share, 0.0, 1.0)), way = normalize(to - from), wide = normalize(cross(way, at - eye.xyz));
        vPos = at + wide * (2.0 * v - 1.0) * max(LEG_FORM[kind].x * (u < 0.1 ? 2.2 : 1.0), 0.9 / per_m) * foot.w;
        vWide = vec2(distance(hip, on), 2.0 * LEG_FORM[kind].x);
    }
    if (uPass > 0) gl_Position = to_shadow[uPass - 1] * vec4(vPos, 1.0);
    else gl_Position = to_screen * vec4(vPos, 1.0);
}
#elif defined DEPTH_ONLY
void main() {}
#else
in vec3 vPos, vNormal;
in vec2 vPlace;
flat in vec2 vWide;
flat in ivec2 vWhat;
flat in float vOwn, vPxPerM, vGlyph;
out vec4 outColour;
const float FINER = 1.5, SIGN_TALL = 0.0120; // of a sign, of the height of the picture

float band(float at, float from, float to, float soft) { return smoothstep(from - soft, from + soft, at) * smoothstep(to + soft, to - soft, at); }
vec3 sparrow(int part, vec2 at, float own) {
    vec3 brown = linear(vec3(158, 108, 68)), dark = linear(vec3(66, 44, 32)), pale = linear(vec3(214, 200, 178)), chestnut = linear(vec3(158, 84, 48));
    float over = cos(6.2831853 * at.y);
    if (part == BODY) return mix(pale, own < 0.45 ? dark : brown, smoothstep(-0.15, 0.25, over));
    if (part == NECK) return over > 0.0 ? chestnut : pale;
    if (part == HEAD) {
        if (at.x > 0.70) return linear(vec3(52, 46, 44)); // its bill
        float eye_ = length(vec2((at.x - 0.50) * 1.3, over - 0.28));
        if (over > 0.42) return chestnut;
        if (eye_ < 0.16 || (over < -0.45 && at.x > 0.35)) return vec3(0.004); // eye and bib
        return length(vec2((at.x - 0.30) * 1.4, over + 0.05)) < 0.17 ? dark : linear(vec3(236, 230, 218)); // a dark spot on a white cheek
    }
    if (part == LEFT_WING || part == RIGHT_WING) {
        if (at.y > 0.26 && at.y < 0.36 && at.x < 0.55) return pale; // the pale bar
        return at.y < 0.30 ? chestnut : own < 0.5 ? dark : brown;
    }
    return part == TAIL_FAN ? mix(dark, brown, 0.35 * own) : linear(vec3(188, 138, 108));
}
vec3 crow(int part, vec2 at, float own) {
    vec3 black = linear(vec3(40, 40, 46)), gloss = linear(vec3(76, 78, 92)); // black feathers show the sky
    if (part == HEAD && at.x > 0.60) return linear(vec3(58, 58, 62));
    if (part == HEAD && length(vec2((at.x - 0.42) * 1.6, cos(6.2831853 * at.y) - 0.30)) < 0.07) return linear(vec3(170, 160, 150)); // the glint of its eye
    if (part >= LEFT_LEG) return linear(vec3(70, 68, 70));
    return mix(black, gloss, own * own);
}
vec3 heron(int part, vec2 at, float own) {
    vec3 grey = linear(vec3(152, 164, 182)), slate = linear(vec3(58, 66, 86)), white = linear(vec3(232, 234, 236)), black = linear(vec3(26, 28, 36));
    float over = cos(6.2831853 * at.y);
    if (part == BODY) return mix(white, grey, smoothstep(-0.55, 0.0, over)) * mix(0.85, 1.1, own);
    if (part == NECK) return over < -0.72 && own < 0.55 ? black : mix(white, grey, 0.35 * smoothstep(0.3, 0.9, over)); // rows of dark dashes down its throat
    if (part == HEAD) {
        if (at.x > 0.50) return linear(vec3(232, 164, 62)); // its bill
        if (length(vec2((at.x - 0.38) * 2.2, over - 0.18)) < 0.16) return linear(vec3(250, 210, 70));
        return over > 0.28 && over < 0.90 ? black : white; // a black stripe over the eye
    }
    if (part == LEFT_WING || part == RIGHT_WING) return mix(grey * mix(0.85, 1.1, own), slate, max(smoothstep(0.55, 0.66, at.x), smoothstep(0.56, 0.66, at.y)));
    return part == TAIL_FAN ? grey : linear(vec3(172, 146, 88));
}
vec3 coat(vec2 at, float own) {
    int part = vWhat.x;
    return vWhat.y == SPARROW ? sparrow(part, at, own) : vWhat.y == CROW ? crow(part, at, own) : heron(part, at, own);
}
// feathers run back: on a wing across it, on the body along it
float feather(uint seed) {
    const uint WINGS = FOUR(92, 15, 60, 1), DOWN = FOUR(9, 88, 91, 94), DENSE = FOUR(3, 32, 6, 10); // | / \ ! and ) x { ~ and # @ & *
    bool is_wing = vWhat.x == LEFT_WING || vWhat.x == RIGHT_WING || vWhat.x == TAIL_FAN;
    return one_of((seed & 48u) == 0u ? DENSE : is_wing ? WINGS : DOWN, seed);
}
vec3 light_of(vec3 pos, vec3 normal) { // as the deer's: never only a dark shape
    vec3 breath = mix(vec3(0.24, 0.27, 0.36), vec3(0.32, 0.33, 0.36), lit_rgb.w) * (0.45 + 0.55 * max(normal.z, 0.0));
    float key = max(dot(normal, normalize(up.xyz * 0.9 - right.xyz * 0.6 - fwd.xyz * 0.7)), 0.0);
    return stage_of(pos + normal * 0.02, normal) * (1.05 + 0.95 * key) + breath * (0.7 + 1.2 * key);
}
vec4 signs(float tall_m, vec2 dx, vec2 dy, out vec2 middle) { // rgb of the feather under the sign; its ink
    vec2 cell_m = vec2(0.54, 1.0) * tall_m, cells = max(floor(vWide / cell_m + 0.5), vec2(1.0));
    bool lies_along = vWhat.x == BODY || vWhat.x == NECK || vWhat.x == HEAD || vWhat.x >= LEFT_LEG; // the sign stands across the sheet
    vec2 q = vPlace * cells, cell = min(floor(q), cells - 1.0);
    uint seed = hash_at(ivec2(cell) + ivec2(vWhat.x * 64, int(vOwn * 4096.0)), 0xf017u);
    middle = (cell + 0.5) / cells;
    vec2 at = q - cell;
    if (lies_along) at.y = 1.0 - at.y;
    float own = unit(hash_u(seed));
    return vec4(coat(middle, own), glyph_ink(feather(seed), (at - 0.5) / vec2(1.0, 1.06) + 0.5, dx * cells, dy * cells * (lies_along ? -1.0 : 1.0), 0.62));
}
void main() {
    if (vWhat.y == HERON && vPos.z < height_at(vPos.xy) + water_at(vPos.xy).x) discard; // its feet are in the water
    vec2 dx = dFdx(vPlace), dy = dFdy(vPlace);
    vec3 sheet = cross(dFdx(vPos), dFdy(vPos)), to_eye = normalize(eye.xyz - vPos);
    vec3 normal = dot(vNormal, vNormal) > 0.1 ? normalize(vNormal) : normalize(sheet + 1e-12);
    if (dot(normal, to_eye) < 0.0) normal = -normal;
    vec3 light = light_of(vPos, normal);
    if (vWhat.x == LETTER) {
        float ink = ink_at(vGlyph, vec2(vPlace.x, 1.0 - vPlace.y));
        if (ink < 0.4) discard;
        outColour = vec4((vWhat.y == HERON ? linear(vec3(168, 178, 194)) : vWhat.y == CROW ? linear(vec3(46, 48, 58)) : linear(vec3(150, 112, 78))) * light * world_left(), 1.0);
        return;
    }
    bool is_wing = vWhat.x == LEFT_WING || vWhat.x == RIGHT_WING;
    if (is_wing && vWhat.y != SPARROW) { // the feathers of the hand stand apart like fingers
        float gap = 0.30 * smoothstep(0.70, 1.0, vPlace.x);
        if (abs(fract(vPlace.y * 5.0) - 0.5) > 0.5 - gap && vPlace.x > 0.72) discard;
    }
    // so many signs that one can read them, in steps of FINER that go over into each other
    float finer = vWhat.x == HEAD ? 0.62 : vWhat.x >= LEFT_LEG ? 0.5 : 1.0;
    float level = log(vPxPerM / (SIGN_TALL * screen.y * finer)) / log(FINER), whole = floor(level), next = smoothstep(0.35, 0.65, level - whole);
    vec2 middle, other;
    vec4 sign_ = signs(pow(FINER, -whole), dx, dy, middle), small = signs(pow(FINER, -whole - 1.0), dx, dy, other);
    vec3 feathers = mix(coat(vPlace, 0.5), vec3(luminance(coat(vPlace, 0.5))), 0.2);
    float stands_out = vWhat.y == CROW ? 3.4 : 1.55; // or a black bird would show no letter at all
    vec3 seen = mix(feathers * 0.34, sign_.rgb * stands_out, sign_.a), seen_small = mix(feathers * 0.34, small.rgb * stands_out, small.a);
    seen = mix(seen, seen_small, next) * light;
    float facing = clamp(dot(normal, to_eye), 0.0, 1.0);
    if (dot(vNormal, vNormal) > 0.1) seen *= mix(0.55, 1.0, smoothstep(0.05, 0.50, facing)); // round
    else seen *= 1.0 + 0.7 * sun_behind(vPos) * (vWhat.y == CROW ? 0.3 : 1.0); // the sun comes through a wing
    seen *= min(1.0, 0.62 / max(luminance(seen), 1e-3)); // white feathers in the sun, not a lamp
    outColour = vec4(seen * world_left(), 1.0);
}
#endif
