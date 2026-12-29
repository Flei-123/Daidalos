#version 450
// The look laid over the finished picture, in ONE pass: every separate one would
// read and write the whole frame again. The order is the one light meets a
// camera in: the lens bends the colours apart (aberration), the barrel darkens
// the corners (vignette), the sensor adds noise (grain), and the display's
// raster is last (scanlines). The flash is light in the scene, so it comes
// before the vignette.

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uScene;

layout(push_constant) uniform Push {
    vec4 p0;   // x = eyelids, y = vignette, z = grain, w = aberration
    vec4 p1;   // x = scanlines, y = frame_index (as float), z = gamma, w = lift
    vec4 p2;   // xyz = flash colour, w = flash amount
    vec4 p3;   // xy = 1/width, 1/height of the destination, z = contrast, w = saturation
    vec4 p4;   // rgb = white balance, 1 = none, w = split toning
} P;

// Deterministic hash. The engine's whole contract is
// state(n+1) = step(state(n), input(n)) - see the README - so the grain may
// not read a clock. It reads the frame COUNTER the host passes in, which means
// the same frame index always produces the same noise, a replay grains
// identically, and tests/test_postfx.cpp [4] can assert exactly that.
// This is the fract/dot hash (Dave Hoskins' hash12), not the usual
// fract(sin(dot(...))): sin() of a large argument is where drivers disagree
// most, and a grain pattern that differs between two GPUs would break the
// "same frame_index gives the same picture" guarantee across machines - which
// is the half of determinism a single-machine test cannot catch.
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float brightness(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

const float CRYSTAL = 1.5;      // pixels of a picture 1080 high

float crystals(vec2 at) {
    vec2 cell = floor(at), part = at - cell;
    part = part * part * (3.0 - 2.0 * part);
    // The frame counter goes in as an OFFSET of the hash's input rather than as a
    // multiplier, so consecutive frames give uncorrelated noise instead of the
    // same pattern sliding across the screen.
    cell += vec2(P.p1.y * 17.0, P.p1.y * 31.0);
    float near = mix(hash12(cell), hash12(cell + vec2(1, 0)), part.x);
    float far = mix(hash12(cell + vec2(0, 1)), hash12(cell + vec2(1, 1)), part.x);
    return mix(near, far, part.y) * 2.0 - 1.0;
}

// Signed noise, so grain brightens as often as it darkens. As coarse in a large
// picture as in a small one and softer than single pixels: those a video codec
// drops. Two layers, or the lattice of one shows.
float film_grain() {
    vec2 at = gl_FragCoord.xy * P.p3.y * 1080.0 / CRYSTAL;
    vec2 turned = vec2(at.x * 0.8 - at.y * 0.6, at.x * 0.6 + at.y * 0.8) * 1.3;
    return (crystals(at) + crystals(turned + 57.0)) * 0.95;      // spread as evenly as one hash
}

const vec3 WARM_LIGHTS = vec3(0.22, 0.0, -0.22);        // and as much the other way in the dark

// The grade on display colours; every value is a change and 0 does nothing
// (include/dai_effects.h). The gamma floor keeps the exponent finite.
vec3 graded(vec3 c) {
    c = pow(max(c * P.p4.rgb, 0.0), vec3(1.0 / max(1.0 + P.p1.z, 0.1)));
    c += P.p1.w * (1.0 - c);
    c = (c - 0.5) * (1.0 + P.p3.z) + 0.5;
    float luma = brightness(c);
    c = mix(vec3(luma), c, 1.0 + P.p3.w);
    c *= 1.0 + WARM_LIGHTS * P.p4.w * (clamp(luma, 0.0, 1.0) * 2.0 - 1.0);
    return clamp(c, 0.0, 1.0);
}

void main() {
    vec2 uv = vUv;
    // Centred, aspect-corrected radius. Without the aspect correction the
    // vignette is an ellipse that reaches the left and right edges long before
    // the top and bottom, which on 16:9 reads as a horizontal letterbox rather
    // than as a lens.
    vec2 texel = P.p3.xy;
    float aspect = texel.y / max(texel.x, 1e-6);
    vec2 d = uv - 0.5;
    vec2 da = vec2(d.x * aspect, d.y);
    float r = length(da) * 1.41421356;   // 1.0 at the corners

    // ---- chromatic aberration ------------------------------------------
    // Radial and growing outwards, because that is what a real lens does: the
    // centre of the frame is on the optical axis where the three wavelengths
    // land on the same spot, and the error grows with the distance from it. A
    // uniform channel offset would smear the middle of the screen, which is
    // the one place the eye is looking.
    vec3 scene;
    float ab = P.p0.w;
    if (ab > 0.0) {
        // r*r rather than r: a lens's transverse error is not linear, and the
        // square keeps the middle half of the frame visibly clean while the
        // corners still separate.
        vec2 off = d * ab * r * r;
        scene.r = texture(uScene, uv + off).r;
        scene.g = texture(uScene, uv).g;
        scene.b = texture(uScene, uv - off).b;
    } else {
        scene = texture(uScene, uv).rgb;
    }

    vec3 color = scene;

    // ---- flash ------------------------------------------------------------
    // Added, because it is light; here rather than after the vignette so that a flash at the edge of the screen is
    // darkened by the lens like everything else.
    color += P.p2.rgb * P.p2.w;

    // before the lens and the sensor: the grade develops the scene, not the grain
    if (P.p1.zw != vec2(0.0) || P.p3.zw != vec2(0.0) || P.p4 != vec4(1.0, 1.0, 1.0, 0.0)) color = graded(color);

    // ---- vignette ---------------------------------------------------------
    // smoothstep from the middle outwards. The inner edge sits at 0.35 so the
    // centre third of the frame is untouched - a vignette that starts at the
    // centre is just a global exposure cut with extra maths.
    float v = P.p0.y;
    if (v > 0.0) {
        float fall = smoothstep(0.35, 1.25, r);
        color *= 1.0 - fall * v;
    }

    // ---- film grain -------------------------------------------------------
    // Strongest in the middle tones: where nothing or everything of the emulsion
    // is exposed there is no grain to see, and noise in a black sky or on a white
    // wall looks like television static.
    float g = P.p0.z;
    if (g > 0.0) {
        float luma = clamp(brightness(color), 0.0, 1.0);
        color += film_grain() * g * 2.0 * sqrt(luma * (1.0 - luma));
    }

    // ---- scanlines --------------------------------------------------------
    // Every second ROW of the destination, from gl_FragCoord so the pattern is
    // locked to the pixel grid. Derived from uv it would shimmer as the window
    // is resized, because the line then falls between two pixels.
    float s = P.p1.x;
    if (s > 0.0) {
        float line = mod(floor(gl_FragCoord.y), 2.0);
        color *= 1.0 - s * line;
    }

    // ---- eyelids ----------------------------------------------------------
    // Last: a shut eye sees no grain either. The opening is an almond that
    // still clears the corners when barely shut; its edge blurs as it closes.
    float shut = P.p0.x;
    if (shut > 0.0) {
        float height = (1.0 - shut) * 0.95 * (1.0 - 0.4 * 4.0 * d.x * d.x);
        float soft = 0.06 + 0.1 * shut;
        color *= (1.0 - smoothstep(height - soft, height, abs(d.y))) * (1.0 - 0.5 * shut * shut);
    }

    // The frame is read back by the tests and blitted to a window, both of
    // which expect a displayable value. Negative grain on a black pixel and a
    // flash on a white one both leave the range.
    outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
