#version 450
#extension GL_GOOGLE_include_directive : require
// Beside the sum of a gathered picture (gather.frag), from each frame as the
// scene pass drew it: that is where rays make noise. Sparks, the lens and the
// smear of motion come later, and their frames differ on purpose. Kept are the
// mean of the square roots of what the frames saw, how those go with the part of
// the pixel each frame looks beside, and the mean of their squares. That tells
// how much the frames of a pixel disagree by chance (denoise_guide.frag).

#include "include/gathered.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // xy as gather.frag, zw = shift of this frame, of spread 1 each way
} P;

layout(location = 0) out vec4 outRoot;

void main() {
    vec3 light = texelFetch(uScene, ivec2(gl_FragCoord.xy), 0).rgb;
    float held = held_amount(light, P.settings.y);
    float root = sqrt(held);
    outRoot = vec4(root, root * P.settings.zw, held) * P.settings.x;
}
