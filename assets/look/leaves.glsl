// Fallen and falling leaves (leaves.h): each is one letter that lies in the leaf and turns with it. Thin as it is,
// light goes through: with the sun behind it a leaf shines in its own colour.
uniform int uPass; // 0 the picture, 1 + n shadow map n
const float GRAINED = -1.0; // before the lens a letter is so large that it is made of small ones itself
#ifdef VERTEX
layout(location = 0) in vec3 aAt;     // its middle, in the world
layout(location = 1) in vec4 aAlong;  // from its stalk to its tip; which half is left
layout(location = 2) in vec4 aNormal; // out of its face; its length, 1: 127 mm
layout(location = 3) in vec4 aLook;   // the root of its colour; its sign
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
flat out float vHalf;
flat out float vBold; // how much thicker its letter is drawn: a petal is one bold sign; or GRAINED
uniform float uFlock; // so many petals are drawn for each one that flies; the last one may be small
const vec3 FLOCK_M = vec3(2.6, 2.6, 1.8);
const float STIRRED_WIDE = 0.13; // of FLOCK_M
const float RAFT_M = 0.42; // petals that float lie so far round the one that is reckoned
const float LEAST_TALL = 0.0102; // of the height of the picture: smaller letters are dust

void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vec3 pos = aAt - origin.xyz, along = normalize(aAlong.xyz), normal = normalize(aNormal.xyz);
    bool is_petal = aLook.b > aLook.g; // of all leaves only they are pink
    float kept = round(aAlong.w * 127.0), side = kept < -11.0 ? -1.0 : kept > 31.0 ? 1.0 : 0.0; // as leaves.h packs it
    float flies = kept - side * float(LEAF_HALF);
    bool to_lens = int(flies) == LEAF_TO_LENS;
    float floats = to_lens ? 0.0 : max(flies - float(LEAF_FREE), 0.0) / float(LEAF_AFLOAT - LEAF_FREE), free = floats > 0.0 ? 0.0 : clamp(flies / float(LEAF_STIRRED), 0.0, 1.0);
    float follows = 1.0;
    int nth = gl_InstanceID % int(ceil(uFlock));
    if (nth > 0) { // others that fly with it: each somewhere round it, tumbling its own way; they are gone before it lands
        uvec4 look = uvec4(aLook * 255.0 + 0.5); // the colour is as good as a name: its place in the list changes
        uint own = hash_u(hash_u(look.r | look.g << 8 | look.b << 16 | look.a << 24) + uint(nth)), more = hash_u(own);
        follows = is_petal && !to_lens ? max(smoothstep(0.4, 1.0, free), floats) * min(uFlock - float(nth), 1.0) : 0.0;
        // those that she or a whirl has stirred up stay close together, or nobody would see the way the air goes
        float wide = mix(STIRRED_WIDE, 1.0, clamp((flies - float(LEAF_STIRRED)) / float(LEAF_FREE - LEAF_STIRRED), 0.0, 1.0));
        float drifts = screen.w * mix(0.5, 1.1, chance(own, 0u)) + 6.28 * chance(own, 8u);
        if (floats > 0.0) pos.xy += RAFT_M * sqrt(chance(own, 16u)) * vec2(cos(6.28 * chance(own, 24u)), sin(6.28 * chance(own, 24u)));
        else pos += wide * FLOCK_M * (vec3(chance(own, 16u), chance(own, 24u), chance(more, 0u)) - vec3(0.5, 0.5, 0.2)) + 0.12 * vec3(sin(drifts), cos(1.3 * drifts), 0.4 * sin(2.0 * drifts));
        float turn = 6.28 * chance(more, 8u), roll = screen.w * mix(4.0, 9.0, chance(more, 16u)) + 6.28 * chance(more, 24u);
        mat2 round_ = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
        along.xy = round_ * along.xy;
        normal.xy = round_ * normal.xy;
        if (floats == 0.0) normal = normal * cos(roll) + cross(along, normal) * sin(roll);
    }
    gl_Position = to_screen * vec4(pos, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vGlyph = 0.0; vHalf = 0.0; vBold = to_lens ? GRAINED : is_petal ? mix(0.20, 0.08, floats) : 0.0;
    // when time is short fewer lie there; those that go shrink first
    float left = 1.0 - 8.0 * max(unit(hash_u(floatBitsToUint(aAt.x) ^ floatBitsToUint(aAt.y))) - mix(0.42, 1.13, quality[QUALITY_SMALL]), 0.0);
    if (aAlong.w > 0.0) left = 1.0;
    left *= follows;
    if (left <= 0.0 || any(greaterThan(abs(gl_Position.xy), vec2(1.04 * gl_Position.w)))) { // most of them: no light for these
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    if (uPass > 0) { // its shadow: the letter itself, in the plane of the leaf, only of those that fly
        float tall_m = aNormal.w * 0.127 * 2.2;
        vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
        vGlyph = floor(aLook.w * 255.0 + 0.5);
        gl_Position = to_shadow[uPass - 1] * vec4(pos + (cross(along, normal) * corner.x * 0.25 + along * corner.y * 0.5) * tall_m, 1.0);
        return;
    }
    vec3 way = pos - eye.xyz, across = cross(along, normal);
    float off_m = length(way), px = off_m / screen.z;
    // the letter fills half of its cell. One right before the lens would hide the picture
    vHalf = side;
    // in the air it takes the whole sun, on the ground it lies among others and blades: so one sees which fly
    float tall = max(aNormal.w * 0.127 * 2.0, LEAST_TALL * screen.y * px) * mix(1.0, 1.2, free) * left * smoothstep(0.0, 0.14, aNormal.w); // a leaf that is left out shrinks
    if (is_petal) tall *= mix(1.7, 1.0, free); // on the ground a few lie together
    tall *= 1.0 + 0.5 * floats;
    if (!to_lens) tall *= smoothstep(0.28, 0.45, off_m / max(length(her.xyz - eye.xyz), 1.0));
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    vGlyph = nth == 0 ? floor(aLook.w * 255.0 + 0.5) : float(int[](10, 67, 6, 86, 5, 16, 32, 24)[gl_InstanceID & 7]); // * c & v % 0 @ 8

    vec3 to_eye = -way / off_m;
    if (dot(normal, to_eye) < 0.0) normal = -normal; // the side one sees
    float sun = dot(normal, to_light.xyz);
    vec3 facing = sun < 0.0 ? -normal : normal;
    vec3 colour = aLook.rgb * aLook.rgb;
    float flares = 0.0;
    vec3 light = vec3(0.0), at = pos + vec3(0.0, 0.0, 0.04), out_ = normalize(facing + vec3(0.0, 0.0, 0.6));
    if (gl_VertexID > 1) { // PERF: only the last corner of each of the two triangles gives its colour
        float open, day = lit_rgb.w * lit_rgb.w; // in the dusk it goes before the sky does
        vec3 hour = stage_unlit(at, out_, open);
        // by moonlight it is as dark as the grass it lies on, and has hardly a colour; a lamp gives it back
        hour = mix(vec3(luminance(hour)) * vec3(0.20, 0.23, 0.30), hour, day) * mix(0.65, 1.0, to_light.w); // nor does it shine in the dusk
        colour = mix(mix(vec3(luminance(colour)), colour, 0.35), colour, day);
        light = hour;
        // in the air one sees them by night too; those that lie show the shadows on the ground
        if (is_petal) light = mix(hour, among_petals(hour), max(max(free, 0.35), floats)) * mix(1.0 + 3.0 * free, 1.0, day);
        // a petal in the air flares as it crosses the light of a lamp
        vec3 lamps = (is_petal && free > 0.0 ? mix(lamp_light(at, out_), 2.5 * lamp_through(at), free) : lamp_light(at, out_)) + fly_lit(at);
        lamps *= mix(0.35, 1.0, open);
        flares = free * smoothstep(0.1, 0.8, luminance(lamps));
        colour = mix(colour, aLook.rgb * aLook.rgb, clamp(4.0 * luminance(lamps), 0.0, 1.0));
        light += lamps;
    }
    // through the leaf comes its own colour twice, warmer; off its face a little of the light itself
    float through = is_petal ? 0.0 : sun < 0.0 ? to_light.w * lit_rgb.w : 0.0;
    colour = mix(colour, colour * colour * vec3(1.5, 1.25, 0.7) + 0.35 * colour, through);
    float gleam = sun > 0.0 ? pow(max(dot(reflect(-to_light.xyz, normal), to_eye), 0.0), 12.0) * to_light.w * lit_rgb.w : 0.0;
    vColour = light * (colour * 1.15 + 0.22 * gleam) + 0.10 * colour * shade_rgb.rgb;
    float in_sun = smoothstep(0.3, 0.9, luminance(light) / max(luminance(lit_rgb.rgb), 1e-3)) * to_light.w * lit_rgb.w;
    vColour *= mix(is_petal ? mix(0.55, 1.10, in_sun) : 0.72, mix(0.90, 1.40, in_sun), free); // brighter in the air only where the sun strikes it
    if (is_petal) vColour *= 1.0 + 0.9 * free * sun_behind(pos); // it comes through them
    // she stays the brightest, and a leaf is no ember: from here on the glow takes red and gold for a flame
    vec2 most = is_petal ? mix(vec2(0.70, 0.27), vec2(0.85, mix(0.50, 0.95, flares)), free) : vec2(0.50, 0.27); // by day, and when the lamps are lit
    vColour *= min(1.0, mix(most.x, most.y, smoothstep(0.0, 0.10, shade_rgb.w)) / max(luminance(vColour), 1e-3));
    if (floats > 0.0) vColour *= mix(1.0, mix(0.30, 1.15, unit(hash_u(floatBitsToUint(aLook.r + aLook.g) + uint(nth) * 7919u))), floats); // or a raft would be one pale plate

    if (to_lens) vColour = mix(0.55, 1.15, abs(dot(normal, normalize(pos - eye.xyz)))) * aLook.rgb * aLook.rgb; // it takes the light of all the lamps

    pos += (across * corner.x * 0.25 + along * corner.y * 0.5) * tall;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= nearer_z(0.03, gl_Position.w); // half of a letter that lies would be in the ground
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
flat in float vHalf;
flat in float vBold;
out vec4 outColour;
void main() {
    if (uPass > 0) {
        if (textureLod(uGlyphs, vec3(vAt, vGlyph), 2.0).r < 0.10) discard; // the leaf round its letter
        outColour = vec4(1.0);
        return;
    }
    // the body of the leaf: a dark seam round the letter parts it from what is under it
    float raw = texture(uGlyphs, vec3(vAt, vGlyph), 0.6).r, bold = max(vBold, 0.0), sharp = clamp(fwidth(raw) * 0.7, 0.08, 0.5);
    float ink = smoothstep(0.36 - bold - sharp, 0.36 - bold + sharp, raw), dark = smoothstep(0.01, 0.12, raw) * 0.8;
    float cover = max(ink, dark);
    if (cover < 0.05 || vHalf * (vAt.x - 0.5) < 0.0) discard;
    vec3 colour = vColour;
    if (vBold == GRAINED) {
        vec2 grid = vAt * vec2(40.0, 48.0);
        grid.y += 0.5 * float(int(floor(grid.x)) & 1); // no rows: they look like a printed plate
        float own = float(int[](6, 24, 32, 10)[hash_at(ivec2(floor(grid)), 31u) & 3u]); // & 8 @ *
        float strong = mix(0.75, 1.25, unit(hash_at(ivec2(floor(grid)), 47u)));
        colour *= mix(vec3(1.0, 0.45, 0.62), vec3(1.0, 1.0, 1.02), smoothstep(0.95, 0.35, vAt.y)); // a petal is deeper pink at its stalk
        colour *= mix(0.16, 1.5 * strong, smoothstep(0.2, 0.5, textureLod(uGlyphs, vec3(0.12 + 0.76 * fract(grid), own), 0.0).r));
    }
    outColour = vec4(colour * (0.12 + 0.88 * ink / cover) * world_left(), cover);
}
#endif
