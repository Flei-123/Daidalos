#version 450
#extension GL_GOOGLE_include_directive : require
// World-space lines with depth testing: editor floor grid, debug geometry.
// Same Frame UBO as the mesh pipeline (set 0, binding 0), so the per-view
// dynamic offset trick works unchanged.

layout(location = 0) in vec3 inPos;

#include "include/frame.glsl"

void main() {
    gl_Position = F.viewproj * vec4(inPos, 1.0);
}
