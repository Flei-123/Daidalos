// Scene light after exposure to display colours and back again.
// src/tone_curve.hpp is the same inverse on the CPU - change them together.

const float ACES_A = 2.51, ACES_B = 0.03, ACES_C = 2.43, ACES_D = 0.59, ACES_E = 0.14;
const float GAMMA = 2.2;

vec3 display_of_light(vec3 x) {
    vec3 curve = (x * (ACES_A * x + ACES_B)) / (x * (ACES_C * x + ACES_D) + ACES_E);
    return pow(clamp(curve, 0.0, 1.0), vec3(1.0 / GAMMA));
}

// The brightest a display shows comes back as 7.2: everything above it was cut.
vec3 light_of_display(vec3 shown) {
    vec3 y = pow(clamp(shown, 0.0, 1.0), vec3(GAMMA));
    vec3 a = y * ACES_C - ACES_A, b = y * ACES_D - ACES_B, c = y * ACES_E;
    return max((-b - sqrt(max(b * b - 4.0 * a * c, 0.0))) / (2.0 * a), 0.0);
}

// Khronos PBR Neutral. The curve above bends each channel alone, which turns a
// bright blue towards cyan; this one scales all three together, so a colour
// keeps its hue until it is so bright that it fades to white.
vec3 neutral_display_of_light(vec3 color) {
    const float START = 0.76, ROOM = 1.0 - START, DESATURATION = 0.15;
    float darkest = min(color.r, min(color.g, color.b));
    color -= darkest < 0.08 ? darkest - 6.25 * darkest * darkest : 0.04;
    float peak = max(color.r, max(color.g, color.b));
    if (peak > START) {
        float shown = 1.0 - ROOM * ROOM / (peak + ROOM - START);
        float white = 1.0 - 1.0 / (DESATURATION * (peak - shown) + 1.0);
        color = mix(color * shown / peak, vec3(shown), white);
    }
    return pow(clamp(color, 0.0, 1.0), vec3(1.0 / GAMMA));
}

// AgX (Troy Sobotka): the channels are mixed a little before the curve and unmixed
// behind it, over the logarithm of the light. A lamp pales to white as on film, instead
// of turning yellow, and a blue one stays blue. Same brightness as the first curve up to
// a white wall, with room for ten times more light above it.
const mat3 FILM_MIX = mat3(0.842479062, 0.042328242, 0.042375655,
                           0.078433600, 0.878468636, 0.078433600,
                           0.079223745, 0.079166127, 0.879142974);
const mat3 FILM_UNMIX = mat3(1.196879005, -0.052896852, -0.052971636,
                             -0.098020881, 1.151903130, -0.098043450,
                             -0.099029744, -0.098961177, 1.151073673);
const float FILM_GREY = 0.18, FILM_BELOW = 10.0, FILM_STOPS = 16.5;     // f-stops below the grey, and altogether
const float FILM_GREY_AT = FILM_BELOW / FILM_STOPS, FILM_GREY_SHOWN = 0.548, FILM_CONTRAST = 3.4;
// How the curve bends below and above the grey; the reach makes it end in 0 and 1.
const vec2 FILM_BEND = vec2(1.5, 1.8), FILM_REACH = vec2(0.604628, 0.491988);

vec3 film_side(vec3 above, vec2 below_above) { return mix(below_above.xxx, below_above.yyy, step(0.0, above)); }

vec3 film_display_of_light(vec3 light) {
    vec3 stops = log2(max(FILM_MIX * light, 1e-7) / FILM_GREY) + FILM_BELOW;
    vec3 climb = FILM_CONTRAST * (clamp(stops / FILM_STOPS, 0.0, 1.0) - FILM_GREY_AT);
    vec3 bend = film_side(climb, FILM_BEND), reach = film_side(climb, FILM_REACH);
    vec3 curve = FILM_GREY_SHOWN + climb / pow(1.0 + pow(abs(climb) / reach, bend), 1.0 / bend);
    return clamp(FILM_UNMIX * curve, 0.0, 1.0);
}

vec3 film_light_of_display(vec3 shown) {
    vec3 rise = FILM_MIX * clamp(shown, 0.0, 1.0) - FILM_GREY_SHOWN;
    vec3 bend = film_side(rise, FILM_BEND), reach = film_side(rise, FILM_REACH);
    vec3 climb = rise / pow(max(1.0 - pow(abs(rise) / reach, bend), 1e-4), 1.0 / bend);
    vec3 stops = clamp(climb / FILM_CONTRAST + FILM_GREY_AT, 0.0, 1.0) * FILM_STOPS - FILM_BELOW;
    return max(FILM_UNMIX * (FILM_GREY * exp2(stops)), 0.0);
}

// The inverse its authors publish.
vec3 neutral_light_of_display(vec3 shown) {
    const float START = 0.76, ROOM = 1.0 - START, DESATURATION = 0.15, BRIGHTEST = 0.999;
    vec3 color = pow(clamp(shown, 0.0, 1.0), vec3(GAMMA));
    float peak = min(max(color.r, max(color.g, color.b)), BRIGHTEST);
    if (peak > START) {
        float light = ROOM * ROOM / (1.0 - peak) - ROOM + START;
        float whitened = DESATURATION * (light - peak) + 1.0;
        color = max((color + (1.0 / whitened - 1.0) * peak) * whitened * light / peak, 0.0);
    }
    float darkest = min(color.r, min(color.g, color.b));
    return color + (darkest < 0.04 ? sqrt(max(darkest, 0.0) / 6.25) - darkest : 0.04);
}

// `curve` is a dai_tone_curve.
vec3 shown_by_curve(float curve, vec3 light) {
    if (curve > 2.5) return film_display_of_light(light);
    return curve > 1.5 ? neutral_display_of_light(light) : display_of_light(light);
}

vec3 light_by_curve(float curve, vec3 shown) {
    if (curve > 2.5) return film_light_of_display(shown);
    return curve > 1.5 ? neutral_light_of_display(shown) : light_of_display(shown);
}
