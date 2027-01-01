// What every pixel of a particle gets from particle.vert, for particle.frag and for the
// shaders a game brings (effect_prelude.glsl). Needs frame.glsl and particle.glsl first.

layout(location = 0) in vec2 vPlace;
layout(location = 1) in vec4 vColor;
layout(location = 2) flat in uvec2 vKind;
layout(location = 3) flat in vec4 vAge;
layout(location = 4) in vec4 vAir;
layout(location = 5) in vec3 vWorld;
layout(location = 6) in vec3 vLight0;
layout(location = 7) in vec3 vLight1;
layout(location = 8) in vec3 vLight2;
layout(location = 9) in vec3 vLight3;
layout(location = 10) in vec3 vLight4;
layout(location = 11) in vec3 vLight5;
layout(location = 12) flat in float vWay;
layout(location = 13) flat in vec4 vBall;        // middle of the sprite in the world, half its size

layout(set = 1, binding = 0) uniform sampler2D uAtlas;
layout(set = 1, binding = 1) uniform sampler2D uNearSides;
layout(set = 1, binding = 2) uniform sampler2D uFarSides;
layout(set = 1, binding = 3) uniform sampler2D uFlames;
layout(set = 1, binding = 4) uniform sampler2D uSceneDepth;

layout(location = 0) out vec4 outColor;

const float SOOTY = 0.95;           // how much a flame hides of what is behind it

// Share of the particle that is left in front of the scene.
float in_front() {
    if (!OVER_SCENE) return 1.0;
    float depth = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
    vec3 forward = cross(F.cam_up.xyz, F.cam_right.xyz);
    float room = dot(world_at(gl_FragCoord.xy, depth, P.view) - vWorld, forward);
    if (room <= 0.0) return 0.0;
    return vAge.w > 0.0 ? smoothstep(0.0, 1.0, room / vAge.w) : 1.0;
}

