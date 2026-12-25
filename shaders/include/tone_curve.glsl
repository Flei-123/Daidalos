// Scene light after exposure to display colours (ACES, gamma) and back again.
// vk_display_to_scene() in src/rhi_vulkan_output.cpp is the same inverse on the
// CPU - change them together.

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
