// One step, 1/60 s, of all that flies from a fire or a blade (glr_fire.c). A place in the buffer keeps its kind and its
// fire; when what is there has died, the next begins at the fire. Behind them are the places for a fire in the grass:
// there each flame begins at any of the spots that burn (look_grass_fire.h) and keeps the number of that in aGoes.w.
#ifdef VERTEX
layout(location = 0) in vec4 aAt;   // place from the origin; w: what is left of its life, 1 .. 0
layout(location = 1) in vec4 aGoes; // m/s; w: of a spark: 0 steel or stone, 1 a splinter
out vec4 vAt, vGoes;
uniform vec4 uFire[FIRES_SHOWN], uFireIs[FIRES_SHOWN]; // LookFire: place, half its breadth; burns, steams, roof, bursts
uniform vec4 uBurstAt[FIRE_BURSTS], uBurstMps[FIRE_BURSTS]; // place, first place in the buffer; the fastest, how many (below 0: splinters)
uniform vec3 uMoved; // so far the origin has moved since the last step
uniform int uStep, uBursts;
uniform vec4 uSpot[GRASS_SPOTS]; // place; how long its flames are when it burns best, or below 0: how hot its embers are
uniform float uSpotSteams;
uniform vec4 uSpotIs[GRASS_SPOTS / 2]; // two in each: how much it burns, how far from its middle flames stand
vec2 spot_is(int spot) { return (spot & 1) == 0 ? uSpotIs[spot >> 1].xy : uSpotIs[spot >> 1].zw; }
uniform int uSpots;
const float FLAMES_OF_SPOT = 2000.0, SMOKE_OF_SPOT = 1000.0, EMBERS_OF_SPOT = 40.0; // so many places each may fill: a small fire is as dense as a large one
uniform int uNewFrom; // from 0 on: only the fires from that one on burn, the others and the sparks wait
const int SMOKES = 0, FLAMES = 1, EMBERS = 2, SPARKS = 3;
const float DT = 1.0 / 60.0, G = 9.81, TAU = 6.2831853;
uint dice; // each call throws it again
float any() { dice = hash_u(dice + 0x9e3779b9u); return unit(dice); }
vec3 any_way() {
    float z = 2.0 * any() - 1.0, turn = TAU * any();
    return vec3(sqrt(1.0 - z * z) * vec2(cos(turn), sin(turn)), z);
}
// how far flames lean for each metre up that they go with `up` m/s
vec2 leans(vec2 blown, float up, float most_mps) { return min(length(blown), most_mps) * normalize(blown + 1e-4) / (up + 0.6); }
// the wind over a meadow, by the logarithm of the height
vec2 wind_over(vec3 pos) { return wind_at(pos.xy) * clamp(log(max(pos.z - height_at(pos.xy), 0.05) / 0.03) / 5.8, 0.0, 1.0); }
// eddies: a flow that turns and neither gathers nor thins out anywhere (the ABC flow); they rise with the air
vec3 eddies(vec3 pos, float per_m, float up_mps, float time) {
    vec3 at = (pos - vec3(0.0, 0.0, up_mps * time)) * per_m;
    return vec3(sin(at.z) + cos(at.y), sin(at.x) + cos(at.z), sin(at.y) + cos(at.x));
}
void main() {
    int id = gl_VertexID, f = id & (FIRES_SHOWN - 1);
    uint own = hash_u(uint(id));
    dice = own ^ uint(uStep) * 0x85ebca77u;
    float time = float(uStep) * DT, mine = unit(own), left = aAt.w;
    vec3 at = aAt.xyz + uMoved, goes = aGoes.xyz;
    vec4 fire = uFire[f], is = uFireIs[f];
    float smokes = is.x * (is.z <= 0.0 ? 0.55 + 0.45 * is.y : 0.10) * min(4.0 * fire.w, 1.0); // 0..1
    float stands_m = 0.58 * fire.w, share = 1.0; // how far its tongues stand from its middle; the part of the places that is in use
    int kind = id < FIRE_SMOKE ? SMOKES : id < FIRE_SMOKE + FIRE_FLAME ? FLAMES : id < FIRE_SMOKE + FIRE_FLAME + FIRE_EMBER ? EMBERS : SPARKS;
    float tall = (0.22 + 2.2 * fire.w) * sqrt(is.x); // of the flames
    bool of_grass = id >= FIRE_PARTICLES, is_steam = false; // else smoke
    if (uNewFrom >= 0 && (f < uNewFrom || id >= FIRE_SMOKE + FIRE_FLAME + FIRE_EMBER)) {
        vAt = vec4(at, left);
        vGoes = aGoes;
        return;
    }
    vGoes.w = aGoes.w;
    if (of_grass) {
        int nth = id - FIRE_PARTICLES;
        kind = nth < GRASS_SMOKE ? SMOKES : nth < GRASS_SMOKE + GRASS_FLAME ? FLAMES : EMBERS;
        f = left > 0.0 ? int(abs(aGoes.w)) : int(any() * float(uSpots));
        fire = uSpot[f];
        is = vec4(f < uSpots ? spot_is(f).x : 0.0, uSpotSteams, 0.0, 0.0);
        stands_m = spot_is(f).y;
        float embers = max(-fire.w, 0.0); // it has no flames left
        if (embers > 0.0) is.x = 0.0;
        tall = max(fire.w, 0.0) * is.x;
        fire.w = 0.4; // else it burns as a wood fire of this breadth
        is_steam = left > 0.0 ? aGoes.w < 0.0 : kind == SMOKES && embers > 0.0 && any() < 2.0 * is.y;
        smokes = is_steam ? 1.1 * embers * embers * embers * step(0.72, unit(hash_u(uint(uStep / 14) * 977u + uint(f)))) : smoothstep(0.0, 0.1, is.x) * (0.3 + 0.7 * is.x); // thickest over the tall front
        float of_spot = kind == SMOKES ? SMOKE_OF_SPOT : kind == FLAMES ? FLAMES_OF_SPOT : EMBERS_OF_SPOT;
        share = min(float(uSpots) * of_spot / float(kind == SMOKES ? GRASS_SMOKE : kind == FLAMES ? GRASS_FLAME : GRASS_EMBER), 1.0);
        vGoes.w = is_steam ? -float(f) - 0.5 : float(f) + 0.5;
    }
    if (left <= 0.0) at = goes = vec3(0.0);
    bool is_open = is.z <= 0.0;
    vec2 blown = is_open && left > 0.0 ? wind_over(at) : vec2(0.0);
    vec3 tip = vec3(0.0, 0.0, tall); // of the flames, from their fire
    if (of_grass && left <= 0.0) tip.xy = tall * leans(wind_over(fire.xyz + tip), 2.3 * sqrt(max(tall, 0.1)), 2.0);

    if (kind == SPARKS) {
        int nth = id - FIRE_SMOKE - FIRE_FLAME - FIRE_EMBER;
        for (int i = 0; i < uBursts; i++) {
            int first = int(uBurstAt[i].w);
            if (nth < first || nth >= first + int(abs(uBurstMps[i].w))) continue;
            float fast = any();
            at = uBurstAt[i].xyz;
            goes = (normalize(uBurstMps[i].xyz) + 0.75 * any_way() * sqrt(any())) * length(uBurstMps[i].xyz) * mix(0.12, 1.0, fast * fast);
            left = 1.0;
            vGoes.w = uBurstMps[i].w < 0.0 ? 1.0 : 0.0;
        }
        if (left > 0.0) {
            goes += ((vec3(blown, 0.0) - goes) * (vGoes.w > 0.5 ? 2.5 : 1.3) - vec3(0.0, 0.0, G)) * DT;
            at += goes * DT;
            float ground = height_at(at.xy) + 0.01;
            if (at.z < ground) { at.z = ground; goes *= vec3(0.55, 0.55, -0.42); }
            left -= DT / mix(0.35, 1.5, mine * mine);
        }
    } else if (kind == EMBERS) {
        if (left <= 0.0) {
            // they come in puffs: a knot in the wood cracks
            float cracks = unit(hash_u(uint(uStep / 9) * 8u + uint(f))) > 0.90 ? 0.06 : of_grass ? 0.012 : 0.003;
            if (mine < share && any() < max(cracks, 0.5 * is.w) * is.x * min(2.5 * fire.w, 1.0) * (is_open ? 1.0 : 0.3)) {
                at = fire.xyz + vec3(any_way().xy * fire.w * 0.7, 0.10 + 0.25 * tall * any());
                goes = vec3(any_way().xy * 0.7, 1.0 + 2.0 * any());
                if (of_grass) at = fire.xyz + tip * mix(0.4, 1.0, any()) + 0.2 * any_way(); // torn off the tips
                left = 1.0;
            }
        } else {
            float ground = is_open ? height_at(at.xy) + 0.012 : fire.z + 0.012, up = max(at.z - fire.z, 0.2);
            if (at.z <= ground) { goes = vec3(0.0); at.z = ground; } // it lies there and goes out
            else {
                vec2 from_axis = at.xy - fire.xy - blown * up * 0.45; // the wind lays the column of hot air over
                float wide = 0.6 * fire.w + 0.16 * up, rises = 2.5 * sqrt(is.x) * pow(up, -0.33) * exp(-dot(from_axis, from_axis) / (wide * wide));
                vec3 air = vec3(blown, rises) + eddies(at + mine * 0.4, 5.5, 1.2, time) * (0.22 + 0.20 * rises);
                goes += (air - goes - vec3(0.0, 0.0, mix(0.35, 1.0, mine))) * 5.0 * DT; // the last: so fast it falls in still air
                at += goes * DT;
            }
            left -= DT * (1.0 + 2.0 * is.y) / mix(0.9, 4.2, mine);
            if (!is_open && up > is.z) left = 0.0;
        }
    } else if (kind == FLAMES) {
        // Tongues: every flame belongs to one of five, stands over its own place among the logs and is drawn in to the
        // middle by the air that rises there. A tongue swells and tears off, 1.5 / sqrt(breadth) times a second (Cetegen 1993).
        float k = float(id >> 2 & 7), hertz = 1.5 / sqrt(2.0 * fire.w), beat = 0.5 + 0.5 * sin(TAU * hertz * time * (0.85 + 0.05 * k) + 2.4 * k);
        k = mod(k, 5.0);
        vec2 stands = k == 0.0 ? vec2(0.0) : stands_m * vec2(cos(k * 1.571 + 0.4 * sin(0.7 * time + k)), sin(k * 1.571 + 0.4 * sin(0.7 * time + k)));
        if (left <= 0.0) {
            // in the grass few at a time, or a fire that has just caught throws all of them up as one ball; and low flames are as thick as tall ones
            if (mine < (of_grass ? sqrt(is.x) : is.x) * share && any() < (of_grass ? 0.05 : 0.25)) {
                at = fire.xyz + vec3(stands + any_way().xy * (of_grass ? 0.4 : 0.72) * stands_m * sqrt(any()), 0.06 * any());
                goes = vec3(0.0, 0.0, 0.4);
                left = mix(0.45, 1.0, beat) * (k == 0.0 ? 1.0 : 0.72) * mix(0.55, 1.0, any());
                if (of_grass) left *= mix(0.3, 1.0, any()); // most end low: thick at the grass, thin at the tips
            }
        } else {
            float h = clamp((at.z - fire.z) / tall, 0.0, 1.3), up = mix(0.7, 2.3, sqrt(h)) * sqrt(max(tall, 0.1));
            vec2 lean = leans(blown, up, of_grass ? 2.0 : 3.0);
            float wave = 5.5 * h - TAU * hertz * time;
            vec2 sways = tall * h * (0.10 * vec2(sin(wave + 1.9 * k), cos(0.8 * wave + 2.7 * k)) + 0.05 * vec2(sin(2.3 * wave + k), sin(2.7 * wave - k)));
            vec2 axis = fire.xy + stands * (1.0 - 0.75 * smoothstep(0.0, 0.8, h)) + lean * (at.z - fire.z) + sways;
            // each keeps its own place beside the axis, or a tongue would be a rope of signs
            if (of_grass) axis += (vec2(unit(hash_u(own ^ 1u)), unit(hash_u(own ^ 2u))) - 0.5) * mix(0.20, 0.05, h) + 1.3 * sways; // straight ones look like sand that is poured
            goes = vec3(mix(goes.xy, (axis - at.xy) * mix(1.5, 7.0, h) + lean * up, 0.22), up);
            at += goes * DT;
            left -= DT * up / (1.05 * tall);
        }
    } else { // smoke
        if (left <= 0.0) {
            if (mine < share * smokes && any() < (of_grass ? 0.03 : 0.012)) {
                at = fire.xyz + vec3(any_way().xy * 0.35 * fire.w, tall * mix(0.55, 1.0, any()));
                goes = vec3(0.0, 0.0, 1.3);
                left = 1.0;
                float turn = TAU * unit(hash_u(uint(2 * f) + (own & 1u)));
                if (is_steam) { at = fire.xyz + vec3(0.2 * vec2(cos(turn), sin(turn)), 0.0) + 0.07 * any_way(); goes = 0.45 * any_way(); } // small puffs, now here, now there
                else if (of_grass) at = fire.xyz + tip * mix(0.6, 1.0, any()) + 0.15 * any_way();
            }
        } else if (is_steam) { // gone in a second or two
            goes += (vec3(0.8 * blown, 0.9) + (0.2 + 0.5 * (1.0 - left)) * eddies(at + 0.3 * mine, 2.6, 0.9, time) - goes) * 2.0 * DT; // it curls and leans away, or it would hang there like icicles
            at += goes * DT;
            left -= DT / mix(0.8, 1.7, mine);
        } else { // hot it rises fast, then it cools, slows and goes with the wind
            vec3 air = vec3(blown, (of_grass ? 1.7 : 1.0) * mix(0.35, 1.7, left * left)) + eddies(at + 0.15 * mine, 2.2, 0.9, time) * mix(0.42, 0.14, left);
            goes += (air - goes) * 2.6 * DT;
            at += goes * DT;
            left -= DT * (of_grass ? 1.0 + 3.0 * is.y : 1.0) / mix(3.5, 7.5, mine);
            if (!is_open && at.z - fire.z > is.z) left = 0.0;
        }
    }
    vAt = vec4(at, max(left, 0.0));
    vGoes.xyz = goes;
    gl_Position = vec4(0.0);
}
#else
void main() {}
#endif
