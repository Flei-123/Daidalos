#version 450
// Optical depth, added up over all puffs, see include/smoke_shadow.glsl.

layout(location = 0) in vec2 vPlace;
layout(location = 1) flat in vec2 vThick;
layout(location = 0) out vec4 outDepth;

void main() {
    float solid = max(1.0 - dot(vPlace, vPlace), 0.0);
    vec4 passed = clamp((vec4(0.25, 0.5, 0.75, 1.0) - vThick.y) * 4.0 + 0.5, 0.0, 1.0);
    outDepth = -log(1.0 - vThick.x * solid) * passed;
}
