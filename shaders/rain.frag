#version 450
// A streak of rain: a lens that shows a little of the light around it.

layout(location = 0) in vec3 vColor;
layout(location = 1) in vec2 vAcross;

layout(location = 0) out vec4 outColor;

const float CAUGHT = 0.55;

void main() {
    float shape = (1.0 - vAcross.x * vAcross.x) * smoothstep(0.0, 0.3, vAcross.y) * smoothstep(1.0, 0.7, vAcross.y);
    outColor = vec4(vColor * shape * CAUGHT, 0.0);
}
