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
