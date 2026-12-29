// The sky. By steps (glr_sky.c): the clear air as a small picture; air and clouds, coarse; the whole of it with sun and
// moon; stars; the letters of the clouds; a shooting star. All of it is letters: those of the air stand still on the screen.
uniform int uStep;
const int STEP_AIR = 0, STEP_CLOUDS = 1, STEP_WHOLE = 2, STEP_STARS = 3, STEP_LETTERS = 4, STEP_METEOR = 5, STEP_PLAIN = 6, STEP_MIRROR = 7;
uniform sampler2D uGlow;      // what the step before has made (the unit is that of the glow, which comes later)
uniform vec4 uMoon;           // the way to it; w: 0..1 how much of it is seen
uniform vec3 uLevels;         // how bright a clear sky is by the sun, by the moon; the magnitude of the faintest star
uniform vec4 uCloudsAt;       // where the origin is on their map; how high they hang; after so many metres all comes again
uniform vec2 uCloudsGo;       // m/s
uniform vec4 uDeck;           // how far the clouds are one closed layer, 0..1; where on its map we are, metres; how much the lamps light it from below
uniform vec3 uEast, uNorth, uUpward; // the turn of the stars
uniform float uAgain;         // over 0: the stars once more, turned so many rad round the pole of our galaxy: those that only a lens sees
uniform vec4 uMeteorFrom, uMeteorTo, uNet;
const float PI = 3.14159265;
const float MOON_RAD = 0.0140;  // three times the real one: letters of 8 pixels need the room to show its phase
const float SUN_RAD = 0.0075;   // 1.6 times

// ---- the clear air: light scattered once in a round shell of air, and a share of it once more from all sides ----
const float EARTH_M = 6.36e6, AIR_M = 8.0e4;
const vec3 RAYLEIGH = vec3(5.8, 13.6, 33.1) * 1e-6, OZONE = vec3(0.65, 1.88, 0.085) * 1.5e-6;
const float MIE = 5.0e-6;
vec3 thickness_at(float up_m) { // of molecules, dust and ozone
    return vec3(exp(-up_m / 8000.0), exp(-up_m / 1200.0), max(1.0 - abs(up_m - 25000.0) / 15000.0, 0.0));
}
vec3 lost(vec3 sum) { return exp(-(RAYLEIGH * sum.x + MIE * 1.1 * sum.y + OZONE * sum.z)); }
float way_out(vec3 at, vec3 way) { // of the air
    float b = dot(at, way);
    return -b + sqrt(max(b * b - dot(at, at) + (EARTH_M + AIR_M) * (EARTH_M + AIR_M), 0.0));
}
// what comes of a light far away to this place; the earth in between takes it, softly
vec3 arrives(vec3 at, vec3 light) {
    float along = dot(at, light), low = sqrt(max(dot(at, at) - along * along, 0.0)) - EARTH_M;
    float free = along > 0.0 ? 1.0 : smoothstep(-4000.0, 7000.0, low);
    if (free <= 0.0) return vec3(0.0);
    float far = way_out(at, light), from = 0.0;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        float share = (float(i) + 1.0) / 8.0, to = far * share * share;
        sum += thickness_at(max(length(at + light * 0.5 * (from + to)) - EARTH_M, 0.0)) * (to - from);
        from = to;
    }
    return free * lost(sum);
}
#ifndef VERTEX
vec3 scattered(vec3 way, vec3 light) {
    vec3 eye_ = vec3(0.0, 0.0, EARTH_M + 200.0), seen = vec3(0.0), sum = vec3(0.0);
    float far = way_out(eye_, way), from = 0.0, c = dot(way, light);
    float g = 0.78, by_air = 0.0597 * (1.0 + c * c), by_dust = 0.0796 * (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * c, 1.5);
    for (int i = 0; i < 16; i++) {
        float share = (float(i) + 1.0) / 16.0, to = far * share * share, step_ = to - from;
        vec3 at = eye_ + way * 0.5 * (from + to), here = thickness_at(length(at) - EARTH_M);
        sum += here * step_ * 0.5;
        vec3 light_ = arrives(at, light);
        seen += lost(sum) * light_ * step_ * (RAYLEIGH * here.x * (by_air + 0.070) + MIE * here.y * (by_dust + 0.03));
        sum += here * step_ * 0.5;
        from = to;
    }
    return seen;
}
#endif
// where in the small picture: along: 0..1 from the light round to its other side
vec2 in_air(vec3 way, vec3 light, float half_) {
    vec2 a = normalize(way.xy + 1e-6), b = normalize(light.xy + 1e-6);
    float round_ = acos(clamp(dot(a, b), -1.0, 1.0)) / PI, up = sqrt(asin(clamp(way.z, 0.0, 1.0)) / (0.5 * PI));
    return vec2((clamp(round_, 0.5 / 64.0, 1.0 - 0.5 / 64.0) + half_) * 0.5, clamp(up, 0.5 / 64.0, 1.0 - 0.5 / 64.0));
}
vec3 air_from(vec3 way, vec3 light, float half_) { return textureLod(uGlow, in_air(way, light, half_), 0.0).rgb; }
// The eye sets itself to the mean of the sky. (looked at in eight places)
float mean_of(vec3 light, float half_) {
    float sum = 0.0;
    vec2 to = normalize(light.xy + 1e-6), side = vec2(-to.y, to.x);
    for (int i = 0; i < 8; i++) {
        float a = PI * (float(i & 3) + 0.5) / 4.0, up = i < 4 ? 0.12 : 0.65;
        sum += luminance(air_from(vec3((to * cos(a) + side * sin(a)) * sqrt(1.0 - up * up), up), light, half_));
    }
    return max(sum / 8.0, 1e-9);
}

vec3 star_way(vec3 star) { return vec3(dot(uEast, star), dot(uNorth, star), dot(uUpward, star)); }
// how far the clouds are one closed layer that way
float closed_at(vec3 way) { return uDeck.x * (1.0 - parted(eye.xy + way.xy * (uCloudsAt.z - eye.z) / max(way.z, 0.012))); }
float unit_xy(int a, int b, uint salt) { return unit(hash_at(ivec2(a, b), salt)); }

// The closed layer that rain and snow fall from: 0..1, dark rolls to light ones. Soft at every size: broad bands bent
// by broader ones, and only there where it is near a little more.
float even(vec2 at, float cell_m) { return textureLod(uGrain, at / (64.0 * cell_m), 0.0).g; } // GRAIN_FINE in look_grain.h
float deck_at(vec3 way) {
    vec2 at = way.xy / (max(way.z, 0.0) + 0.08) * 600.0 + uDeck.yz;
    at += (vec2(even(at, 1700.0), even(at + 9000.0, 1500.0)) - 0.5) * 1500.0;
    vec2 rolls = vec2(0.42 * at.x + 0.20 * at.y, at.y - 0.45 * at.x);
    return 0.42 * even(at + 5000.0, 1300.0) + 0.40 * even(rolls, 430.0) + 0.18 * mix(0.5, even(at, 170.0), smoothstep(0.04, 0.22, way.z));
}

#ifdef VERTEX
layout(location = 0) in vec4 aStar;  // its way; magnitude
layout(location = 1) in vec4 aLook;  // colour, sign
out vec3 vWay;
flat out vec3 vGain, vSunOnClouds; // of the light of sun, moon and night air
out vec2 vAt;
flat out vec4 vInk;
flat out vec3 vPick; // two neighbours of a row of signs, and how much of the second
const vec2 INK_FROM = vec2(0.0, 0.18), INK_TO = vec2(1.0, 0.83); // of a cell, right and up
const vec2 CORNER[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));

vec3 on_screen(vec3 way) { // pixels from the middle; z: over 0 before the camera
    float deep = dot(way, fwd.xyz);
    return vec3(dot(way, right.xyz), dot(way, up.xyz), 0.0) / max(deep, 0.01) * screen.z + vec3(0.0, 0.0, deep);
}
// how much of a cloud is before this place of the picture
vec4 coarse_at_px(vec2 px) { return textureLod(uGlow, px / screen.xy + 0.5, 0.0); }
void letter(vec3 at_px, vec2 size_px, vec2 along, vec3 pick, vec3 ink) {
    vec2 corner = CORNER[gl_VertexID];
    if (uStep == STEP_LETTERS) corner = mix(INK_FROM, INK_TO, corner); // PERF: no signs of theirs has ink beyond
    vec2 off = (corner - 0.5) * size_px;
    vec2 px = at_px.xy + along * off.x + vec2(-along.y, along.x) * off.y;
    bool is_seen = at_px.z > 0.1 && max(ink.r, max(ink.g, ink.b)) > 0.002 && all(lessThan(abs(at_px.xy), 0.5 * screen.xy + 30.0));
    vAt = vec2(corner.x, 1.0 - corner.y);
    vInk = vec4(ink * world_left(), 0.0);
    vPick = pick;
    gl_Position = is_seen ? vec4(px / (0.5 * screen.xy), 0.999999, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
// Its air dims it and makes it twinkle, more so lower down (stars.c has the sources).
void star() {
    const vec3 POLE = vec3(-0.8676661, -0.1980764, 0.4559838);
    vec3 way = star_way(mix(dot(POLE, aStar.xyz) * POLE, aStar.xyz, cos(uAgain)) + cross(POLE, aStar.xyz) * sin(uAgain));
    float s = max(way.z, 0.0), mass = 1.0 / (s + 0.025 * exp(-11.0 * s));
    float beats = screen.w * 4.0 + chance(uint(gl_InstanceID) * 2654435761u, 8u) * 64.0, beat = floor(beats);
    float swing = mix(unit_xy(gl_InstanceID, int(beat), 5u), unit_xy(gl_InstanceID, int(beat) + 1, 5u), smoothstep(0.0, 1.0, beats - beat));
    float magnitude = aStar.w + 0.13 * (mass - 1.0) + (uAgain > 0.0 ? 0.6 : -0.5) + min(0.04 * mass * mass, 0.5) * (2.0 * swing - 1.0);
    // the dust of the Milky Way is made of stars too faint to be seen one by one: shown a little brighter than they are
    if (aLook.r < 180.0 && aLook.b < 220.0) magnitude -= 1.4;
    float above = max(uLevels.z - magnitude, 0.0);
    vec3 px = on_screen(way);
    float shown = above / (above + 2.2) * smoothstep(0.03, 0.18, way.z); // the haze over the land puts them out
    float open = 1.0 - coarse_at_px(px.xy).a;
    shown *= open * open * step(MOON_RAD, distance(way, uMoon.xyz));
    float shows = aStar.w + (uAgain > 0.0 ? 2.0 : 0.0); // the second ones are never the great ones
    float big = shows < 0.5 ? 1.6 : shows < 1.5 ? 1.3 : shows < 3.0 ? 1.0 : max(1.35 - 0.17 * shows, 0.42) * mix(0.8, 1.25, chance(hash_u(uint(gl_InstanceID)), 0u));
    float bright = shows < 1.5 ? 3.2 : shows < 3.0 ? 3.0 : 4.0;
    vec3 tint = aLook.rgb / 255.0;
    letter(px, vec2(12.0, 24.0) * big * screen.y / 1080.0, vec2(1.0, 0.0), vec3(shows < 3.0 ? aLook.aa : vec2(14.0), 0.0), tint * tint * shown * bright);
}
// The letters of a cloud: each is born somewhere in the sky, goes with the cloud for some seconds and dies away, every
// one at a time of its own. So they stay on the cloud, upright and of one size, and none ever jumps.
const float LIVES_S = 10.0;
void cloud_letter() {
    int cols = int(uNet.z), col = gl_InstanceID % cols, row = gl_InstanceID / cols;
    vec2 cell = uNet.xy / screen.z;
    int j = int(floor((asin(fwd.z) - 0.5 * screen.y / screen.z) / cell.y)) + row - 2;
    float up_ = (float(j) + 0.5) * cell.y, wide = cell.x / max(cos(up_), 0.05);
    int i = int(floor(atan(fwd.y, fwd.x) / wide)) + col - cols / 2;
    float lives = screen.w / LIVES_S + unit_xy(i, j, 11u), life = floor(lives), age = lives - life;
    uint own = hash_at(ivec2(i, j), 17u + uint(int(life)));
    float turn = (float(i) + 0.5 + 0.35 * (chance(own, 0u) - 0.5)) * wide;
    // no row and no column shows: the net itself is bent, by some letters this way and that
    vec2 bend = vec2(turn, up_) / (64.0 * 7.0 * cell.y);
    turn += 4.0 * (textureLod(uGrain, bend, 0.0).g - 0.5) * wide;
    up_ += (3.4 * (textureLod(uGrain, bend + 0.37, 0.0).g - 0.5) + 0.35 * (chance(own, 8u) - 0.5)) * cell.y;
    if (up_ < 0.012) { letter(vec3(0.0), vec2(0.0), vec2(1.0, 0.0), vec3(0.0), vec3(0.0)); return; }
    vec3 at = vec3(cos(turn) / tan(up_), sin(turn) / tan(up_), 1.0) * uCloudsAt.z;
    at.xy += uCloudsGo * (age - 0.5) * LIVES_S;
    vec3 px = on_screen(normalize(at));
    vec4 here = coarse_at_px(px.xy);
    float fades = smoothstep(0.0, 0.18, age) * smoothstep(1.0, 0.82, age);
    // They draw the cloud: bold and close where it is thick and lit, thin and few in its shade, none in its last haze.
    // At its edge they lie along it. Far off they are small and few, and the bank itself carries the cloud.
    vec2 off = vec2(0.012 * screen.y, 0.0);
    vec2 thins = vec2(coarse_at_px(px.xy + off).a - coarse_at_px(px.xy - off).a, coarse_at_px(px.xy + off.yx).a - coarse_at_px(px.xy - off.yx).a);
    vec2 edge = vec2(-thins.y, thins.x) / max(length(thins), 1e-3);
    edge *= edge.x < 0.0 ? -1.0 : 1.0;
    float lies = atan(edge.y, max(edge.x, 0.05)) * smoothstep(0.0, 0.5, edge.x) * smoothstep(0.15, 0.6, length(thins));
    float light = luminance(here.rgb) / max(2.6 * uLevels.x + 2.2 * uLevels.y, 0.004), body = smoothstep(0.20, 0.75, here.a);
    float close_ = smoothstep(0.015, 0.17, up_), many = body * mix(0.62, 1.30, smoothstep(0.10, 0.40, light)) * (0.35 + 0.65 * close_);
    float closed = closed_at(normalize(at)), rim = 4.0 * closed * (1.0 - closed);
    many *= max(1.0 - closed, rim); // an even grey has none: strewn over it they were noise
    float dense = smoothstep(0.0, 0.12, many - chance(own, 24u)) * smoothstep(0.08, 0.35, here.a) * close_;
    letter(px, uNet.xy * mix(0.62, 1.12, body * smoothstep(0.05, 0.45, light)) * mix(0.6, 1.0, close_), vec2(cos(lies), sin(lies)), ramp_pick(0, 0.05 + 0.55 * light + 0.45 * body * light, 1.6 * chance(own, 16u) - 0.8), here.rgb * dense * fades * 1.15);
}
void meteor() {
    float back = float(gl_InstanceID) / 22.0, along = uMeteorFrom.w - back * uMeteorTo.w;
    vec3 from = on_screen(uMeteorFrom.xyz), to = on_screen(uMeteorTo.xyz), at = on_screen(normalize(mix(uMeteorFrom.xyz, uMeteorTo.xyz, along)));
    float shown = along > 0.0 && along < 1.0 && min(from.z, to.z) > 0.1 ? clamp((uLevels.z - 1.0) / 3.0, 0.0, 1.0) : 0.0;
    shown *= (1.0 - back) * (1.0 - back) * (1.0 - coarse_at_px(at.xy).a);
    vec2 way = normalize(to.xy - from.xy + 1e-4);
    letter(at, vec2(gl_InstanceID == 0 ? 20.0 : 15.0, 28.0) * screen.y / 1080.0, way, vec3(gl_InstanceID == 0 ? 10.0 : 13.0), vec3(2.2, 2.4, 2.7) * shown);
}
void main() {
    vGain = vSunOnClouds = vec3(0.0);
    vWay = vec3(0.0);
    if (uStep == STEP_STARS) { star(); return; }
    if (uStep == STEP_LETTERS) { cloud_letter(); return; }
    if (uStep == STEP_METEOR) { meteor(); return; }
    vAt = vec2(0.0); vInk = vec4(0.0); vPick = vec3(0.0);
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vec2 off = p * 0.5 * screen.xy / screen.z;
    vWay = uStep == STEP_AIR || uStep == STEP_MIRROR ? vec3(p * 0.5 + 0.5, 0.0) : fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    if (uStep == STEP_CLOUDS || uStep == STEP_MIRROR) {
        vGain = vec3(uLevels.x / mean_of(to_sun.xyz, 0.0), uLevels.y / mean_of(uMoon.xyz, 1.0), 0.0);
        // while it is up they get the light that she gets, red when it is low; when it has set, for some minutes
        // still that of clouds 6 km high
        vSunOnClouds = arrives(vec3(0.0, 0.0, EARTH_M + mix(6000.0, 600.0, smoothstep(-0.03, 0.06, to_sun.z))), to_sun.xyz);
    }
    gl_Position = vec4(p, 0.9999999, 1.0); // behind everything
}
#else
in vec3 vWay;
flat in vec3 vGain, vSunOnClouds;
in vec2 vAt;
flat in vec4 vInk;
flat in vec3 vPick;
out vec4 outColour;

const vec3 NIGHT_AIR = vec3(0.0012, 0.0024, 0.0070);
// The band of our galaxy; way: among the stars. Clouds of light, and a dark lane along its middle.
vec3 milky_way(vec3 way) {
    float dark = smoothstep(4.9, 6.2, uLevels.z);
    if (dark <= 0.0) return vec3(0.0);
    vec3 star = uEast * way.x + uNorth * way.y + uUpward * way.z;
    float high = dot(star, vec3(-0.8676661, -0.1980764, 0.4559838)); // over its plane
    float x = dot(star, vec3(-0.0548756, -0.8734371, -0.4838350)), y = dot(star, vec3(0.4941094, -0.4448296, 0.7469822));
    if (abs(high) > 0.5) return vec3(0.0);
    vec2 at = vec2(atan(y, x) / (2.0 * PI) * 2.0, high * 0.32);
    float cloud_ = textureLod(uGrain, at, 1.0).r, fine = textureLod(uGrain, at * 3.0 + 0.4, 1.0).r, dust = 0.6 * textureLod(uGrain, at * 7.0 + 0.7, 0.0).r + 0.4 * textureLod(uGrain, at * 19.0 + 0.1, 0.0).r;
    float centre = 0.55 + 0.45 * x, band = exp(-high * high / 0.014);
    float lane = smoothstep(0.075, 0.01, abs(high + 0.05 * (fine - 0.5) + 0.02)) * smoothstep(0.35, 0.6, fine * 0.4 + cloud_ * 0.6);
    float seen = band * centre * (0.25 + 1.1 * cloud_ * cloud_ + 0.35 * fine * cloud_) * (1.0 - 0.85 * lane) * (0.12 + 1.5 * dust * dust);
    return dark * seen * mix(vec3(0.070, 0.092, 0.165), vec3(0.120, 0.100, 0.115), band * centre * cloud_) * smoothstep(-0.02, 0.13, way.z);
}
vec3 clear_air(vec3 way) {
    vec3 day = air_from(way, to_sun.xyz, 0.0) * vGain.x, night = air_from(way, uMoon.xyz, 1.0) * vGain.y;
    // what is far brighter than the rest is pressed together, or the way round the sun is one white field
    day = day / (1.0 + 0.9 * luminance(day));
    // opposite a sun on the horizon the many ways of the light mix its red to rose
    float opposite = (0.5 - 0.5 * dot(normalize(way.xy + 1e-6), normalize(to_sun.xy + 1e-6))) * smoothstep(0.15, 0.0, to_sun.z);
    day = max(mix(vec3(luminance(day)), day, mix(1.25, 0.70, opposite)), 0.0);
    // from a sun 9 to 12 degrees down only deep red still gets here, and vGain would make a whole sky of it
    day *= smoothstep(-0.21, -0.15, to_sun.z);
    // light that has been scattered many times comes from everywhere, blue: it fills the shadow of the earth
    day += vec3(0.20, 0.42, 1.0) * uLevels.x * 0.55 * (1.0 - 0.35 * way.z);
    return day + night * vec3(0.62, 0.85, 1.35) + NIGHT_AIR * (1.0 + 1.2 * exp(-9.0 * max(way.z, 0.0)));
}

// ---- clouds: a layer over the map that also throws the shadows on the land (cloud_light) ----
const float TALL_M = 44.0;
// How deep the cloud is over a place, 0..1. Far off a larger wave of the same map gathers them.
float deep_at(vec2 xy, float far) {
    vec2 at = xy + uCloudsAt.xy;
    at += (vec2(even(at, 16.0), even(at + 420.0, 16.0)) - 0.5) * 22.0; // or some have straight sides
    float share = clouds.z * (1.0 - parted(xy));
    float level = mix(-CLOUD_SOFT, 1.0 + CLOUD_SOFT, share), some = 4.0 * share * (1.0 - share);
    float wide = far > 0.0 ? textureLod(uClouds, at / uCloudsAt.w + 0.31, 0.0).r - 0.5 : 0.0;
    float here = textureLod(uClouds, at / CLOUD_ROUND_M, 0.0).r;
    return clamp((level + 1.1 * far * some * wide - 0.10 * far * some - here) / 0.42, 0.0, 1.0);
}
// light and what is left of what is behind
vec4 through_clouds(vec3 way) {
    float steep = max(way.z, 0.012), from = (uCloudsAt.z - eye.z) / steep;
    float long_ = min(TALL_M / steep, 700.0), steps = mix(7.0, 14.0, quality[QUALITY_BLUR]), step_ = long_ / steps, left = 1.0;
    // four texels side by side begin a quarter of a step apart; the whole picture takes the mean of the four
    float first = (float(int(gl_FragCoord.x) & 1) * 2.0 + float(int(gl_FragCoord.x + gl_FragCoord.y) & 1)) * 0.25 + 0.125;
    float far = smoothstep(700.0, 1700.0, from), sun_up = smoothstep(-0.095, 0.0, to_sun.z), low = smoothstep(0.16, -0.01, to_sun.z);
    // which light makes them: the sun, and the moon when it is dark
    vec3 light = sun_up > 0.0 ? to_sun.xyz : uMoon.xyz;
    vec3 colour = vSunOnClouds / (0.15 + luminance(vSunOnClouds)) * uLevels.x * mix(5.2, 3.6, low) * sun_up;
    if (sun_up <= 0.0) colour = vec3(0.70, 0.86, 1.15) * uLevels.y * 3.2 * smoothstep(0.0, 0.1, uMoon.z);
    vec3 above = clear_air(normalize(vec3(way.xy * 0.3, 0.8))), below = clear_air(normalize(vec3(-way.xy, 0.08)));
    float toward = max(dot(way, light), 0.0), edge = pow(toward, 24.0) * 3.0 + pow(toward, 5.0) * 0.7;
    vec2 aside = light.xy / max(length(light), 0.2) * 34.0;
    vec3 sum = vec3(0.0);
    for (int i = 0; float(i) + first < steps && left > 0.03; i++) {
        vec3 at = eye.xyz + way * (from + (float(i) + first) * step_);
        float high = (at.z - uCloudsAt.z) / TALL_M, deep = deep_at(at.xy, far);
        if (deep <= 0.0) continue;
        vec2 in_ = (at.xy + uCloudsAt.xy + vec2(0.7, 0.4) * at.z) / 128.0;
        float rough = textureLod(uGrain, in_, clamp(log2(from / 420.0), 0.0, 4.0)).r - 0.5;
        float dome = sqrt(deep) - high * 0.92 + 0.95 * rough * (1.0 - 0.5 * deep);
        float dense = smoothstep(0.02, 0.17, dome) * smoothstep(-0.02, 0.10, high + 0.12 * rough);
        if (dense <= 0.0) continue;
        float before = sqrt(deep_at(at.xy + aside, far)) - high - 0.45 * max(light.z, 0.0) + 0.3 * rough;
        float lit = exp(-3.2 * max(before, 0.0)) * mix(0.35, 1.0, clamp(high * 1.3, 0.0, 1.0));
        lit = mix(lit, exp(-2.4 * max(before, 0.0)) * mix(1.0, 0.25, clamp(high, 0.0, 1.0)), low * sun_up); // from beneath
        float taken = 1.0 - exp(-dense * step_ * 0.085);
        vec3 here = colour * lit * (0.75 + edge * left * left) + mix(below * 0.26, above * 0.80, clamp(high, 0.0, 1.0));
        sum += here * taken * left;
        left *= 1.0 - taken;
    }
    float near = exp(-from / 5000.0) * smoothstep(0.012, 0.05, way.z);
    return vec4(sum * near, mix(1.0, left, near));
}

// Lightning inside the clouds: they shine round the place, and the dark rolls stand before it.
vec3 shines_within(vec3 way, float roll) {
    if (strike.w <= 0.0) return vec3(0.0);
    float off = acos(clamp(dot(way, normalize(strike.xyz - eye.xyz)), -1.0, 1.0));
    return vec3(0.62, 0.80, 1.35) * strike.w * (0.75 * exp(-14.0 * off * off) + 0.16 * exp(-1.5 * off)) * mix(0.12, 1.4, roll * roll);
}
vec3 closed_layer(vec3 way) {
    float z = to_sun.z, roll = smoothstep(0.24, 0.76, deck_at(way));
    vec3 hue = mix(mix(vec3(0.62, 0.80, 1.22), vec3(0.90, 0.86, 1.30), smoothstep(-0.26, -0.08, z)), vec3(0.95, 1.0, 1.07), smoothstep(-0.03, 0.22, z));
    float level = 1.15 * uLevels.x + 0.5 * uLevels.y + 0.0140;
    vec3 grey = hue * level * mix(0.46, 1.30, roll) * mix(0.52, 1.0, smoothstep(0.0, 0.26, way.z));
    return grey + shines_within(way, roll) + vec3(0.050, 0.023, 0.009) * uDeck.w * shade_rgb.w * exp(-9.0 * max(way.z, 0.0)) * (0.6 + 0.7 * roll);
}

// ---- the discs ----
// The moon is a ball: the way of the sun's light falls on it as it does on the land, so its phase and its tilt are right.
const vec4 SEAS[6] = vec4[](vec4(-0.35, 0.42, 0.34, 0.6), vec4(0.22, 0.45, 0.22, 0.7), vec4(0.42, 0.16, 0.24, 0.7),
                            vec4(-0.55, 0.0, 0.34, 0.5), vec4(-0.20, -0.42, 0.22, 0.6), vec4(0.66, -0.10, 0.17, 0.6));
vec4 moon_at(vec3 way) { // w: how much of what is behind it hides
    vec3 east_ = normalize(cross(vec3(0.0, 0.0, 1.0), uMoon.xyz)) * -1.0, up_ = cross(east_, uMoon.xyz);
    vec2 at = vec2(dot(way, east_), dot(way, up_)) / MOON_RAD;
    float r2 = dot(at, at);
    if (r2 > 1.2 || dot(way, uMoon.xyz) < 0.0) return vec4(0.0);
    vec3 out_ = east_ * at.x + up_ * at.y - uMoon.xyz * sqrt(max(1.0 - r2, 0.0));
    float lit = smoothstep(-0.03, 0.30, dot(out_, to_sun.xyz)), rock = 1.0;
    for (int i = 0; i < 6; i++) rock -= (1.0 - SEAS[i].w) * smoothstep(1.15, 0.75, length(at - SEAS[i].xy) / SEAS[i].z);
    vec2 cell = vec2(0.185, 0.33), id = floor(at / cell), in_ = fract(at / cell);
    vec3 pick = ramp_pick(0, clamp(0.25 + 0.65 * max(rock, 0.3), 0.0, 1.0), unit(hash_at(ivec2(id), 3u)) * 2.0 - 1.0);
    float lod = log2(max(24.0 / (cell.x * MOON_RAD * screen.z), 1.0));
    float ink = smoothstep(0.25, 0.6, textureLod(uGlyphs, vec3(in_.x, 1.0 - in_.y, pick.x), lod).r);
    vec3 colour = mix(vec3(1.0, 0.62, 0.30), vec3(0.95, 0.98, 1.0), smoothstep(0.02, 0.30, uMoon.z));
    float whole_ = smoothstep(1.06, 0.97, r2) * uMoon.w, by_night = 1.0 - smoothstep(-0.10, 0.10, to_sun.z);
    vec3 seen = colour * (lit * rock * (0.34 + 1.9 * ink) * mix(0.30, 1.0, by_night) + 0.012 * (0.4 + ink) * by_night);
    return vec4(seen * whole_, whole_ * mix(0.0, 1.0, by_night));
}
vec3 sun_at(vec3 way) {
    float off = distance(way, to_sun.xyz) / SUN_RAD;
    if (off > 30.0) return vec3(0.0);
    vec3 colour = mix(vec3(3.0, 0.75, 0.16), vec3(3.4, 3.1, 2.5), smoothstep(0.0, 0.35, to_sun.z));
    return colour * (smoothstep(1.05, 0.93, off) + 0.09 * exp(-0.35 * off)) * smoothstep(-0.02, 0.0, to_sun.z);
}
uniform sampler2DMS uDepth;
const int COARSE = 4; // pixels to a texel, as in glr_sky.c
// PERF: whether land and trees stand before all that will be asked of this texel: then no clouds are wanted there
bool is_covered(ivec2 px) {
    float farthest = 0.0;
    ivec2 last = ivec2(screen.xy) - 1;
    for (int i = 0; i < 16; i++) farthest = max(farthest, texelFetch(uDepth, clamp(px + ivec2(i & 3, i >> 2) * 4 - 4, ivec2(0), last), 0).r);
    return farthest < 1.0;
}
const float SKY_WIDE = 7.0; // of its letters
vec4 air_and_clouds(vec2 px) { // a: how much of a cloud is there
    vec2 texel = 0.5 / vec2(textureSize(uGlow, 0));
    vec4 seen = textureLod(uGlow, px / screen.xy, 0.0);
    if (seen.a <= 0.0) return seen; // PERF: only the clouds want the mean of four
    seen = vec4(0.0);
    for (int tap = 0; tap < 4; tap++) seen += 0.25 * textureLod(uGlow, px / screen.xy + (vec2(tap & 1, tap >> 1) * 2.0 - 1.0) * texel, 0.0);
    return seen;
}
// a cloud's own letters carry the rest of its light
vec3 body_of(vec4 seen, vec3 way) { return seen.rgb * (1.0 - 0.60 * (1.0 - closed_at(way)) * seen.a * smoothstep(0.015, 0.17, way.z)); }
void main() {
    if (uStep == STEP_STARS || uStep == STEP_LETTERS || uStep == STEP_METEOR) {
        float ink = ink_at(vPick.x, vAt);
        if (vPick.z > 0.0) ink = mix(ink, ink_at(vPick.y, vAt), vPick.z); // the same for the whole sign
        outColour = vec4(vInk.rgb * ink, 1.0);
        return;
    }
    if (uStep == STEP_AIR) {
        bool is_sun = vWay.x < 0.5;
        float turn = fract(vWay.x * 2.0) * PI, high = vWay.y * vWay.y * 0.5 * PI, z = is_sun ? to_sun.z : uMoon.z;
        if (z < -0.33) { outColour = vec4(0.0); return; }
        vec3 way = vec3(cos(turn) * cos(high), sin(turn) * cos(high), sin(high));
        outColour = vec4(scattered(way, vec3(sqrt(max(1.0 - z * z, 0.0)), 0.0, z)) * 16.0, 1.0);
        return;
    }
    if (uStep == STEP_MIRROR) { // for sky_colour() in common.glsl
        float turn = (vWay.x - 0.5) * 2.0 * PI, high = vWay.y * vWay.y * 0.5 * PI;
        vec3 there = vec3(cos(turn) * cos(high), sin(turn) * cos(high), sin(high));
        vec4 over = clouds.z > 0.01 ? through_clouds(there) : vec4(0.0, 0.0, 0.0, 1.0);
        // the bolt stands in the water as a bright line, no broader than a texel
        vec2 to_bolt = normalize(strike.xy - eye.xy);
        float beside = 1.0 - smoothstep(0.0, 0.03, distance(normalize(there.xy + 1e-6), to_bolt));
        vec3 shown = mix(clear_air(there) * over.w + over.rgb, closed_layer(there), closed_at(there));
        outColour = vec4(shown + vec3(0.80, 0.95, 1.25) * strike.w * beside, 1.0);
        return;
    }
    vec3 way = normalize(vWay);
    if (uStep == STEP_CLOUDS) {
        if (way.z < -0.03) { outColour = vec4(0.0); return; }
        way.z = max(way.z, 0.0);
        vec3 air_ = clear_air(way);
        float closed = closed_at(way);
        if (closed >= 1.0) { outColour = vec4(closed_layer(way), 1.0); return; }
        // behind the land; but a sign on the edge of the land has its middle there and takes this colour
        if (is_covered(ivec2(gl_FragCoord.xy) * COARSE)) { outColour = vec4(mix(air_, closed_layer(way), closed), closed); return; }
        vec4 cloud_ = clouds.z > 0.01 ? through_clouds(way) : vec4(0.0, 0.0, 0.0, 1.0);
        outColour = vec4((air_ + milky_way(way)) * cloud_.w + cloud_.rgb, 1.0 - cloud_.w);
        if (closed > 0.0) outColour = mix(outColour, vec4(closed_layer(way), 1.0), closed);
        return;
    }
    if (way.z < -0.01) discard; // beside the land it stays dark
    if (uStep == STEP_PLAIN) { outColour = vec4((sky_colour(way) + BLACK) * world_left(), 1.0); return; }
    vec2 px = gl_FragCoord.xy, cell = letter_cell(SKY_WIDE), middle = cell_middle(px, cell);
    vec4 seen = air_and_clouds(px);
    vec4 moon = moon_at(way);
    float open = (1.0 - seen.a) * (1.0 - seen.a) * (1.0 - closed_at(way)); // no moon before a closed layer
    vec3 way_there = normalize(fwd.xyz + (right.xyz * (middle.x - 0.5 * screen.x) + up.xyz * (middle.y - 0.5 * screen.y)) / screen.z);
    vec4 there = air_and_clouds(middle);
    vec3 light = body_of(there, way_there) + sun_at(way_there) * (1.0 - there.a) * (1.0 - there.a);
    // quiet: a flat paper that has nearly all of the light, and a sign in one cell of three
    uint own = hash_at(ivec2(middle / cell), 5u);
    float glare = smoothstep(0.8, 2.5, luminance(light)); // the sun is made of close ones
    float ink = letter_ink(letter_level(light), glare > 0.5 ? LETTERS_DISC : LETTERS_MIST, px - middle, cell) * step(chance(own, 0u), mix(0.62, 1.0, glare));
    vec3 shown = light * mix(mix(0.90, 0.45, glare), mix(1.70, 1.50, glare), ink);
    shown = mix(shown, vec3(0.0), moon.w * open) + moon.rgb * open;
    outColour = vec4((shown + BLACK) * world_left(), 1.0);
}
#endif
